#!/usr/bin/env python3
"""Render terminal images for the README from real QEMU console output."""
import sys
from html import escape
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "scripts"))
sys.path.insert(0, str(ROOT / "tools" / "trace_analyzer"))
import timeline  # noqa: E402
from run_emulator import run_qemu  # noqa: E402


def terminal(command: str, lines: list) -> str:
    width = max(len(line) for line in [command, *lines]) * 8 + 40
    height = (len(lines) + 2) * 18 + 44
    rows = [f'<text x="20" y="52" fill="#8b949e">$ {escape(command)}</text>']
    for i, line in enumerate(lines):
        colour = "#3fb950" if line.startswith("ok ") or "PASS" in line else "#e6edf3"
        rows.append(f'<text x="20" y="{74 + i * 18}" fill="{colour}">{escape(line)}</text>')
    dots = "".join(f'<circle cx="{20 + i * 18}" cy="18" r="5" fill="{c}"/>'
                   for i, c in enumerate(("#ff5f56", "#ffbd2e", "#27c93f")))
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
            'font-family="DejaVu Sans Mono, Consolas, monospace" font-size="13">'
            f'<rect width="100%" height="100%" rx="8" fill="#0d1117"/>{dots}'
            f'<g xml:space="preserve" style="white-space:pre">{"".join(rows)}</g></svg>\n')


def output_of(app: str) -> str:
    return run_qemu(ROOT / "build" / "arm" / f"{app}.elf")


def main() -> None:
    out = ROOT / "docs" / "images"
    out.mkdir(parents=True, exist_ok=True)

    inversion = output_of("priority_inversion")
    waits = [line for line in inversion.splitlines() if line.startswith("high_blocked")]
    lines = []
    for (title, data), wait in zip(timeline.parse(inversion).items(), waits):
        lines += [f"== {title}", *timeline.timeline(data).splitlines(), wait, ""]
    lines.append("#  running    -  blocked on mutex")
    (out / "priority_inversion.svg").write_text(
        terminal("python3 tools/trace_analyzer/timeline.py log.txt", lines))

    for app in ("industrial_demo", "context"):
        command = f"python3 tools/scripts/run_emulator.py qemu build/arm/{app}.elf"
        (out / f"{app}.svg").write_text(terminal(command, output_of(app).splitlines()))


if __name__ == "__main__":
    main()
