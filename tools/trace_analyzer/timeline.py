#!/usr/bin/env python3
"""Turn TASK/TRACE console lines into one timeline per scenario: timeline.py log.txt"""
import sys
from pathlib import Path

SWITCH, BLOCK, WAKE, PRIORITY = 1, 2, 3, 5
WAIT_MUTEX = 2


def parse(text: str) -> dict:
    """{scenario: {"tasks": {id: name}, "events": [(tick, event, id, arg)]}}"""
    scenarios, current = {}, None
    for line in text.splitlines():
        word, _, rest = line.partition(" ")
        if word == "SCENARIO":
            current = scenarios[rest] = {"tasks": {}, "events": []}
        elif current is not None and word == "TASK":
            task_id, name = rest.split()
            current["tasks"][int(task_id)] = name
        elif current is not None and word == "TRACE":
            current["events"].append(tuple(int(v) for v in rest.split()))
    return scenarios


def mutex_waits(scenario: dict, width: int) -> dict:
    """{id: set of ticks spent blocked on a mutex}"""
    since, waits = {}, {}
    for tick, event, task, arg in scenario["events"]:
        if event == BLOCK and arg == WAIT_MUTEX:
            since[task] = tick
        elif event == WAKE and task in since:
            waits.setdefault(task, set()).update(range(since.pop(task), min(tick, width)))
    for task, start in since.items():
        waits.setdefault(task, set()).update(range(start, width))
    return waits


def timeline(scenario: dict, width: int = 60) -> str:
    """'#' = held the CPU during that tick, '-' = blocked on a mutex."""
    tasks = scenario["tasks"]
    switches = [(t, task) for t, event, task, _ in scenario["events"] if event == SWITCH]
    cpu = [None] * width
    for i, (start, task) in enumerate(switches):
        end = switches[i + 1][0] if i + 1 < len(switches) else width
        for tick in range(start, min(end, width)):
            cpu[tick] = task
    pad = max((len(n) for n in tasks.values()), default=0)
    waits = mutex_waits(scenario, width)
    rows = [f"{name:>{pad}} |" + "".join(
                "#" if c == task_id else "-" if tick in waits.get(task_id, ()) else "."
                for tick, c in enumerate(cpu))
            for task_id, name in sorted(tasks.items())]
    boosts = [f"  tick {t}: {tasks[task]} priority -> {arg}"
              for t, event, task, arg in scenario["events"]
              if event == PRIORITY and task in tasks]
    return "\n".join(rows + boosts)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    for title, data in parse(Path(sys.argv[1]).read_text()).items():
        print(f"== {title}\n{timeline(data)}")
