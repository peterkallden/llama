"""Task outcomes and original-answer preservation; caller supplies truth."""
import json
import numpy as np

def endpoint_choices(capture, cases, verifier):
    result = {}
    with open(capture) as stream:
        for line in stream:
            row = json.loads(line)
            if row["kind"] != "logits":
                continue
            case = cases[row["scenario"]]
            ids = row["choice_tokens"]
            values = np.asarray(row["values"])
            if len(ids) != 2 or len(set(ids)) != 2 or any(type(i) is not int or i < 0 or i >= len(values) for i in ids):
                raise ValueError("invalid captured choice tokens")
            choice = int(np.argmax(values[ids]))
            result[row["scenario"]] = {"choice_tokens": ids, "reference_choice": choice,
                "expected_choice": verifier(case), "reference_correct": choice == verifier(case), "split": case["split"]}
    return result


def answer_transitions(report):
    result = {}
    for row in report['comparisons']:
        if row['step'] != 0:
            continue
        expected = report['reference_tasks'][row['scenario']]['expected_choice']
        original, candidate = row['reference_choice'], row['candidate_choice']
        category = ('unchanged_correct' if candidate == expected else 'unchanged_wrong') if candidate == original else (
            'corrected_original' if candidate == expected else 'degraded_original')
        counts = result.setdefault(row['arm'], dict(correct=0, corrected_original=0, degraded_original=0, unchanged_correct=0, unchanged_wrong=0))
        counts['correct'] += int(candidate == expected)
        counts[category] += 1
    return result


def score_comparisons(comparisons, endpoints, partitions, names, horizon):
    scores = {}
    for split in partitions:
        scores[split] = {}
        for name in sorted(names):
            rows = [r for r in comparisons if r["split"] == split and r["arm"] == name]
            first = [r for r in rows if r["step"] == 0]
            if not first:
                raise ValueError("missing functional split")
            scores[split][name] = {"scenarios": len(first),
                "reference_accuracy": sum(r["reference_choice"] == endpoints[r["scenario"]]["expected_choice"] for r in first) / len(first),
                "candidate_accuracy": sum(r["candidate_choice"] == endpoints[r["scenario"]]["expected_choice"] for r in first) / len(first),
                "steps": {str(step): {"mean_kl": float(np.mean([r["kl_reference_to_candidate"] for r in rows if r["step"] == step])),
                    "top1_agreement": float(np.mean([r["top1_agreement"] for r in rows if r["step"] == step])),
                    "mean_top10_overlap": float(np.mean([r["top10_overlap"] for r in rows if r["step"] == step])),
                    "max_logit_abs": max(r["logit_max_abs"] for r in rows if r["step"] == step)} for step in range(horizon + 1)}}
    return scores


def audit_cases(report, cases, verifier):
    lookup = {(r['scenario'], r['arm']): r for r in report['comparisons'] if r['step'] == 0}
    rows = []
    for scenario, case in cases.items():
        expected = verifier(case)
        if expected != report['reference_tasks'][scenario]['expected_choice']:
            raise ValueError('recorded expected answer differs from external verifier')
        original = lookup[scenario, 'identity']['candidate_choice']
        item = {'scenario': scenario, 'prompt': case['text'], 'answers': case['answers'],
                'expected_choice': 'AB'[expected], 'expected_answer': case['answers'][expected], 'choices': {}}
        for arm in report['probe_manifest']['arm_names']:
            row = lookup[scenario, arm]
            if row['reference_choice'] != original:
                raise ValueError('inconsistent reference answer')
            value = row['candidate_choice']
            category = ('unchanged_correct' if value == expected else 'unchanged_wrong') if value == original else (
                'corrected_original' if value == expected else 'degraded_original')
            item['choices'][arm] = {'choice': 'AB'[value], 'answer': case['answers'][value],
                                    'correct': value == expected, 'relation_to_original': category}
        rows.append(item)
    return {'summary': answer_transitions(report), 'cases': rows}
