#!/usr/bin/env python3
"""Exercise stick measurement, explicit save, and exact-peer persistence."""
from pathlib import Path
import subprocess
import tempfile


root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as temporary:
    exe = Path(temporary) / "test_stick_calibration"
    subprocess.run(
        ["cc", "-std=gnu11", "-Wall", "-Wextra", "-Wshadow", "-Werror", "-pthread",
         "-Icore/src", "core/tests/test_stick_calibration.c", "core/src/gc_stick_calibration.c",
         "core/src/gc_file_safety.c", "-o", str(exe)], cwd=root, check=True,
    )
    subprocess.run([str(exe)], check=True)
