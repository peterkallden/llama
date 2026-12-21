"""Producer and analysis source identity, snapshots and bounded JSON records."""
import hashlib
import json
from pathlib import Path
import shutil

SOURCE_ROOT = Path(__file__).resolve().parents[1]

def digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def write(path, value):
    path.write_text(json.dumps(value, indent=2, allow_nan=False) + "\n")


def source_hashes():
    return {str(p.relative_to(SOURCE_ROOT)): digest(p) for p in sorted(SOURCE_ROOT.rglob('*'))
            if p.is_file() and '__pycache__' not in p.parts and p.suffix != '.pyc'
            and not any(part.startswith('.') for part in p.relative_to(SOURCE_ROOT).parts)}


def snapshot_sources(output):
    snapshot = output / 'sources'
    snapshot.mkdir()
    hashes = source_hashes()
    for name in hashes:
        destination = snapshot / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(SOURCE_ROOT / name, destination)
    return hashes


def verify_bindings(bindings):
    for path, expected in bindings.items():
        if digest(Path(path)) != expected:
            raise ValueError(f'bound input changed: {path}')


def verify_sources(sources, root=SOURCE_ROOT):
    verify_bindings({str(root / name): value for name, value in sources.items()})


def snapshot_model_presentation(output):
    """Bind the shared runtime dialect implementation outside the ALC source tree."""
    repository = SOURCE_ROOT.parents[2]
    names = ['common/agent/grounding/workflow-learning-contract.h',
        'common/agent/grounding/workflow-grounding.h',
        'common/agent/grounding/workflow-grounding.cpp',
        'common/agent/tooling/schema/tool-output-codec.h',
        'common/agent/tooling/schema/tool-output-codec.cpp',
        'common/agent/tooling/schema/tool-schema-compact.h',
        'common/agent/tooling/schema/tool-schema-compact.cpp',
        'tools/agent/runtime/agent-runtime-chat-driver.cpp',
        'common/agent/tooling/bridge/tool-chat-bridge.h',
        'common/agent/tooling/bridge/tool-chat-bridge.cpp',
        'common/agent/tooling/catalog/tool-catalog.cpp',
        'common/agent/tooling/catalog/model-projection.cpp']
    bindings = {}
    for name in names:
        source = repository/name; target = output/'presentation-sources'/name
        target.parent.mkdir(parents=True,exist_ok=True); shutil.copyfile(source,target)
        bindings[str(source)] = digest(source)
    return bindings


def execution_libraries(binary):
    """Bind adjacent shared objects as well as the executable itself."""
    return {str(p.resolve()):digest(p) for pattern in ('*.so*','*.dylib','*.dll')
            for p in sorted(binary.parent.glob(pattern)) if p.is_file()}
