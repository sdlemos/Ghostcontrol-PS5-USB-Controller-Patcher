from pathlib import Path
import subprocess
import tempfile


root = Path(__file__).resolve().parents[2]
src = root / "core/src"
test = root / "core/tests/bluetooth/test_startup_recovery.c"
with tempfile.TemporaryDirectory(prefix="gc-bt-startup-") as tmp:
    executable = Path(tmp) / "test-startup-recovery"
    subprocess.run([
        "cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pthread",
        "-ffunction-sections", "-Wl,--gc-sections",
        "-I", str(src), "-I", str(src / "bt"),
        str(test), "-o", str(executable),
    ], check=True)
    subprocess.run([str(executable)], cwd=tmp, check=True)
print("PASS Bluetooth startup failure, checked release, and retry")
