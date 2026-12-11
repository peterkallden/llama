#!/usr/bin/env python3
"""Trusted container bootstrap. Rebuild the retained source before DAP starts.

Only the adapter uses stdout. No shell, debugger console or host process attach
is exposed. Program selection stays inside the generated lifecycle tree.
"""
import argparse
import importlib.util
import os
from pathlib import Path
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--system', required=True, choices=['cmake', 'cargo', 'dotnet'])
    parser.add_argument('--unit', required=True)
    parser.add_argument('--configuration', default='Debug')
    parser.add_argument('--program', required=True)
    parser.add_argument('--preset')
    parser.add_argument('--adapter', required=True)
    parser.add_argument('--adapter-arg', action='append', default=[])
    args = parser.parse_args()
    root = Path('/workspace/writable/lifecycle')
    selection = Path(args.program)
    if selection.is_absolute() or '..' in selection.parts or not selection.parts:
        raise ValueError('program must be relative to the generated tree')
    spec = importlib.util.spec_from_file_location('lifecycle', Path(__file__).with_name('agent-development-lifecycle.py'))
    driver = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(driver)
    report = driver.run(argparse.Namespace(source='/workspace/source', work=str(root), system=args.system,
        unit=args.unit, configuration=args.configuration, preset=args.preset, timeout=120, stop_after_build=True))
    # Build only: rerunning a hanging/failing test here would prevent debugging it.
    if not any(stage['phase'] == 'build' and stage['status'] == 'passed' for stage in report['stages']):
        raise RuntimeError('debug reproduction did not build; inspect lifecycle result.json')
    program = (root / selection).resolve(strict=True)
    if root not in program.parents or not program.is_file():
        raise ValueError('program escapes generated tree or is unavailable')
    os.execv(args.adapter, [args.adapter] + args.adapter_arg)


if __name__ == '__main__':
    try:
        main()
    except Exception as error:
        print(str(error), file=sys.stderr)
        sys.exit(1)
