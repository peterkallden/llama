"""Opt-in continual sideband learning from existing original-reference captures."""
import argparse
import json
from pathlib import Path
from learning.sideband import ContinualSideband, DEFAULTS
from runtime.reference_learning import observations_from_capture


def main():
    parser=argparse.ArgumentParser(description=__doc__);commands=parser.add_subparsers(dest='command',required=True)
    init=commands.add_parser('init');init.add_argument('store',type=Path);init.add_argument('--artifacts',type=Path,required=True)
    init.add_argument('--scope',required=True);init.add_argument('--candidate',required=True)
    init.add_argument('--reference',type=Path,required=True);init.add_argument('--layer',type=int,required=True)
    for key,default in DEFAULTS.items():init.add_argument('--'+key.replace('_','-'),type=float if key=='penalty' else int,default=default)
    observe=commands.add_parser('observe');observe.add_argument('store',type=Path);observe.add_argument('--reference',type=Path,required=True)
    observe.add_argument('--split',default='train');observe.add_argument('--scenarios',nargs='+')
    for name in ('prepare','update','status'):
        command=commands.add_parser(name);command.add_argument('store',type=Path)
    for name in ('publish','rollback'):
        command=commands.add_parser(name);command.add_argument('store',type=Path);command.add_argument('version')
    args=parser.parse_args()
    if args.command=='init':
        artifact=json.loads(args.artifacts.read_text())[args.scope][args.candidate]
        binding,rows=observations_from_capture(args.reference,args.layer)
        learner=ContinualSideband.create(args.store,artifact,binding,rows,**{k:getattr(args,k) for k in DEFAULTS})
        result=learner.status()
    else:
        learner=ContinualSideband(args.store)
        if args.command=='observe':
            binding=learner.status()['config']['binding']
            _,rows=observations_from_capture(args.reference,binding['layer'],model_sha256=binding['model_sha256'],split=args.split,scenarios=args.scenarios)
            result={'queued':learner.observe(rows)}
        elif args.command=='prepare':result={'prepared':learner.prepare_update()}
        elif args.command=='publish':result={'published':learner.publish(args.version)}
        elif args.command=='update':result={'published':learner.update()}
        elif args.command=='rollback':result={'current':learner.rollback(args.version)}
        else:result=learner.status()
    print(json.dumps(result,indent=2,allow_nan=False))


if __name__=='__main__':main()
