"""Bounded representation candidates for the existing behavioral study pipeline."""
import numpy as np
from artifacts.predictors import predictor_identity
from numerics.refactor import refactor_latent_basis


def configuration(value):
    if not isinstance(value,dict) or set(value)-{'ranks','methods','relative_tolerance'}:
        raise ValueError('invalid consolidation configuration')
    ranks=value.get('ranks',[]);methods=value.get('methods',['algebraic'])
    if (not isinstance(ranks,list) or not ranks or len(ranks)>8
            or any(r!='numerical' and (type(r)is not int or r<1) for r in ranks)
            or len(set(ranks))!=len(ranks)
            or not isinstance(methods,list) or not methods or len(methods)>3
            or any(not isinstance(m,str) for m in methods) or len(set(methods))!=len(methods) or set(methods)-{'algebraic','statistical','functional'}):
        raise ValueError('invalid consolidation ranks or methods')
    tolerance=value.get('relative_tolerance',1e-8)
    if not np.isfinite(tolerance) or not 0<tolerance<1:raise ValueError('invalid consolidation tolerance')
    return {'ranks':ranks,'methods':methods,'relative_tolerance':tolerance}


def candidates(parameters, config, before, weights=None, *, output_metric=None):
    """Use training inputs only; no task answers, thresholds or approval here.

    Functional metrics must be supplied by a separately validated host adapter.
    Configuring a method does not invent sensitivity evidence.
    """
    config=configuration(config)
    if 'raw' in parameters:raise ValueError('consolidation requires a compact predictor')
    if 'functional' in config['methods'] and output_metric is None:
        raise ValueError('functional consolidation requires a validated metric adapter')
    before=np.asarray(before,dtype=float)
    if before.ndim!=2 or not len(before) or before.shape[1]!=len(parameters['input_mean']) or not np.isfinite(before).all():
        raise ValueError('explicit training input observations required')
    x=np.c_[(before-parameters['input_mean'])/parameters['input_scale'],np.ones(len(before))]
    result={};skipped=[];parent=predictor_identity(parameters)
    for method in config['methods']:
        kwargs={'relative_tolerance':config['relative_tolerance']}
        if method!='algebraic':kwargs.update(inputs=x,sample_weights=weights)
        if method=='functional':kwargs['output_metric']=output_metric
        for requested in config['ranks']:
            rank=requested
            if rank=='numerical':
                # Probe at the largest observable rank, then propose numerical
                # merge. Zero maps still use rank one in the current format.
                probe=min(len(parameters['decoder']),len(x)) if method!='algebraic' else len(parameters['decoder'])
                _,_,report=refactor_latent_basis(parameters['encoder'],parameters['decoder'],probe,**kwargs)
                rank=max(1,report['numerical_rank'])
            maximum=min(len(parameters['decoder']),len(x)) if method!='algebraic' else len(parameters['decoder'])
            if rank>maximum:
                skipped.append({'method':method,'requested_rank':requested,'reason':'rank exceeds parent or observation capacity'})
                continue
            name=f'{method}_r{rank}'
            if name in result:continue
            encoder,decoder,report=refactor_latent_basis(parameters['encoder'],parameters['decoder'],rank,**kwargs)
            p={k:v.copy() for k,v in parameters.items()};p.update(encoder=encoder,decoder=decoder)
            report.update(parent_identity=parent,candidate_identity=predictor_identity(p),
                parent_parameter_bytes=sum(v.nbytes for v in parameters.values()),
                parameter_bytes=sum(v.nbytes for v in p.values()),calibration_inherited=False,
                update_prior='function')
            result[name]={'parameters':p,'consolidation':report}
    return result,skipped
