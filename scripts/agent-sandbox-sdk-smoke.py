#!/usr/bin/env python3
"""Offline image checks using the same lifecycle driver as development.build.

These disposable fixtures verify real passing and failing tests. Luna workflow
validation is separate and must also prove reviewed source creation and receipts.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', default='localhost/llama-agent-dev:lifecycle-rust-dotnet')
    parser.add_argument('--engine', default='podman')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    template = subprocess.check_output([args.engine, 'run', '--rm', '--network', 'none', '--read-only',
        '--entrypoint', 'cat', args.image,
        '/opt/llama-agent/lifecycle-examples/Cached.Tests.csproj'], text=True)
    with tempfile.TemporaryDirectory(prefix='agent-sdk-smoke-') as temporary:
        root = Path(temporary)
        for system in ('cargo', 'dotnet'):
            source = root / system / 'source'
            source.mkdir(parents=True)
            if system == 'cargo':
                manifest = 'Cargo.toml'
                (source / manifest).write_text('[package]\nname="sdk_probe"\nversion="0.1.0"\nedition="2021"\n[lib]\npath="lib.rs"\n')
                code = source / 'lib.rs'
                code.write_text('pub fn add(a:i32,b:i32)->i32 { a+b }\n#[cfg(test)] mod tests { use super::*; #[test] fn positive(){assert_eq!(add(2,3),5);} #[test] fn negative(){assert_eq!(add(-2,1),-1);} }\n')
            else:
                manifest = 'Tests.csproj'
                (source / manifest).write_text(template)
                code = source / 'Tests.cs'
                code.write_text('using Microsoft.VisualStudio.TestTools.UnitTesting;\n[TestClass] public class ArithmeticTests { static int Add(int a,int b)=>a+b; [TestMethod] public void Positive()=>Assert.AreEqual(5,Add(2,3)); [TestMethod] public void Negative()=>Assert.AreEqual(-1,Add(-2,1)); }\n')
            for outcome in ('passing', 'failing'):
                work = root / system / outcome
                work.mkdir()
                if outcome == 'failing':
                    code.write_text(code.read_text().replace('a+b', 'a-b'))
                command = [args.engine, 'run', '--rm', '--init', '--network', 'none', '--read-only',
                    '--tmpfs', '/tmp:rw,noexec,nosuid,size=64m', '--cpus', '2', '--memory', '2g', '--pids-limit', '256',
                    '-v', str(source) + ':/workspace/source:ro', '-v', str(work) + ':/workspace/writable:rw',
                    args.image, 'python3', '/opt/llama-agent/agent-development-lifecycle.py',
                    '--system', system, '--source', '/workspace/source', '--unit', manifest,
                    '--work', '/workspace/writable/lifecycle']
                result = subprocess.run(command, capture_output=True, text=True, timeout=360)
                report = json.loads(result.stdout)
                (args.output / (system + '-' + outcome + '.json')).write_text(json.dumps(report, indent=2) + '\n')
                assert report['unit'] == manifest, report
                expected = ['passed', 'passed', 'passed' if outcome == 'passing' else 'failed']
                assert [stage['status'] for stage in report['stages']] == expected, report
                assert (result.returncode == 0) == (outcome == 'passing'), report
                if outcome == 'passing':
                    output = report['stages'][-1]['output_tail']
                    assert re.search(r'2 passed' if system == 'cargo' else r'Passed:\s+2', output), report
                print(system + ' ' + outcome + ': verified', flush=True)


if __name__ == '__main__':
    main()
