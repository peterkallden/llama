#!/usr/bin/env python3
"""Exercise the production DAP client with C++, Rust and managed .NET adapters."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--client', required=True)
parser.add_argument('--engine', default='podman')
parser.add_argument('--image', default='localhost/llama-agent-dev:lifecycle-debug')
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='agent-dap-smoke-') as temporary:
    root = Path(temporary)
    fixtures = {
        'cmake': ('main.cpp', 'build/app', 4, '#include <cstdio>\nint main() {\n int left=2; int right=3;\n int result=left+right;\n printf("%d\\n",result);\n return 0;\n}\n'),
        'cargo': ('src/main.rs', 'target/debug/app', 4, 'fn main() {\n let left:i32=2;\n let right:i32=3;\n let result=left+right;\n println!("{}",result);\n}\n'),
        'dotnet': ('Program.cs', 'source/bin/Debug/net8.0/App.dll', 5, 'using System;\nclass Program {\n static void Main() {\n int left=2; int right=3;\n int result=left+right;\n Console.WriteLine(result);\n }\n}\n')}
    for system, (name, program, line, code) in fixtures.items():
        source = root / system
        (source / name).parent.mkdir(parents=True)
        (source / name).write_text(code)
        if system == 'cmake':
            (source / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(DapFixture CXX)\nadd_executable(app main.cpp)\nenable_testing()\nadd_test(NAME run COMMAND app)\n')
        elif system == 'cargo':
            (source / 'Cargo.toml').write_text('[package]\nname="app"\nversion="0.1.0"\nedition="2021"\n')
        else:
            (source / 'App.csproj').write_text('<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup><TargetFramework>net8.0</TargetFramework><OutputType>Exe</OutputType><DebugType>portable</DebugType><Optimize>false</Optimize></PropertyGroup></Project>')
        result = subprocess.run([args.client, '--real', str(source), system, program, name, str(line), args.image, args.engine],
            capture_output=True, text=True, timeout=180)
        (args.output / (system + '.json')).write_text(json.dumps({'exit_code': result.returncode, 'stdout': result.stdout, 'stderr': result.stderr}, indent=2) + '\n')
        if result.returncode:
            raise RuntimeError(system + ' DAP smoke failed: ' + result.stderr)
        print(system + ': real breakpoint, variable, step, reference checks and cleanup passed', flush=True)
