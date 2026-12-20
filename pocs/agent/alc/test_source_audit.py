"""Read-only snapshots, including hot rollback journals, and bounded inventory."""
from contextlib import closing
import json
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from artifacts.provenance import digest
from runtime.material_sources import sqlite_snapshot
from audit_learning_sources import audit


class SourceAuditTests(unittest.TestCase):
    def test_hot_journal_recovers_only_owned_copy(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);source=root/'source.sqlite';target=root/'copy.sqlite'
            with closing(sqlite3.connect(source)) as db, db:
                db.execute('CREATE TABLE data(id INTEGER PRIMARY KEY,payload TEXT)')
                db.executemany('INSERT INTO data VALUES(?,?)',[(i,'before'*3000) for i in range(24)])
            script="""import sqlite3,os,sys
c=sqlite3.connect(sys.argv[1]);c.execute('PRAGMA cache_size=1');c.execute('BEGIN IMMEDIATE');c.execute(\"UPDATE data SET payload=replace(payload,'before','after!')\");os._exit(0)
"""
            subprocess.run([sys.executable,'-c',script,str(source)],check=True)
            journal=Path(str(source)+'-journal');self.assertTrue(journal.exists())
            hashes={p:digest(p) for p in (source,journal)}
            sqlite_snapshot(source,target,2*1024*1024)
            with closing(sqlite3.connect(target)) as db, db:self.assertEqual(db.execute('SELECT payload FROM data LIMIT 1').fetchone()[0],'before'*3000)
            for path,sha in hashes.items():self.assertEqual(digest(path),sha)

    def test_snapshot_closes_source_and_destination_connections(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);source=root/'source.sqlite';target=root/'copy.sqlite'
            with closing(sqlite3.connect(source)) as db, db:db.execute('CREATE TABLE data(x INTEGER)')
            connect=sqlite3.connect;connections=[]
            def tracked(*args,**kwargs):
                connection=connect(*args,**kwargs);connections.append(connection);return connection
            with patch('runtime.material_sources.sqlite3.connect',side_effect=tracked):
                sqlite_snapshot(source,target)
            self.assertEqual(len(connections),2)
            for connection in connections:
                with self.assertRaises(sqlite3.ProgrammingError):connection.execute('SELECT 1')

    def test_snapshot_bounds_existing_destination_and_missing_root(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);source=root/'source.sqlite';target=root/'copy.sqlite'
            with closing(sqlite3.connect(source)) as db, db:db.execute('CREATE TABLE data(x INTEGER)')
            with self.assertRaises(ValueError):sqlite_snapshot(source,target,1)
            target.write_bytes(b'keep')
            with self.assertRaises(ValueError):sqlite_snapshot(source,target)
            self.assertEqual(target.read_bytes(),b'keep')
            with self.assertRaises(ValueError):audit([root/'missing'],root/'lib',root/'audit')

    def test_inventory_does_not_promote_counts_to_natural_pairs(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);source=root/'data';source.mkdir();(source/'ledger.cozo').write_bytes(b'db')
            library=root/'lib';library.write_bytes(b'fixture');output=root/'audit'
            class FakeSnapshot:
                def __init__(self,src,dst,lib):Path(dst).write_bytes(b'snapshot')
                def relation_names(self):return ['agent_learning_transactions','agent_learning_lifecycle']
                def relation_rows(self,name,limit):
                    return {'headers':['kind','status'],'rows':[['candidate','approved']]} if name.endswith('lifecycle') else {'headers':[],'rows':[]}
                def close(self):pass
            with patch('audit_learning_sources.CozoSnapshot',FakeSnapshot):result=audit([source],library,output)
            self.assertEqual(result['row_totals']['agent_learning_transactions'],0)
            self.assertEqual(result['candidate_status_counts']['approved'],1)
            self.assertFalse(result['model_execution']);self.assertIn('do not prove natural',result['qualification'])

    def test_assessment_is_source_bound_and_does_not_run_on_missing_data(self):
        from assess_repair_study import assess
        from test_repair_stream import setup
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);source=root/'source';source.write_text('evidence')
            _,_,subjects,config=setup();config['requirements']['require_natural']=True;config.update(schema='alc-repair-study-config.v1',minimum_updates=2,acceptance_policy=None)
            data={'schema':'alc-repair-study-subjects.v1','subjects':subjects,'batches':[['first'],['second']], 'input_bindings':{str(source):digest(source)}}
            dataset=root/'data.json';cfg=root/'config.json';dataset.write_text(json.dumps(data));cfg.write_text(json.dumps(config))
            result=assess(dataset,cfg,root/'assessment')
            self.assertFalse(result['study_ready']);self.assertFalse(result['model_execution']);self.assertIsNone(result['selected'])
            source.write_text('changed')
            with self.assertRaises(ValueError):assess(dataset,cfg,root/'other')
