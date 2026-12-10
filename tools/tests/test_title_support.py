from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
src = root / "core/src"
harness = r'''
#include "gc_title_pause.h"
#include "gc_support_report.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

int main(int argc, char **argv)
{
    assert(argc == 2);
    GcTitlePause rules = {0};
    assert(gc_title_pause_load(&rules, argv[1]) == 0);
    assert(!gc_title_pause_matches(&rules, "PPSA12345"));
    assert(gc_title_pause_update(&rules, argv[1], "bad/path", 1) < 0);
    assert(gc_title_pause_update(&rules, argv[1], "PPSA62838", 1) < 0);
    assert(gc_title_pause_update(&rules, argv[1], "ppsa12345", 1) == 0);
    assert(gc_title_pause_update(&rules, argv[1], "CUSA00001", 1) == 0);
    assert(gc_title_pause_update(&rules, argv[1], "PPSA12345", 1) == 0 && rules.count == 2);
    assert(gc_title_pause_matches(&rules, "PPSA12345") && !gc_title_pause_matches(&rules, ""));
    assert(!gc_title_pause_matches(&rules, "PPSA00000"));
    rules = (GcTitlePause){0};
    assert(gc_title_pause_load(&rules, argv[1]) == 0 && rules.count == 2);
    assert(gc_title_pause_update(&rules, argv[1], "PPSA12345", 0) == 0);
    assert(!gc_title_pause_matches(&rules, "PPSA12345") && gc_title_pause_matches(&rules, "CUSA00001"));

    const GcSupportSlot slot = {.slot=1,.transport=GC_SUPPORT_BT,.vid=0x054c,.pid=0x05c4,
        .decoded=1,.ready=1,.stage="ready",.first_failure="test_reason",.code=4};
    const GcSupportSystem system = {.version="2.3.0",.revision="abc123",
        .startup_tcp_error=61,.radio_open=0,.radio_open_failures=2,.radio_transport_losses=1,
        .classic_pair_outcome="authentication_failed",.classic_pair_status=0x22,
        .classic_pair_attempts=2,.classic_ssp_error=0x22};
    char path[512], line[2048];
    assert(gc_support_report_write(argv[1], &slot, 1, &system, path, sizeof path) == 0);
    struct stat file;
    assert(stat(path, &file) == 0 && (file.st_mode & 0777) == 0600);
    FILE *stream = fopen(path, "r");
    assert(stream);
    size_t n = fread(line, 1, sizeof line - 1, stream);
    line[n] = 0;
    assert(fclose(stream) == 0);
    assert(strstr(line, "2.3.0") && strstr(line, "054c:05c4") && strstr(line, "test_reason"));
    assert(strstr(line, "revision abc123") && strstr(line, "TCP 3232 at startup: failed"));
    assert(strstr(line, "open failures=2") && strstr(line, "transport losses=1"));
    assert(strstr(line, "Classic pairing: authentication_failed") &&
           strstr(line, "attempts=2; HCI code=0x22; last SSP error=0x22"));
    assert(!strstr(line, "MAC") && !strstr(line, "key="));
    snprintf(path, sizeof path, "%s/title-output-pause.txt", argv[1]);
    stream = fopen(path, "w");
    assert(stream && fputs("PPSA62838\n", stream) >= 0 && fclose(stream) == 0);
    assert(gc_title_pause_load(&rules, argv[1]) < 0 && rules.count == 1);
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix="gc-title-support-") as tmp:
    directory = Path(tmp)
    test = directory / "test.c"
    test.write_text(harness, encoding="utf-8")
    binary = directory / "test"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(src),
                    str(test), *(str(src / name) for name in ("gc_title_pause.c", "gc_support_report.c",
                                                             "gc_file_safety.c")),
                    "-o", str(binary)], check=True)
    subprocess.run([str(binary), tmp], check=True)
print("PASS title pause matching and persistence, private support report")
