#!/usr/bin/env python3
"""Run a NexOS ELF on QEMU or Renode and return what it wrote to USART2."""
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

QEMU = os.environ.get("QEMU_SYSTEM_ARM", "qemu-system-arm")
RENODE = os.environ.get("RENODE", "/opt/renode/renode")
PLATFORM = Path(__file__).resolve().parents[1] / "renode" / "nexos_stm32f4.repl"
END_MARKERS = ("NEXOS: PASS", "NEXOS: FAIL", "NEXOS: FAULT", "PROBE: DONE", "BENCH: DONE")


def wait_for_marker(proc: subprocess.Popen, log: Path, timeout: float) -> str:
    deadline = time.monotonic() + timeout
    text = ""
    while time.monotonic() < deadline and proc.poll() is None:
        text = log.read_text(errors="replace") if log.exists() else ""
        if any(m in text for m in END_MARKERS) and text.endswith("\n"):
            break
        time.sleep(0.05)
    return text


def run_qemu(elf: Path, timeout: float = 20.0) -> str:
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "uart.log"
        cmd = [QEMU, "-machine", "netduinoplus2", "-kernel", str(elf),
               "-display", "none", "-monitor", "none", "-icount", "shift=3,sleep=off",
               "-serial", "null", "-serial", f"file:{log}"]
        with subprocess.Popen(cmd, stdout=subprocess.DEVNULL) as proc:
            text = wait_for_marker(proc, log, timeout)
            proc.kill()
        return text


def run_renode(elf: Path, timeout: float = 150.0) -> str:
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "uart.log"
        script = Path(tmp) / "run.resc"
        script.write_text(
            "mach create\n"
            f"machine LoadPlatformDescription @{PLATFORM}\n"
            f"sysbus LoadELF @{elf.resolve()}\n"
            f"sysbus.usart2 CreateFileBackend @{log} true\n"
            "start\n")
        cmd = [RENODE, "--disable-xwt", "--console", "--plain", str(script)]
        # stdin stays open so the monitor keeps running until we stop it.
        with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL) as proc:
            text = wait_for_marker(proc, log, timeout)
            proc.kill()
        return text


RUNNERS = {"qemu": run_qemu, "renode": run_renode}

if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in RUNNERS:
        sys.exit("usage: run_emulator.py {qemu|renode} firmware.elf")
    print(RUNNERS[sys.argv[1]](Path(sys.argv[2])), end="")
