#!/usr/bin/env python3
"""Functional lifecycle fixtures; all projects are disposable and dependency-free."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--system', choices=['cmake', 'cargo', 'dotnet'], required=True)
args = parser.parse_args()
if not shutil.which(args.system):
    print('Toolchain unavailable: ' + args.system)
    sys.exit(77)
root = Path(tempfile.mkdtemp(prefix='agent-lifecycle-'))
if args.system == 'dotnet':
    os.environ['DOTNET_CLI_HOME'] = str(root / 'dotnet-home')
source = root / 'source'
source.mkdir()
if args.system == 'cmake':
    (source / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(Fixture C)\nenable_testing()\nadd_executable(fixture main.c)\nadd_test(NAME fixture COMMAND fixture)\n')
    (source / 'main.c').write_text('int main(void) { return 0; }\n')
elif args.system == 'cargo':
    (source / 'Cargo.toml').write_text('[package]\nname="fixture"\nversion="0.1.0"\nedition="2021"\n[lib]\npath="lib.rs"\n')
    (source / 'lib.rs').write_text('#[test] fn check() { assert_eq!(2 + 2, 4); }\n')
else:
    sdk = subprocess.check_output(['dotnet', '--version'], text=True).strip()
    framework = 'net' + sdk.split('.')[0] + '.0'
    (source / 'Fixture.csproj').write_text('<Project><Import Project="Sdk.props" Sdk="Microsoft.NET.Sdk"/><PropertyGroup><OutputType>Exe</OutputType><TargetFramework>' + framework + '</TargetFramework></PropertyGroup><Import Project="Sdk.targets" Sdk="Microsoft.NET.Sdk"/><Target Name="VSTest"><Exec Command="dotnet &quot;$(TargetPath)&quot;"/></Target></Project>')
    (source / 'Program.cs').write_text('class Program { static int Main() { return 2 + 2 == 4 ? 0 : 1; } }')
# Exercise a nested unit while keeping the repository source root unchanged.
repository_source = source
nested = source / 'nested'
nested.mkdir()
for item in list(source.iterdir()):
    if item != nested:
        item.rename(nested / item.name)
source = nested
unit_manifest = {'cmake': 'CMakeLists.txt', 'cargo': 'Cargo.toml', 'dotnet': 'Fixture.csproj'}[args.system]
driver = Path(__file__).with_name('agent-development-lifecycle.py')
def run(work, extra=()):
    result = subprocess.run([sys.executable, str(driver), '--system', args.system, '--source', str(repository_source), '--unit', 'nested/' + unit_manifest, '--work', str(work)] + list(extra), capture_output=True, text=True, timeout=360)
    report = json.loads(result.stdout)
    print(json.dumps(report))
    return result.returncode, report
code, report = run(root / 'success')
assert report['unit'] == 'nested/' + unit_manifest, report
assert code == 0 and [x['status'] for x in report['stages']] == ['passed'] * 3, root
assert (root / 'success/result.json').is_file()
if args.system == 'cmake':
    manifest_path = source / 'CMakeLists.txt'
    original_manifest = manifest_path.read_text()
    manifest_path.write_text(original_manifest + '\nif(NOT PRESET_PROOF)\nmessage(FATAL_ERROR "preset not applied")\nendif()\n')
    (source / 'CMakePresets.json').write_text(json.dumps({'version': 3, 'configurePresets': [
        {'name': 'project-choice', 'generator': 'Unix Makefiles', 'binaryDir': '${sourceDir}/ignored',
         'cacheVariables': {'PRESET_PROOF': 'ON', 'CMAKE_BUILD_TYPE': 'Release'}}]}))
    code, report = run(root / 'preset', ('--preset', 'project-choice'))
    assert code == 0 and report['preset'] == 'project-choice' and report['configuration'] is None
    assert all(stage['status'] == 'passed' for stage in report['stages'])
    manifest_path.write_text(original_manifest)
    (source / 'CMakePresets.json').unlink()

assert not (source / 'Cargo.lock').exists() and not (source / 'obj').exists()
if args.system == 'cargo':
    with (source / 'Cargo.toml').open('a') as manifest:
        manifest.write('\n[profile.poc]\ninherits="dev"\n')
    code, report = run(root / 'custom-profile', ('--configuration', 'poc'))
    assert code == 0 and all(stage['status'] == 'passed' for stage in report['stages'])
    assert '--profile' in report['stages'][1]['command']

# Dirty generated state cannot be silently reused.
code, report = run(root / 'success')
assert code != 0 and report['stages'] == []
# Test failures must be retained after a successful build.
if args.system == 'cmake':
    (source / 'main.c').write_text('int main(void) { return 1; }\n')
elif args.system == 'cargo':
    (source / 'lib.rs').write_text('#[test] fn check() { assert!(false); }\n')
else:
    (source / 'Program.cs').write_text('class Program { static int Main() { return 1; } }')
code, report = run(root / 'test-failure')
assert code != 0 and report['stages'][-1]['phase'] == 'test' and report['stages'][-1]['status'] == 'failed', root
# A compile failure must prevent the test phase.
if args.system == 'cmake':
    (source / 'main.c').write_text('invalid C syntax\n')
elif args.system == 'cargo':
    (source / 'lib.rs').write_text('invalid Rust syntax\n')
else:
    (source / 'Program.cs').write_text('invalid C# syntax\n')
code, report = run(root / 'broken')
assert code != 0 and report['stages'][-1]['phase'] == 'build' and report['stages'][-1]['status'] == 'failed', root
assert not any(x['phase'] == 'test' for x in report['stages'])
if args.system == 'cargo':
    messages = [json.loads(line) for line in report['stages'][-1]['compiler_output'].splitlines()]
    assert any(item.get('reason') == 'compiler-message' and item['message']['level'] == 'error' for item in messages), root
elif args.system == 'dotnet':
    sarif = json.loads(report['stages'][-1]['compiler_output'])
    assert any(run.get('results') for run in sarif['runs']), root

# Malformed project metadata must stop configuration, with no build or test.
manifest = {'cmake': 'CMakeLists.txt', 'cargo': 'Cargo.toml', 'dotnet': 'Fixture.csproj'}[args.system]
(source / manifest).write_text('not a valid project manifest !!!')
code, report = run(root / 'configure-failure')
assert code != 0 and len(report['stages']) == 1 and report['stages'][0]['status'] == 'failed', root
# An absent executable is a distinct failure, never an empty success.
env = dict(os.environ, PATH='')
missing = subprocess.run([sys.executable, str(driver), '--system', args.system, '--source', str(repository_source), '--unit', 'nested/' + unit_manifest, '--work', str(root / 'missing-tool')], env=env, capture_output=True, text=True, timeout=30)
missing_report = json.loads(missing.stdout)
assert missing.returncode != 0 and missing_report['stages'][0]['status'] == 'unavailable'
print('PASS: ' + args.system + ' lifecycle; logs: ' + str(root))
