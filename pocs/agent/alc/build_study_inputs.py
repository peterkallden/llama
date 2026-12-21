"""Build typed studies from qualified sources without executing or training a model."""
import argparse
import json
from pathlib import Path
from runtime.study_inputs import build

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('qualification_batch',type=Path)
    parser.add_argument('--config',type=Path,required=True)
    args=parser.parse_args();print(json.dumps(build(args.qualification_batch,args.config),allow_nan=False))
