#!/usr/bin/env python3
"""Model-free filesystem and revision contracts for skill conversion."""
import importlib.util
from pathlib import Path
import tempfile
import shutil
import unittest

spec = importlib.util.spec_from_file_location('converter', Path(__file__).with_name('agent-skills-convert.py'))
converter = importlib.util.module_from_spec(spec)
spec.loader.exec_module(converter)


class SkillsContracts(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name) / 'example'
        self.root.mkdir()
        self.skill = self.root / 'SKILL.md'
        self.skill.write_text('---\nname: example\ndescription: >\n  A multiline\n  description.\n---\n# Instructions\nRead references/input.txt.\n')
        (self.root / 'references').mkdir()
        (self.root / 'references/input.txt').write_text('input')

    def tearDown(self):
        self.temp.cleanup()

    def test_revision_and_files(self):
        a = converter.convert(self.root, 'test')
        self.assertEqual(a, converter.convert(self.root, 'test'))
        self.assertEqual(a['procedures'][0]['content'], '# Instructions\nRead references/input.txt.\n')
        self.assertEqual(len(a['skill_bundles'][0]['files']), 2)
        (self.root / 'references/input.txt').write_text('changed')
        self.assertNotEqual(a['version'], converter.convert(self.root, 'test')['version'])

    def test_unicode_instruction_chunks(self):
        body = 'å' * 9000
        self.skill.write_text('---\nname: example\ndescription: Example.\n---\n' + body)
        package = converter.convert(self.root, 'test')
        self.assertEqual(''.join(p['content'] for p in package['procedures']), body)
        self.assertTrue(all(len(p['content'].encode('utf-8')) <= 8192 for p in package['procedures']))
        self.assertEqual(len(package['blueprints'][0]['procedure_refs']), len(package['procedures']))

    def test_symlink_rejected(self):
        (self.root / 'escape').symlink_to('/etc/passwd')
        with self.assertRaisesRegex(ValueError, 'symbolic'):
            converter.convert(self.root, 'test')

    def test_duplicate_frontmatter_rejected(self):
        self.skill.write_text('---\nname: example\nname: example\ndescription: x\n---\nbody')
        with self.assertRaisesRegex(ValueError, 'unique'):
            converter.convert(self.root, 'test')

    def test_invalid_description(self):
        self.skill.write_text('---\nname: example\ndescription: ' + 'x'*1025 + '\n---\nbody')
        with self.assertRaisesRegex(ValueError, 'description'):
            converter.convert(self.root, 'test')

    def test_exclude_before_metadata_validation(self):
        self.skill.write_text('invalid frontmatter')
        result=converter.convert(self.root.parent,'test',['example'])
        self.assertEqual(result['skill_bundles'],[])
        self.assertEqual(result['procedures'],[])
        self.assertEqual(result['blueprints'],[])

    def test_source_wrapper_uses_authored_text(self):
        result=converter.convert(self.root,'test')
        self.assertEqual(result['blueprints'][0]['steps'][0]['objective'],result['procedures'][0]['content'])
        self.assertEqual(result['blueprints'][0]['goal'],result['skill_bundles'][0]['metadata']['description'])
        self.skill.write_text('---\nname: example\ndescription: Inspect evidence.\n---\n')
        result=converter.convert(self.root,'test')
        self.assertEqual(result['procedures'][0]['content'],'Inspect evidence.')

    def test_partial_exclusion(self):
        sibling=self.root.parent/'second'
        shutil.copytree(self.root,sibling)
        (sibling/'SKILL.md').write_text(self.skill.read_text().replace('name: example','name: second'))
        self.skill.write_text('invalid excluded frontmatter')
        result=converter.convert(self.root.parent,'test',['example'])
        self.assertEqual([x['id'] for x in result['skill_bundles']],['second'])

    def test_invalid_exclusions(self):
        for names in [['*'],['example','example'],['../example']]:
            with self.assertRaisesRegex(ValueError,'exclude'):
                converter.convert(self.root,'test',names)
        self.assertEqual(converter.convert(self.root,'test',['absent']),converter.convert(self.root,'test'))

    def test_sibling_discovery(self):
        self.assertEqual(converter.convert(self.root.parent, 'test'), converter.convert(self.root, 'test'))


if __name__ == '__main__':
    unittest.main()
