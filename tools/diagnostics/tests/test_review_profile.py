"""Check the maintainer tool against the production parser and malformed submissions."""
import pathlib
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[3]
source = root / "core/src"
descriptor = "89e2f25adbb3dcb314811a7988ee99a18c7d849d350e61ef45f72afa94164f73"
profile = f"""schema=1
transport=bt-classic
vid=1234
pid=5678
interface=0
descriptor={descriptor}
report_id=0
report_length=1
brand=Example
model=Gamepad
revision=V2
hid.button.CROSS=0,0,1,9,1,0,1,1
"""
with tempfile.TemporaryDirectory() as temp:
    folder = pathlib.Path(temp)
    binary = folder / "review-profile"
    subprocess.run([
        "cc", "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror",
        "-I", str(source), str(root / "tools/diagnostics/review-profile.c"),
        *(str(source / part) for part in (
            "gc_autocompat.c", "gc_hid.c", "gc_profile.c", "gc_ini.c", "gc_rawmap.c"
        )), "-lm", "-o", str(binary),
    ], check=True)
    submitted = folder / "profile.txt"
    submitted.write_text(profile, encoding="ascii")
    result = subprocess.run([str(binary), str(submitted)], capture_output=True, text=True, check=True)
    assert f"bt-classic 1234:5678 interface=0 report=0/1 descriptor={descriptor}" in result.stdout
    assert "Example" not in result.stdout
    for bad in (profile + "serial=private\n", profile.replace("CROSS", "PS"),
                profile.replace("interface=0", "interface=1"), profile + " " * 4096):
        submitted.write_text(bad, encoding="ascii")
        result = subprocess.run([str(binary), str(submitted)], capture_output=True, text=True)
        assert result.returncode == 1 and not result.stdout
    result = subprocess.run([str(binary), str(folder / "absent")], capture_output=True, text=True)
    assert result.returncode == 2 and not result.stdout
print("PASS: community profile review uses the Toolbox parser and rejects malformed or oversized files")
