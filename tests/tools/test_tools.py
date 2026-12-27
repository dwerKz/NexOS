import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
for sub in ("benchmark", "trace_analyzer", "scripts"):
    sys.path.insert(0, str(ROOT / "tools" / sub))

import run_benchmarks as bench  # noqa: E402
import timeline  # noqa: E402

LOG = """SCENARIO s
TASK 2 low
TASK 3 high
TRACE 0 1 2 2
TRACE 2 5 2 4
TRACE 3 1 3 4
"""


def test_timeline_shows_who_held_the_cpu():
    scenario = timeline.parse(LOG)["s"]
    rows = timeline.timeline(scenario, width=6).splitlines()
    assert rows[0].endswith("|###...")
    assert rows[1].endswith("|...###")
    assert "tick 2: low priority -> 4" in rows[2]


def test_timeline_marks_time_blocked_on_a_mutex():
    log = "SCENARIO s\nTASK 3 high\nTRACE 1 2 3 2\nTRACE 4 3 3 0\n"
    rows = timeline.timeline(timeline.parse(log)["s"], width=6).splitlines()
    assert rows[0].endswith("|.---..")


def test_benchmark_counts_are_calibrated():
    text = ("BENCH calibration_200000_instructions 400000\nBENCH op 100\n"
            "BENCH tcb_bytes 80\nBENCH: DONE\n")
    assert bench.to_instructions(bench.parse(text)) == {"op": 50, "tcb_bytes": 80}


def test_truncated_benchmark_output_is_an_error():
    with pytest.raises(ValueError):
        bench.parse("BENCH op 100\n")
