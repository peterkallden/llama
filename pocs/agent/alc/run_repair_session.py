"""Run a registered repair study against one pinned existing sideband version."""
import argparse
import copy
import json
from pathlib import Path
import numpy as np
from learning.sideband import ContinualSideband
from learning.replay import sample
from runtime.repair_session import run_session


def run(job,output,store,parent):
    learner=ContinualSideband(store)
    with learner.store.locked():
        state=learner.store.state()
        if state['current']!=parent:raise ValueError('study parent is no longer active')
        parameters,manifest,replay=learner._version(state);config=learner.store.config()
    rng=np.random.default_rng();rng.bit_generator.state=copy.deepcopy(replay['rng_state'])
    original=sample(replay['observations'],config['replay_sample'],rng)
    return run_session(job,output,parameters,config['binding'],original,replay.get('repairs'),update_prior=manifest['diagnostics'].get('update_prior','encoder'))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('job','output'):parser.add_argument(name,type=Path)
    parser.add_argument('--store',type=Path,required=True);parser.add_argument('--parent',required=True)
    args=parser.parse_args();result=run(args.job,args.output,args.store,args.parent)
    print(json.dumps({k:result[k] for k in ('validation','training_executed','model_execution')}))
