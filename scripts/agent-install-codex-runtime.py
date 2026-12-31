#!/usr/bin/env python3
"""Install a staged Codex runtime without replacing the web or native-tool server."""
import argparse
import datetime
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tomllib


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--stage', type=Path, required=True)
    p.add_argument('--agent-root', type=Path, required=True)
    p.add_argument('--codex-config', type=Path, required=True)
    p.add_argument('--unit-directory', type=Path, required=True)
    args = p.parse_args()
    stage = args.stage.resolve()
    root = args.agent_root.resolve()
    text = args.codex_config.read_text()
    parsed = tomllib.loads(text)
    existing = parsed.get('mcp_servers', {}).get('llama-agent-runtime')
    if existing:
        host = json.loads((stage / 'config/agent-host-config-codex-runtime.json').read_text())['mcp']['inbound']
        token = next(line.split('=', 1)[1] for line in (stage / 'config/codex-runtime.env').read_text().splitlines() if line.startswith('LLAMA_AGENT_CODEX_MCP_TOKEN='))
        expected = 'http://127.0.0.1:' + str(host['port']) + host['path']
        if existing.get('url') != expected or existing.get('http_headers', {}).get('Authorization') != 'Bearer ' + token:
            raise RuntimeError('Existing connection differs from the staged endpoint or credential')
    manifest = json.loads((stage / 'build-manifest.json').read_text())
    for name, digest in manifest['files'].items():
        if hashlib.sha256((stage / name).read_bytes()).hexdigest() != digest:
            raise RuntimeError('Staged package differs from its manifest: ' + name)
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%d-%H%M%SZ')
    release = root / 'releases' / ('codex-runtime-' + manifest['source_commit'][:10] + '-' + stamp)
    release.parent.mkdir(parents=True, exist_ok=True)
    shutil.copytree(stage, release)
    release.chmod(0o700)
    backup = root / 'backups' / ('codex-runtime-' + stamp)
    backup.mkdir(parents=True, mode=0o700)
    config = root / 'config'
    config.mkdir(exist_ok=True)
    for name in ('agent-host-config-codex-runtime.json', 'codex-runtime.env'):
        target = config / name
        if target.exists():
            shutil.copy2(target, backup / name)
        shutil.copy2(release / 'config' / name, target)
        target.chmod(0o600)
    shutil.copy2(release / 'agent-codex-runtime.sh', root / 'agent-codex-runtime.sh')
    shutil.copy2(release / 'agent-codex-cli.sh', root / 'agent-codex-cli.sh')
    for target, source in ((root / 'bin/llama-agent-codex-cli', root / 'agent-codex-cli.sh'),
                           (root / 'codex-runtime-current', release),
                           (root / 'bin/llama-agent-codex-daemon', release / 'bin/llama-agent-daemon')):
        temporary = target.with_name(target.name + '.pending')
        temporary.unlink(missing_ok=True)
        temporary.symlink_to(source)
        temporary.replace(target)
    args.unit_directory.mkdir(parents=True, exist_ok=True)
    unit = args.unit_directory / 'llama-agent-codex-runtime.service'
    if unit.exists():
        shutil.copy2(unit, backup / unit.name)
    shutil.copy2(release / unit.name, unit)
    shutil.copy2(args.codex_config, backup / 'codex-config.toml')
    token = next(line.split('=', 1)[1] for line in (config / 'codex-runtime.env').read_text().splitlines()
                 if line.startswith('LLAMA_AGENT_CODEX_MCP_TOKEN='))
    host = json.loads((config / 'agent-host-config-codex-runtime.json').read_text())['mcp']['inbound']
    if not existing:
        text += '\n[mcp_servers.llama-agent-runtime]\nurl = ' + json.dumps('http://127.0.0.1:' + str(host['port']) + host['path'])
        text += '\nhttp_headers = { Authorization = ' + json.dumps('Bearer ' + token) + ' }\nstartup_timeout_sec = 180\ntool_timeout_sec = 900\n'
        tomllib.loads(text)
        args.codex_config.write_text(text)
        args.codex_config.chmod(0o600)
    subprocess.run(['systemctl', '--user', 'daemon-reload'], check=True)
    subprocess.run(['systemctl', '--user', 'enable', '--now', unit.name], check=True)
    subprocess.run(['systemctl', '--user', 'restart', unit.name], check=True)
    print(json.dumps({'release': str(release), 'backup': str(backup), 'service': unit.name}))


if __name__ == '__main__':
    main()
