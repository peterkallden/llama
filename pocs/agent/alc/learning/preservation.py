"""Preserve observed learned corrections before existing Pareto selection.

Registrations live in the existing versioned repair replay, independently of
reservoir sampling. The host rehydrates native proof/case adapters per session.
"""
import copy
from artifacts.learning_material import key
from artifacts.predictors import predictor_identity
from evaluation.preservation import case_key,entry,policy,receipt,reference,validate_entry


class PreservationGuard:
    def __init__(self,limits,initial_replay=None,restored_subjects=()):
        self.policy=policy(limits);self.subjects={};self.latest={}
        initial=(initial_replay or {}).get('preservation')
        if initial is not None and initial.get('schema')!='alc-preservation-registry.v1':
            raise ValueError('invalid preservation registry')
        records=[] if initial is None else copy.deepcopy(initial['cases'])
        registry={}
        for record in records:
            validate_entry(record)
            if record['case_key'] in registry:raise ValueError('duplicate preservation registration')
            registry[record['case_key']]=record
        self.registries={branch:copy.deepcopy(registry) for branch in ('fixed','adaptive')}
        self.unresolved=[] if initial is None else copy.deepcopy(initial.get('unresolved_legacy',[]))
        if initial is None:
            # Old replay lacks proof that its targets became learned behavior.
            # Do not silently certify protection coverage or throw the rows away.
            for row in (initial_replay or {}).get('observations',[]):
                identity='legacy-'+key(row)
                self.unresolved.append({'case_key':identity,'source_sha256':key(row),
                    'reason':'legacy repair replay lacks a registered successful case'})
        self._add_subjects(restored_subjects)

    def _add_subjects(self,subjects):
        for subject in subjects:
            if subject['split']!='train':raise ValueError('protected cases must retain their training origin')
            identity=case_key(subject)
            for registry in self.registries.values():
                if identity in registry and reference(subject)['source_sha256'] != registry[identity]['source_sha256']:
                    raise ValueError('registered preservation source changed')
            if identity in self.subjects and reference(subject)['source_sha256'] != reference(self.subjects[identity])['source_sha256']:
                raise ValueError('protected case source binding changed')
            self.subjects[identity]=copy.deepcopy(subject)

    def assess(self,candidates,branch_ids,seen_subjects,evaluate):
        self._add_subjects(seen_subjects)
        models={name:value['parameters'] for name,value in candidates.items()}
        signatures={name:predictor_identity(p) for name,p in models.items()}
        subjects=list(self.subjects.values())
        by_id={s['id']:identity for identity,s in self.subjects.items()}
        if len(by_id)!=len(subjects):raise ValueError('duplicate protected native subject identity')
        over_budget=len(subjects)>self.policy['max_cases']
        measured={name:[] for name in models}
        if subjects and not over_budget:
            first={};aliases={}
            for name in models:aliases[name]=first.setdefault(signatures[name],name)
            unique={name:p for name,p in models.items() if aliases[name]==name}
            observations=evaluate(unique,copy.deepcopy(subjects),'training_diagnostic')
            if set(observations)!=set(unique):raise ValueError('preservation candidate measurement coverage differs')
            measured={name:copy.deepcopy(observations[aliases[name]]) for name in models}
            if any(predictor_identity(p)!=signatures[name] for name,p in models.items()):
                raise ValueError('preservation measurement mutated candidate')
        verdicts={}
        for name,rows in measured.items():
            seen=set();verdicts[name]={}
            for row in rows:
                identity=row['case_id']
                if identity in seen or identity not in by_id or row['split']!='train' or row.get('measurement_kind')!='observed_behavior' or type(row.get('known'))is not bool or type(row.get('passed'))is not bool:
                    raise ValueError('invalid preservation observation or partition')
                seen.add(identity);verdicts[name][by_id[identity]]=row
        gates={};self.latest={}
        for branch,identities in branch_ids.items():
            protected=copy.deepcopy(self.registries[branch])
            # Include demonstrated candidate successes before size selection can
            # erase them. Only selected successes become persistent registrations.
            # No success is inferred from training targets or small MSE.
            for identity,subject in self.subjects.items():
                successes=[name for name in identities if verdicts[name].get(identity,{}).get('known')is True
                    and verdicts[name][identity]['passed']is True]
                if successes:
                    new=entry(subject,signatures[successes[0]],verdicts[successes[0]][identity])
                    if identity in protected and protected[identity]['source_sha256']!=new['source_sha256']:
                        raise ValueError('registered preservation source changed')
                    protected.setdefault(identity,new)
            scope=list(protected.values())+copy.deepcopy(self.unresolved)
            if over_budget:
                # Explicitly account for the unmeasured pool; no subset is sampled.
                existing={s['case_key'] for s in scope}
                scope.extend(reference(s) for k,s in self.subjects.items() if k not in existing)
            gates[branch]={}
            for name in identities:
                known={k:v for k,v in verdicts[name].items() if k in protected}
                gates[branch][name]=receipt(signatures[name],scope,known,self.policy)
            self.latest[branch]=(protected,verdicts,signatures)
        return gates

    def accept(self,branch,selected):
        if selected is None:return
        protected,verdicts,signatures=self.latest[branch]
        for identity,record in protected.items():
            value=verdicts[selected].get(identity,{})
            if value.get('known')is True and value.get('passed')is True:
                self.registries[branch][identity]=entry(self.subjects[identity],signatures[selected],value)
            elif identity in self.registries[branch]:
                # A relaxed policy may accept losses. Preserve their historical
                # registration so a later job cannot silently forget the debt.
                self.registries[branch][identity]=record

    def selected_rows(self,branch,selected,subjects):
        _,verdicts,_=self.latest[branch]
        identity=selected if selected is not None else branch+'/parent'
        result=[]
        for subject in subjects:
            row=copy.deepcopy(verdicts[identity].get(case_key(subject),
                {'known':False,'passed':False,'measurement_kind':'unavailable'}))
            row.update(case_id=subject['id'],split='train')
            result.append(row)
        return result

    def registry(self,branch='adaptive'):
        return {'schema':'alc-preservation-registry.v1',
            'cases':[copy.deepcopy(v) for _,v in sorted(self.registries[branch].items())],
            'unresolved_legacy':copy.deepcopy(self.unresolved)}
