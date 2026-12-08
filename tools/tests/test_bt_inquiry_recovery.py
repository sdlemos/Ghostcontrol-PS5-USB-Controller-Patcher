from pathlib import Path
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
sources = root / "core/src/bt"
test = root / "core/tests/bluetooth/test_inquiry_recovery.c"
compiler = shlex.split(os.environ.get("CC", "cc"))
with tempfile.TemporaryDirectory(prefix="gc-inquiry-") as tmp:
    binary = Path(tmp) / "test-inquiry"
    subprocess.run(compiler + [
        "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra",
        "-pthread", "-I", str(sources), str(test),
        str(sources.parent / "gc_bluetooth.c"),
        *(str(sources / f"{name}.c") for name in (
            "util", "le", "profiles", "generic", "crc32", "smp_crypto"
        )),
        "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], cwd=tmp, check=True)
print("PASS Bluetooth inquiry recovery and reconnection using a saved bond")
