"""Deterministic bounded reservoir replay; no model, task or file knowledge."""
import copy


def reservoir(memory, seen, observations, capacity, rng):
    result = copy.deepcopy(memory)
    for observation in observations:
        seen += 1
        if len(result) < capacity:result.append(copy.deepcopy(observation))
        else:
            index = int(rng.integers(0,seen))
            if index < capacity:result[index] = copy.deepcopy(observation)
    return result, seen


def sample(memory, count, rng):
    if not memory or count == 0:return []
    indices = rng.choice(len(memory),min(count,len(memory)),replace=False)
    return [copy.deepcopy(memory[int(i)]) for i in indices]
