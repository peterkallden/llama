"""Fixed fresh contexts and exact scoring rules; never imported by the numerical core."""


PARTITIONS = (("discovery", 8, 100), ("train", 16, 200), ("calibration", 24, 300),
              ("evaluation", 16, 400), ("condensation_final", 16, 500))


def correct(task):
    n, kind = task["n"], task["kind"]
    if kind == "sum": return str(600 + n + 23 + n % 17)
    if kind == "copy": return f"cypress{n}"
    if kind == "product": return str((17 + n % 31) * (3 + n % 7))
    if kind == "maximum": return str(900 + n)
    if kind == "conditional": return "low" if n % 3 == 0 else "high"
    if kind == "lookup": return f"elm{n}"
    if kind == "sorting": return f"{n + 1},{n + 4},{n + 8}"
    if kind == "exclusion": return f"blue{n}"
    raise ValueError("unsupported fixed calibration task")


def render(task, answers):
    n, kind = task["n"], task["kind"]
    if kind == "sum": question = f"{600 + n}+{23 + n % 17}=?"
    elif kind == "copy": question = f"Copy exactly: cypress{n}"
    elif kind == "product": question = f"Python: y={17 + n % 31}*{3 + n % 7}. y=?"
    elif kind == "maximum": question = f"Largest: {800 + n},{900 + n},{700 + n}?"
    elif kind == "conditional": question = f"If n<{n + (2 if n % 3 == 0 else -2)} output low, else high. n={n}. Output?"
    elif kind == "lookup": question = f"Table: P=oak{n};Q=elm{n}. Value of Q?"
    elif kind == "sorting": question = f"Sort ascending: {n + 8},{n + 1},{n + 4}."
    elif kind == "exclusion": question = f"Set: red{n},blue{n}. Remove red{n}. Remaining?"
    else: raise ValueError("unsupported fixed calibration prompt")
    return f"{question}\nA: {answers[0]}\nB: {answers[1]}\nAnswer:"


def verify(case):
    expected = correct(case["task"])
    if (len(case["answers"]) != 2 or case["answers"].count(expected) != 1 or
            case["text"] != render(case["task"], case["answers"]) or case["choices_text"] != [" A", " B"]):
        raise ValueError("invalid fixed calibration case")
    return case["answers"].index(expected)


def fixtures(partitions=PARTITIONS):
    kinds = ("sum", "copy", "product", "maximum", "conditional", "lookup", "sorting", "exclusion")
    result = {}
    for role, count, base in partitions:
        cases = []
        for i in range(count):
            task = {"kind": kinds[i % len(kinds)], "n": base + i}
            expected = correct(task)
            if task["kind"] in ("sum", "product", "maximum"): wrong = str(int(expected) + 1)
            elif task["kind"] == "copy": wrong = f"cyperss{task['n']}"
            elif task["kind"] == "conditional": wrong = "high" if expected == "low" else "low"
            elif task["kind"] == "lookup": wrong = f"oak{task['n']}"
            elif task["kind"] == "sorting": wrong = f"{task['n'] + 8},{task['n'] + 4},{task['n'] + 1}"
            else: wrong = f"red{task['n']}"
            answers = [expected, wrong] if (i // 8 + i % 8) % 2 == 0 else [wrong, expected]
            case = {"scenario": f"independent-{role}-{i:02}", "split": "evaluation" if role == "condensation_final" else role,
                "partition_role": role, "task": task, "answers": answers, "choices_text": [" A", " B"], "text": render(task, answers)}
            verify(case)
            cases.append(case)
        result[role] = cases
    return result
