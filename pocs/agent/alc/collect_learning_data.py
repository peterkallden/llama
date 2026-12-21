"""Single automatic collection tick for llama-agent-adaptation-worker --watch."""
import argparse
import json
from pathlib import Path
from runtime.material_collection import collect


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--config', type=Path, required=True)
    parser.add_argument('--qualification-config', type=Path)
    parser.add_argument('--learning-config', type=Path)
    parser.add_argument('--study-inputs-config', type=Path)
    args = parser.parse_args()
    if args.study_inputs_config is not None and args.qualification_config is None:
        parser.error('--study-inputs-config requires --qualification-config')
    result=collect(args.config)
    if args.qualification_config is not None:
        from runtime.qualification_session import run
        result['qualification']=run(Path(result['current']),args.qualification_config)
    if args.study_inputs_config is not None:
        from runtime.study_inputs import build
        result['study_inputs']=build(Path(result['qualification']['current']),args.study_inputs_config)
    if args.learning_config is not None:
        from runtime.learning_cycle import tick
        result['learning']=tick(args.learning_config)
    print(json.dumps(result, allow_nan=False))


if __name__ == '__main__':
    main()
