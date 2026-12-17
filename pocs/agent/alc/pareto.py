"""Exact resource/error Pareto analysis. No model, task or evaluation dependencies."""
from dataclasses import dataclass
import math
from numbers import Integral, Real
from typing import Mapping, Sequence


@dataclass(frozen=True)
class Candidate:
    identifier: str
    size: int
    metrics: Mapping[str, float]


@dataclass(frozen=True)
class Objective:
    metric: str
    direction: str = 'min'


@dataclass(frozen=True)
class Limit:
    metric: str
    lower: float | None = None
    upper: float | None = None


@dataclass(frozen=True)
class Policy:
    objectives: tuple[Objective, ...]
    limits: tuple[Limit, ...] = ()
    tie_break: tuple[Objective, ...] = ()
    max_size: int | None = None


def _number(value):
    try:
        if isinstance(value, bool) or not isinstance(value, Real) or not math.isfinite(value):
            raise ValueError('metrics and bounds must be finite real numbers')
        result = float(value)
        if not math.isfinite(result): raise ValueError('metric exceeds finite float range')
        return result
    except OverflowError as error:
        raise ValueError('metric exceeds finite float range') from error


def _name(value):
    if not isinstance(value, str) or not value:
        raise ValueError('metric names and candidate identifiers must be nonempty strings')


def _size(value):
    if isinstance(value, bool) or not isinstance(value, Integral) or value < 0:
        raise ValueError('size must be a nonnegative integer')
    return int(value)


def validate_policy(policy: Policy):
    for items in (policy.objectives, policy.tie_break):
        names = []
        for item in items:
            _name(item.metric)
            if item.direction not in ('min', 'max'):
                raise ValueError('objective direction must be min or max')
            names.append(item.metric)
        if len(set(names)) != len(names):
            raise ValueError('duplicate objective or tie-break metric')
    names = []
    for bound in policy.limits:
        _name(bound.metric); names.append(bound.metric)
        if bound.lower is None and bound.upper is None:
            raise ValueError('empty metric limit')
        if bound.lower is not None: _number(bound.lower)
        if bound.upper is not None: _number(bound.upper)
        if bound.lower is not None and bound.upper is not None and bound.lower > bound.upper:
            raise ValueError('lower limit exceeds upper limit')
    if len(set(names)) != len(names): raise ValueError('duplicate metric limit')
    if policy.max_size is not None: _size(policy.max_size)


def policy_from_dict(value) -> Policy:
    if not isinstance(value, dict) or set(value) - {'schema','objectives','limits','tie_break','max_size'}:
        raise ValueError('invalid Pareto policy fields')
    if value.get('schema') != 'alc-pareto-policy.v1' or 'objectives' not in value:
        raise ValueError('unsupported Pareto policy schema or missing objectives')
    def objectives(rows):
        if not isinstance(rows, list): raise ValueError('objectives must be an array')
        result = []
        for row in rows:
            if not isinstance(row, dict) or set(row) != {'metric','direction'}:
                raise ValueError('objective requires metric and direction')
            result.append(Objective(row['metric'], row['direction']))
        return tuple(result)
    limits = value.get('limits', {})
    if not isinstance(limits, dict): raise ValueError('limits must be a metric mapping')
    bounds = []
    for name, row in limits.items():
        if not isinstance(row, dict) or set(row) - {'lower','upper'}:
            raise ValueError('invalid metric limit fields')
        bounds.append(Limit(name, row.get('lower'), row.get('upper')))
    policy = Policy(objectives(value['objectives']), tuple(bounds), objectives(value.get('tie_break', [])), value.get('max_size'))
    validate_policy(policy)
    return policy


def policy_to_dict(policy: Policy):
    validate_policy(policy)
    return {'schema':'alc-pareto-policy.v1',
        'objectives':[{'metric':o.metric,'direction':o.direction} for o in policy.objectives],
        'limits':{o.metric:{k:_number(v) for k,v in (('lower',o.lower),('upper',o.upper)) if v is not None} for o in policy.limits},
        'tie_break':[{'metric':o.metric,'direction':o.direction} for o in policy.tie_break], 'max_size':int(policy.max_size) if policy.max_size is not None else None}


def analyze(candidates: Sequence[Candidate], policy: Policy):
    """Minimize size plus configured objectives; choose smallest feasible frontier point.

    Equal points retain all identifiers. Bounds are inclusive. Same-size tradeoffs
    use only explicit tie priorities, then identifier order. No epsilon or weighted
    objective is inferred. Missing objective metrics exclude frontier comparison; missing limits/tie metrics exclude selection.
    """
    validate_policy(policy)
    objective_metrics = {o.metric for o in policy.objectives}
    required = {o.metric for o in (*policy.objectives, *policy.tie_break, *policy.limits)}
    complete = []; feasible = []; rejected = {}; seen = set()
    for candidate in candidates:
        _name(candidate.identifier)
        if candidate.identifier in seen: raise ValueError('duplicate candidate identifier')
        seen.add(candidate.identifier); _size(candidate.size)
        if not isinstance(candidate.metrics,Mapping): raise ValueError('candidate metrics must be a mapping')
        for key, value in candidate.metrics.items(): _name(key); _number(value)
        candidate = Candidate(candidate.identifier,int(candidate.size),{k:_number(v) for k,v in candidate.metrics.items()})
        missing = sorted(required - set(candidate.metrics))
        if not (objective_metrics - set(candidate.metrics)): complete.append(candidate)
        if missing:
            rejected[candidate.identifier] = [f'missing metric: {key}' for key in missing]
            continue
        reasons = []
        if policy.max_size is not None and candidate.size > policy.max_size: reasons.append('size exceeds maximum')
        for bound in policy.limits:
            value = candidate.metrics[bound.metric]
            if bound.lower is not None and value < bound.lower: reasons.append(f'{bound.metric} below lower limit')
            if bound.upper is not None and value > bound.upper: reasons.append(f'{bound.metric} above upper limit')
        if reasons: rejected[candidate.identifier] = reasons
        else: feasible.append(candidate)
    def dominates(a, b):
        if a.size > b.size: return False
        strict = a.size < b.size
        for objective in policy.objectives:
            av, bv = a.metrics[objective.metric], b.metrics[objective.metric]
            if objective.direction == 'max': av, bv = -av, -bv
            if av > bv: return False
            strict = strict or av < bv
        return strict
    def frontier(rows):
        return sorted((b for b in rows if not any(dominates(a,b) for a in rows if a.identifier != b.identifier)), key=lambda c:c.identifier)
    all_front = frontier(complete); feasible_front = frontier(feasible)
    smallest = [c for c in feasible_front if c.size == min(v.size for v in feasible_front)] if feasible_front else []
    def tie_key(candidate):
        return tuple(candidate.metrics[o.metric] * (1 if o.direction == 'min' else -1) for o in policy.tie_break) + (candidate.identifier,)
    selected = min(smallest, key=tie_key).identifier if smallest else None
    return {'frontier':[c.identifier for c in all_front], 'feasible_frontier':[c.identifier for c in feasible_front],
        'smallest_feasible':[c.identifier for c in smallest], 'selected':selected, 'rejected':{key:rejected[key] for key in sorted(rejected)},
        'selection_reason':'minimum feasible size; configured tie priorities, then identifier' if selected is not None else 'no feasible candidate',
        'policy':policy_to_dict(policy)}
