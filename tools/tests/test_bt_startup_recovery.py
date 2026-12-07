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

with tempfile.TemporaryDirectory(prefix="gc-bt-resume-config-") as tmp:
    source = Path(tmp) / "test_resume_config.c"
    executable = Path(tmp) / "test-resume-config"
    source.write_text(r'''
#include "gc_config.c"
#include <assert.h>

int main(void)
{
    GcRuntimeConfig preferences;
    char serialized[2048], error[160];
    const char legacy[] = "[service]\nwireless_ds4=true\n";
    runtime_defaults(&preferences);
    assert(gc_ini_parse(legacy, sizeof(legacy) - 1, runtime_entry, &preferences,
                        error, sizeof error) == 0);
    assert(preferences.bluetooth_resume_saved == 1);

    preferences.bluetooth_resume_saved = 0;
    int length = serialize_runtime(&preferences, serialized, sizeof serialized);
    assert(length > 0);
    runtime_defaults(&preferences);
    assert(gc_ini_parse(serialized, (size_t)length, runtime_entry, &preferences,
                        error, sizeof error) == 0);
    assert(preferences.bluetooth_resume_saved == 0 && preferences.wireless_ds4 == 1);
    return 0;
}
''', encoding="utf-8")
    subprocess.run([
        "cc", "-std=c11", "-pthread", "-ffunction-sections", "-Wl,--gc-sections",
        "-I", str(src), str(source), str(src / "gc_ini.c"),
        "-o", str(executable),
    ], check=True)
    subprocess.run([str(executable)], cwd=tmp, check=True)
print("PASS Bluetooth startup preference and older settings compatibility")
