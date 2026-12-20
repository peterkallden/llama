"""One background learning tick, also callable by the existing collection worker."""
import argparse
import json
from pathlib import Path
from runtime.learning_cycle import tick

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--config',type=Path,required=True)
    print(json.dumps(tick(parser.parse_args().config),allow_nan=False))
