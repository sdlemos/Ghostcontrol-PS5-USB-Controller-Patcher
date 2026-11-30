from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
sources = root / "core/src/bt"
test = root / "core/tests/bluetooth/test_le_setup_refusal.c"
with tempfile.TemporaryDirectory(prefix="gc-le-setup-") as tmp:
    binary = Path(tmp) / "test-le-setup"
    subprocess.run([
        "cc", "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror",
        "-ffunction-sections", "-Wl,--gc-sections", "-I", str(sources),
        str(test), str(sources / "le.c"), str(sources / "util.c"), "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], cwd=tmp, check=True)
print("PASS rejected LE scan configuration keeps the LE path inactive")
