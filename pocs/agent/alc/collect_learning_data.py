"""Single automatic collection tick for llama-agent-adaptation-worker --watch."""
import argparse
import json
from pathlib import Path
from runtime.material_collection import collect


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--config', type=Path, required=True)
    args = parser.parse_args()
    print(json.dumps(collect(args.config), allow_nan=False))


if __name__ == '__main__':
    main()
