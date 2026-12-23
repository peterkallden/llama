"""Continual reference learning with bounded replay and version-pinned requests."""
from dataclasses import dataclass
from datetime import datetime, timezone
import copy
import hashlib
import json
from pathlib import Path
import shutil
import time
from types import MappingProxyType
from typing import Any, Mapping
import uuid
import numpy as np
from artifacts.predictors import export_model, load_predictor, predict, predictor_identity
from artifacts.provenance import digest
from artifacts.sideband_store import VersionStore, atomic_json
from numerics.incremental import update_predictor
from .replay import reservoir, sample

DEFAULTS: dict[str, Any] = {'replay_capacity':64,'replay_sample':16,'max_pending':32,'max_versions':4,'penalty':.01,'seed':113}


def validate_parameters(parameters):
    if not all(np.isfinite(v).all() for v in parameters.values()):raise ValueError('nonfinite sideband parameters')
    mean = parameters['input_mean']; width = len(mean)
    if (mean.shape != (width,) or width < 1 or parameters['target_mean'].shape != (width,)
            or parameters['input_scale'].size != 1 or float(parameters['input_scale'].reshape(())) <= 0):
        raise ValueError('invalid sideband normalization')
    if 'raw' in parameters:
        if 'encoder' in parameters or 'decoder' in parameters or parameters['raw'].shape != (width+1,width):
            raise ValueError('invalid full predictor shape')
        return width, None
    encoder, decoder = parameters['encoder'], parameters['decoder']
    if (encoder.ndim != 2 or decoder.ndim != 2 or encoder.shape[0] != width+1
            or decoder.shape != (encoder.shape[1],width) or not len(decoder)):
        raise ValueError('invalid compact predictor shape')
    singular = np.linalg.svd(decoder.astype(float),compute_uv=False)
    if singular[-1] <= singular[0]*1e-8:raise ValueError('collapsed fixed decoder')
    return width, len(decoder)


def normalize_observation(observation, binding):
    source = observation['source']
    if source.get('kind') != 'original_reference':raise ValueError('learning requires original reference execution')
    if any(source.get(k) != v for k,v in binding.items()):raise ValueError('reference/model/boundary binding mismatch')
    event = observation['id']
    if not isinstance(event,str) or not 1 <= len(event) <= 256:raise ValueError('invalid observation identity')
    before, after = [np.asarray(observation[k],dtype=np.float32) for k in ('before','after')]
    weight = float(observation.get('weight',1.))
    if (before.shape != (binding['width'],) or after.shape != before.shape or not np.isfinite(before).all()
            or not np.isfinite(after).all() or not np.isfinite(weight) or weight <= 0):
        raise ValueError('invalid reference observation')
    row = {'id':event,'source':copy.deepcopy(source),'before':before.tolist(),'after':after.tolist(),'weight':weight}
    row['key'] = hashlib.sha256(json.dumps(row,sort_keys=True,allow_nan=False).encode()).hexdigest()
    return row


@dataclass(frozen=True)
class RequestSnapshot:
    version: str
    parameters: Mapping[str, np.ndarray]

    def predict(self, before):
        return predict(self.parameters,before)


