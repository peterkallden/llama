"""Estimated finite-response impact from whole-error norms, not measured outputs."""
from dataclasses import dataclass
import copy
import numpy as np


def radial_profile(profile):
    result = copy.deepcopy(profile)
    curves = profile['curves']
    knots = np.min([c['amplitudes'] for c in curves], axis=0)
    responses = []
    for curve in curves:
        x = np.array(curve['amplitudes'])
        for sign in ('positive_kl', 'negative_kl'):
            responses.append(np.interp(knots**2, np.r_[0.,x*x], np.r_[0.,curve[sign]]))
    average = np.mean(responses,axis=0).tolist()
    result['curves'] = [{'amplitudes':knots.tolist(),'positive_kl':average,'negative_kl':average}]
    return result


@dataclass(frozen=True)
class EstimatedImpact:
    scenarios: tuple
    values: tuple

    def to_dict(self):
        valid = [v for v in self.values if v is not None]
        return {'evidence':'estimated KL from reused context-only response; not measured model outputs',
            'scenarios':list(self.scenarios),'values':list(self.values),'eligible_contexts':len(valid),
            'contexts':len(self.values),'mean_eligible':float(np.mean(valid)) if valid else None}


def estimate_norm_impact(profiles, norms, model, design):
    values = []
    scenarios = []
    for row in profiles:
        p = radial_profile(row['profile']); norm = norms[row['scenario']]
        # Preserve the squared-norm interpolation arithmetic used by prior records.
        coefficient = float(np.sqrt(float(np.sum(np.array([norm])**2))))
        curve = p['curves'][0]; x = np.array(curve['amplitudes'])
        total = float(np.interp(coefficient**2,np.r_[0.,x*x],np.r_[0.,curve['positive_kl']]))
        if (coefficient > x[-1] or coefficient / p['state_norm'] > max(design['scales'])
                or (not model['response_observed'] and total > 0)):
            value = None
        else:
            value = float(model['response_scale'] * total + model['outside_scale'] * 0.)
        values.append(value if value is not None and np.isfinite(value) else None)
        scenarios.append(row['scenario'])
    return EstimatedImpact(tuple(scenarios),tuple(values))
