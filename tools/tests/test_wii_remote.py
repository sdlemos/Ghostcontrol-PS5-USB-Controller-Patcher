from pathlib import Path
import subprocess
import tempfile


root = Path(__file__).resolve().parents[2]
src = root / "core/src/bt"
test = root / "core/tests/bluetooth/test_wii_remote.c"
with tempfile.TemporaryDirectory(prefix="gc-wii-remote-") as tmp:
    binary = Path(tmp) / "test-wii-remote"
    subprocess.run([
        "cc", "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror",
        "-I", str(src), str(test),
        *(str(src / name) for name in ("profiles.c", "util.c", "crc32.c")),
        "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], cwd=tmp, check=True)
print("PASS Wii Remote base and Nunchuk layout, accessory identification, timeout, removal and Wii U Pro separation")
