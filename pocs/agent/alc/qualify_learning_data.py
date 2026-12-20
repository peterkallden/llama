"""One restartable qualification tick; no fitting or candidate activation."""
import argparse
import json
from pathlib import Path
from runtime.qualification_session import run

if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('material',type=Path)
    parser.add_argument('--config',type=Path,required=True)
    args=parser.parse_args()
    print(json.dumps(run(args.material,args.config),allow_nan=False))
