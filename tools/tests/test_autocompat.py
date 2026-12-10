#!/usr/bin/env python3
"""Replay the production AutoCompat parser and HID mapper."""
import pathlib
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[2]
src = root / "core/src"
with tempfile.TemporaryDirectory() as tmp:
    binary = pathlib.Path(tmp) / "autocompat"
    subprocess.run([
        "cc", "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror",
        "-I", str(src), str(root / "core/tests/usb/test_autocompat.c"),
        *(str(src / name) for name in ("gc_autocompat.c", "gc_hid.c", "gc_profile.c", "gc_ini.c", "gc_rawmap.c")),
        "-lm", "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True)