class ContinualSideband:
    def __init__(self, root):self.store = VersionStore(root)

    @classmethod
    def create(cls, root, artifact, binding, seed_observations=(), **options):
        config: dict[str, Any] = {**DEFAULTS,**options}
        if set(config) != set(DEFAULTS):raise ValueError('unknown continual-learning option')
        for key in ('replay_capacity','replay_sample','max_pending','max_versions'):
            if isinstance(config[key],bool) or not isinstance(config[key],int) or config[key] < (2 if key=='max_versions' else 0 if key=='replay_sample' else 1):
                raise ValueError('invalid learning capacity')
        if isinstance(config['seed'],bool) or not isinstance(config['seed'],int) or config['seed'] < 0:raise ValueError('invalid replay seed')
        if config['replay_sample'] > config['replay_capacity'] or not np.isfinite(config['penalty']) or config['penalty'] <= 0:
            raise ValueError('invalid replay/penalty configuration')
        parameters = load_predictor(artifact); width, rank = validate_parameters(parameters)
        if (set(binding) != {'model_sha256','architecture','layer','operation','width'} or binding['width'] != width
                or binding['operation'] != 'ffn_residual' or not binding['model_sha256'] or not binding['architecture']
                or type(binding['layer']) is not int or binding['layer'] < 0):raise ValueError('invalid reference binding')
        seed = [normalize_observation(row,binding) for row in seed_observations]
        unique = {row['key']:row for row in seed};seed = list(unique.values())
        rng = np.random.default_rng(config['seed']); memory, seen = reservoir([],0,seed,config['replay_capacity'],rng)
        config.update(binding=binding,rank=rank,parameter_bytes=artifact['parameter_bytes'],base_artifact_sha256=artifact['sha256'])
        root = Path(root);root.mkdir(parents=True,exist_ok=False);(root/'versions').mkdir()
        atomic_json(root/'config.json',config)
        learner = cls(root)
        replay = {'observations':memory,'seen':seen,'rng_state':rng.bit_generator.state,
                  'recent_keys':[row['key'] for row in seed][-(4*config['replay_capacity']+config['max_pending']):]}
        state = {'schema':'alc-sideband-state.v1','config_sha256':digest(root/'config.json'),'current':'v00000000',
                 'next_version':1,'pending':[],'versions':{},'published':['v00000000']}
        manifest = learner._write_version('v00000000',None,parameters,replay,[],{'kind':'imported_existing_predictor'})
        state['versions']['v00000000'] = digest(root/'versions/v00000000/manifest.json')
        state['current_sha256'] = state['versions']['v00000000'];learner.store.save_state(state)
        return learner

    def _version(self, state, version=None):
        name = state['current'] if version is None else version
        if name not in state['versions']:raise ValueError('version is not retained')
        folder, manifest, replay = self.store.version(name,state['versions'][name])
        parameters = load_predictor({**manifest['artifact'],'path':str(folder/'parameters.npz')})
        validate_parameters(parameters)
        if manifest.get('representation_identity',predictor_identity(parameters)) != predictor_identity(parameters):
            raise ValueError('version representation identity changed')
        return parameters, manifest, replay

    def _write_version(self, name, parent, parameters, replay, fresh_keys, diagnostics):
        root = self.store.root;temporary = root/('.prepare-'+uuid.uuid4().hex);temporary.mkdir()
        try:
            receipt, _ = export_model(temporary,'parameters',parameters);receipt['path'] = 'parameters.npz'
            budget=diagnostics.get('max_parameter_bytes',self.store.config()['parameter_bytes'])
            if receipt['parameter_bytes'] > budget:raise ValueError('sideband size budget exceeded')
            if 'max_parameter_bytes' not in diagnostics and receipt['parameter_bytes'] != budget:raise ValueError('sideband size budget changed')
            atomic_json(temporary/'replay.json',replay)
            manifest = {'schema':'alc-sideband-version.v1','version':name,'parent':parent,'artifact':receipt,
                'config_sha256':digest(root/'config.json'),'replay_sha256':digest(temporary/'replay.json'),
                'representation_identity':predictor_identity(parameters),
                'fresh_keys':fresh_keys,'diagnostics':diagnostics,'created_utc':datetime.now(timezone.utc).isoformat()}
            atomic_json(temporary/'manifest.json',manifest)
            destination = root/'versions'/name
            if destination.exists():raise ValueError('version already exists')
            temporary.rename(destination)
            return manifest
        finally:
            if temporary.exists():shutil.rmtree(temporary)

    def observe(self, observations):
        with self.store.locked():
            state = self.store.state();config = self.store.config();_,_,replay = self._version(state)
            rows = [normalize_observation(row,config['binding']) for row in observations]
            known = set(replay['recent_keys']) | {r['key'] for r in replay['observations']} | {r['key'] for r in state['pending']};fresh=[]
            for row in rows:
                if row['key'] not in known:fresh.append(row);known.add(row['key'])
            if len(state['pending'])+len(fresh) > config['max_pending']:raise ValueError('pending observation budget exceeded')
            state['pending'].extend(fresh);self.store.save_state(state)
            return len(fresh)

    def prepare_update(self):
        with self.store.locked():
            state = self.store.state()
            if not state['pending']:return None
            parameters, parent, replay = self._version(state);config = self.store.config();fresh = copy.deepcopy(state['pending'])
        # Training is outside the writer lock. Other requests can pin/read the old version.
        rng = np.random.default_rng();rng.bit_generator.state = replay['rng_state']
        old = sample(replay['observations'],config['replay_sample'],rng);rows = fresh+old
        before = np.asarray([r['before'] for r in rows]);after = np.asarray([r['after'] for r in rows]);weights = np.asarray([r['weight'] for r in rows])
        prior = parent['diagnostics'].get('update_prior','encoder')
        start = time.perf_counter();candidate = update_predictor(parameters,before,after,weights,config['penalty'],prior=prior)
        validate_parameters(candidate)
        memory, seen = reservoir(replay['observations'],replay['seen'],fresh,config['replay_capacity'],rng)
        limit = 4*config['replay_capacity']+config['max_pending']
        next_replay = {**copy.deepcopy(replay),'observations':memory,'seen':seen,'rng_state':rng.bit_generator.state,
                       'recent_keys':(replay['recent_keys']+[r['key'] for r in fresh])[-limit:]}
        diagnostics = {'kind':'proximal_update','update_prior':prior,
            'requires_preservation_validation':bool(replay.get('repairs',{}).get('preservation',{}).get('cases') or replay.get('repairs',{}).get('preservation',{}).get('unresolved_legacy')),
            'fresh_observations':len(fresh),'replay_observations':len(old),
            'penalty':config['penalty'],'training_seconds':time.perf_counter()-start,
            'updated_parameter':'raw' if 'raw' in parameters else 'encoder','decoder_and_normalization_frozen':True,
            'max_parameter_bytes':sum(v.nbytes for v in parameters.values())}
        with self.store.locked():
            state = self.store.state()
            if state['current'] != parent['version']:raise ValueError('active version changed during training')
            keys = [r['key'] for r in fresh]
            if [r['key'] for r in state['pending'][:len(keys)]] != keys:raise ValueError('pending observations changed during training')
            while (self.store.root/'versions'/f"v{state['next_version']:08d}").exists():state['next_version']+=1
            name = f"v{state['next_version']:08d}";state['next_version']+=1
            self._write_version(name,parent['version'],candidate,next_replay,keys,diagnostics)
            state['versions'][name] = digest(self.store.root/'versions'/name/'manifest.json')
            self.store.save_and_collect(state)
            return name

    def prepare_consolidated(self, parameters, *, consolidation, **kwargs):
        """Stage restructured factors only with fresh, candidate-bound validation.

        Publication, activation, replay and rollback use the existing version store.
        No old calibration is inherited by a changed representation.
        """
        return self._prepare_validated(parameters, consolidation=consolidation, **kwargs)

    def prepare_validated(self, parameters, *, expected_parent, max_parameter_bytes,
                          validation, repair_replay, original_observations=()):
        return self._prepare_validated(parameters, expected_parent=expected_parent,
            max_parameter_bytes=max_parameter_bytes, validation=validation,
            repair_replay=repair_replay, original_observations=original_observations,
            consolidation=None)

    def _prepare_validated(self, parameters, *, expected_parent, max_parameter_bytes,
                          validation, repair_replay, original_observations=(), consolidation=None):
        """Stage a host-validated repair result; publication is still a separate CAS.

        Validation is a host receipt, not a numerical/task oracle in this class.
        Normalization stays fixed. The compatibility entry preserves old decoder
        axes; only the consolidation entry accepts candidate-bound restructuring.
        """
        if validation.get('accepted') is not True or not validation.get('receipt_sha256'):
            raise ValueError('bound successful validation required')
        if type(max_parameter_bytes) is not int or max_parameter_bytes<1:
            raise ValueError('explicit parameter budget required')
        candidate={k:np.asarray(v).copy() for k,v in parameters.items()}
        width,rank=validate_parameters(candidate)
        if any(v.dtype!=np.float32 for v in candidate.values()) or sum(v.nbytes for v in candidate.values())>max_parameter_bytes:
            raise ValueError('invalid validated parameter budget/precision')
        with self.store.locked():
            state=self.store.state();config=self.store.config()
            if state['current']!=expected_parent:raise ValueError('active version changed during validation')
            parent,parent_manifest,replay=self._version(state)
            if width!=config['binding']['width'] or set(candidate)!=set(parent):raise ValueError('validated predictor boundary changed')
            for name in ('input_mean','input_scale','target_mean'):
                if not np.array_equal(candidate[name],parent[name]):raise ValueError('validated normalization changed')
            from evaluation.preservation import verify_transition
            if consolidation is not None or validation.get('preservation') is not None or replay.get('repairs',{}).get('preservation'):
                verify_transition(replay.get('repairs'),repair_replay,validation.get('preservation'),predictor_identity(candidate))
            if consolidation is not None:
                if 'decoder' not in parent or 'decoder' not in candidate:
                    raise ValueError('consolidation requires compact factors')
                identity = predictor_identity(candidate)
                if (consolidation.get('parent_identity') != predictor_identity(parent)
                        or consolidation.get('candidate_identity') != identity
                        or validation.get('representation_identity') != identity
                        or consolidation.get('calibration_inherited') is not False
                        or not consolidation.get('selection')
                        or consolidation.get('update_prior') != 'function'):
                    raise ValueError('fresh candidate-bound consolidation validation required')
                from numerics.refactor import operator_distance
                consolidation=copy.deepcopy(consolidation)
                consolidation.update(parent_rank=len(parent['decoder']),rank=rank,
                    parent_parameter_bytes=sum(v.nbytes for v in parent.values()),
                    parameter_bytes=sum(v.nbytes for v in candidate.values()),
                    lineage_operator_change=operator_distance(parent['encoder'],parent['decoder'],candidate['encoder'],candidate['decoder']))
            elif 'decoder' in parent:
                n=len(parent['decoder'])
                if rank<n or not np.array_equal(candidate['decoder'][:n],parent['decoder']):raise ValueError('growth must retain existing decoder axes')
            elif candidate['raw'].shape!=parent['raw'].shape:raise ValueError('full predictor dimensions changed')
            rows=[normalize_observation(row,config['binding']) for row in original_observations]
            rng=np.random.default_rng();rng.bit_generator.state=copy.deepcopy(replay['rng_state'])
            known=set(replay['recent_keys'])|{r['key'] for r in replay['observations']}
            fresh=[]
            for row in rows:
                if row['key'] not in known:fresh.append(row);known.add(row['key'])
            memory,seen=reservoir(replay['observations'],replay['seen'],fresh,config['replay_capacity'],rng)
            limit=4*config['replay_capacity']+config['max_pending']
            next_replay={**copy.deepcopy(replay),'observations':memory,'seen':seen,'rng_state':rng.bit_generator.state,
                'recent_keys':(replay['recent_keys']+[r['key'] for r in fresh])[-limit:],
                'repairs':copy.deepcopy(repair_replay)}
            while (self.store.root/'versions'/f"v{state['next_version']:08d}").exists():state['next_version']+=1
            name=f"v{state['next_version']:08d}";state['next_version']+=1
            self._write_version(name,expected_parent,candidate,next_replay,[],
                {'kind':'consolidated' if consolidation is not None else 'validated_repair_stream',
                 'update_prior':'function' if consolidation is not None else parent_manifest['diagnostics'].get('update_prior','encoder'),
                 'max_parameter_bytes':max_parameter_bytes,'validation':copy.deepcopy(validation),
                 'consolidation':copy.deepcopy(consolidation)})
            state['versions'][name]=digest(self.store.root/'versions'/name/'manifest.json')
            self.store.save_and_collect(state)
            return name

    def publish(self, version):
        with self.store.locked():
            state = self.store.state();parameters,manifest,next_replay = self._version(state,version)
            if state['current'] == version:return version
            if manifest['parent'] != state['current']:raise ValueError('stale candidate cannot replace the active version')
            _,_,parent_replay=self._version(state)
            protected=parent_replay.get('repairs',{}).get('preservation',{})
            if protected.get('cases') or protected.get('unresolved_legacy'):
                from evaluation.preservation import verify_transition
                verify_transition(parent_replay.get('repairs'),next_replay.get('repairs'),
                    manifest['diagnostics'].get('validation',{}).get('preservation'),predictor_identity(parameters))
            keys = manifest['fresh_keys']
            if [r['key'] for r in state['pending'][:len(keys)]] != keys:raise ValueError('candidate input queue no longer matches')
            state['pending'] = state['pending'][len(keys):];state['current'] = version
            if version not in state['published']:state['published'].append(version)
            state['current_sha256'] = state['versions'][version];self.store.save_and_collect(state)
            return version

    def update(self):
        version = self.prepare_update()
        return None if version is None else self.publish(version)

    def open_request(self) -> RequestSnapshot:
        with self.store.locked():
            state = self.store.state();parameters,_,_ = self._version(state)
        for value in parameters.values():value.flags.writeable = False
        return RequestSnapshot(state['current'],MappingProxyType(parameters))

    def rollback(self, version, expected_current=None):
        with self.store.locked():
            state = self.store.state()
            if expected_current is not None and state['current'] != expected_current:raise ValueError('active version changed before rollback')
            if version not in state['published']:raise ValueError('rollback requires a previously published version')
            self._version(state,version);state['current'] = version;state['current_sha256'] = state['versions'][version]
            self.store.save_and_collect(state)
            return version

    def status(self):
        with self.store.locked():
            state = self.store.state();_,manifest,replay = self._version(state);config = self.store.config()
            root = self.store.root
            return {'current':state['current'],'retained_versions':list(state['versions']),'published_versions':state['published'],'pending_observations':len(state['pending']),
                'replay_observations':len(replay['observations']),'reference_observations_seen':replay['seen'],
                'parameter_bytes':manifest['artifact']['parameter_bytes'],'replay_bytes':(root/'versions'/state['current']/'replay.json').stat().st_size,
                'store_bytes':sum(p.stat().st_size for p in root.rglob('*') if p.is_file()),'config':config}
