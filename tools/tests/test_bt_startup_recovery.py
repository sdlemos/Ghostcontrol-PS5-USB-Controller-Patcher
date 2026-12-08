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

static void test_saved_profile_resolution(void)
{
    static GcConfigStore store = {
        .lock = PTHREAD_MUTEX_INITIALIZER, .instance_policy_valid = 1, .profile_count = 2,
        .profiles = {
            {.id = "first", .enabled = 1, .match_vid = 0x054c, .match_pid = 0x05c4,
             .protocol = "ds4"},
            {.id = "preferred", .enabled = 1, .match_vid = 0x054c, .match_pid = 0x05c4,
             .protocol = "ds4"},
        },
    };
    strcpy(store.runtime.active_profile, "auto");
    const GcControllerMatch controller = {
        .session_id = "00000000000000000000000000000001", .path = "bt:0",
        .protocol = "ds4", .vid = 0x054c, .pid = 0x05c4,
        .connection_generation = 1, .occurrence_generation = 1,
        .transport = GC_INSTANCE_TRANSPORT_CLASSIC,
        .interface_index = -1, .interface_number = -1, .alternate_setting = -1,
    };
    GcControllerResolution resolved;

    assert(gc_config_resolve_controller(&store, &controller, &resolved) == 0);
    assert(resolved.has_profile && !strcmp(resolved.profile.id, "first"));
    assert(gc_config_resolve_controller_preferred(&store, &controller, "preferred", &resolved) == 0);
    assert(resolved.has_profile && !strcmp(resolved.profile.id, "preferred"));
    store.profiles[1].enabled = 0;
    assert(gc_config_resolve_controller_preferred(&store, &controller, "preferred", &resolved) == 0);
    assert(resolved.has_profile && !strcmp(resolved.profile.id, "first"));
    assert(pthread_mutex_destroy(&store.lock) == 0);
}

int main(void)
{
    test_saved_profile_resolution();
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
        "-I", str(src), str(source), str(src / "gc_ini.c"), str(src / "gc_profile.c"), "-lm",
        "-o", str(executable),
    ], check=True)
    subprocess.run([str(executable)], cwd=tmp, check=True)
print("PASS Bluetooth startup compatibility and saved profile resolution")
