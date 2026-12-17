"""Deterministic bounded arithmetic fixtures and an independent exact verifier."""
import json
from pathlib import Path


def answer(task):
    a, b = task["a"], task["b"]
    if type(a) is not int or type(b) is not int or not (1 <= a <= 200 and 1 <= b <= 20):
        raise ValueError("unsupported arithmetic operands")
    kind = task["kind"]
    if kind == "add":
        return a + b
    if kind == "subtract":
        return a - b
    if kind == "multiply":
        return a * b
    if kind == "remainder":
        return a % b
    raise ValueError("unsupported arithmetic rule")


def render(task, options):
    symbols = {"add": "+", "subtract": "-", "multiply": "*", "remainder": "%"}
    extra = " (integer remainder)" if task["kind"] == "remainder" else ""
    return (f"Compute {task['a']} {symbols[task['kind']]} {task['b']}{extra}. Choose A or B.\n"
            f"A: {options[0]}\nB: {options[1]}\nAnswer:")


def verify(case):
    options = case["answers"]
    result = answer(case["task"])
    if len(options) != 2 or any(type(v) is not int for v in options) or options.count(result) != 1:
        raise ValueError("ambiguous or invalid answer choices")
    if case["text"] != render(case["task"], options) or case["choices_text"] != [" A", " B"]:
        raise ValueError("task metadata does not match rendered prompt")
    return options.index(result)


def fixtures():
    result = []
    for i in range(32):
        task = {"kind": ("add", "subtract", "multiply", "remainder")[i % 4], "a": 7 + 3 * i, "b": 2 + i % 9}
        correct = answer(task)
        options = [correct, correct + 1] if (i + i // 4) % 2 == 0 else [correct - 1, correct]
        split = "discovery" if i < 8 else "train" if i < 20 else "calibration" if i < 24 else "validation" if i < 28 else "evaluation"
        case = {"scenario": f"arithmetic-{i:02}", "split": split, "task": task, "answers": options,
                "choices_text": [" A", " B"], "text": render(task, options)}
        verify(case)
        result.append(case)
    return result


if __name__ == "__main__":
    Path(__file__).with_name("task-cases.jsonl").write_text("".join(json.dumps(c) + "\n" for c in fixtures()))
