#!/usr/bin/env python3
"""Test connection history across retry/reuse and explicit user selection."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
test = r"""
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "bt/vpad_connection_report.h"

static int32_t main_user(void) { return 0x100; }
static struct { uint32_t preferred_user; } g_slot[4];
static int sceUserServiceGetLoginUserIdList(int32_t *out) {
    const int32_t valid[4] = {0x100, 0x200, 0, -1};
    memcpy(out, valid, sizeof valid);
    return 0;
}
static int sceUserServiceGetInitialUser(int32_t *initial) {
    *initial = 0x100;
    return 0;
}
static int open_fixture(const char *path, int flags) {
    return open(strrchr(path, '/') + 1, flags);
}
#define open open_fixture
SUBJECT
#undef open

static void write_preference(const char *path, const char *value)
{
    FILE *file = fopen(path, "w");
    assert(file);
    assert(fputs(value, file) >= 0 && fclose(file) == 0);
}

int main(void)
{
    const int32_t users[4] = {0x100, 0x200, 0, -1};
    assert(vpad_explicit_user(users, 0x100, "other") == 0x200);
    assert(vpad_explicit_user(users, 0x200, "other") == 0x100);
    assert(vpad_explicit_user(users, 0x100, "0x200") == 0x200);
    assert(vpad_explicit_user(users, 0x100, "300") == -1);
    assert(vpad_explicit_user(users, 0x100, "100000100") == -1);
    assert(vpad_explicit_user(users, 0x100, "0") == -1);
    assert(vpad_explicit_user(users, 0x100, "-1") == -1);
    assert(vpad_explicit_user(users, 0x100, "") == -1);

    const char *reason = "no_user";
    assert(slot_user(0, &reason) == 0x100);
    write_preference("bind_user_1", "  0x200\r\n");
    write_preference("bind_user_2", "100\n");
    assert(slot_user(0, &reason) == 0x200);
    assert(slot_user(1, &reason) == 0x100);
    g_slot[1].preferred_user = 0x200;
    assert(slot_user(1, &reason) == 0x200);
    g_slot[1].preferred_user = 0x300;
    assert(slot_user(1, &reason) == 0x100);
    write_preference("bind_user_2", "300\n");
    assert(slot_user(1, &reason) == -1 && !strcmp(reason, "slot_user_not_signed_in"));
    assert(mkfifo("bind_user_3", 0600) == 0);
    assert(slot_user(2, &reason) == -1 && !strcmp(reason, "user_rule_unavailable"));
    assert(symlink("bind_user_1", "bind_user_4") == 0);
    assert(slot_user(3, &reason) == -1 && !strcmp(reason, "user_rule_unavailable"));

    VpadConnectionCheck usb = {0}, bt = {0};
    vpad_report_track(&usb, 1, 100);
    vpad_report_track(&bt, 2, 120);
    assert(usb.bound_user == -1 && bt.bound_user == -1);
    assert(vpad_report_note(&bt, "klog_open", "none", "tcp_refused", 61, 150));
    assert(!vpad_report_note(&bt, "preflight", "tcp", "log_eof", 0, 180));
    assert(!strcmp(bt.first_failure.reason, "tcp_refused"));
    assert(!strcmp(bt.first_failure.step, "klog_open"));
    assert(!strcmp(bt.first_failure.klog, "none"));
    assert(bt.first_failure.code == 61 && bt.first_failure.elapsed_ms == 30);
    assert(!usb.first_failure.reason);

    vpad_report_track(&bt, 2, 200);
    assert(!strcmp(bt.step, "queued") && !*bt.reason);
    assert(!vpad_report_note(&bt, "bound", "tcp", "", 0, 220));
    bt.bound_user = 0x200;
    usb.bound_user = 0x100;
    assert(!vpad_report_note(&bt, "ready", NULL, "", 0, 230));
    assert(bt.bound_user == 0x200 && usb.bound_user == 0x100);
    assert(bt.first_failure.elapsed_ms == 30);

    VpadConnectionCheck report = bt;
    vpad_report_current(&report, 0, "disabled_or_ignored");
    assert(!strcmp(report.step, "physical") && report.bound_user == -1);
    assert(!strcmp(report.reason, "disabled_or_ignored"));
    assert(!strcmp(report.first_failure.reason, "tcp_refused"));
    report = bt;
    vpad_report_current(&report, 0, NULL);
    assert(!strcmp(report.step, "physical") && report.bound_user == -1);

    vpad_report_track(&bt, 3, 400);
    assert(!bt.first_failure.reason && bt.bound_user == -1);
    assert(usb.bound_user == 0x100);
}
"""
source = (root / "core/src/bt/ps5_vpad.c").read_text()
start = source.index("static int32_t slot_user(")
end = source.index("#ifndef GC_VPAD_RAISE_CREDS", start)
with tempfile.TemporaryDirectory() as folder:
    exe = Path(folder) / "vpad_report"
    subprocess.run(
        ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(root / "core/src"),
         "-x", "c", "-", "-o", str(exe)],
        input=test.replace("SUBJECT", source[start:end]), text=True, check=True,
    )
    subprocess.run([str(exe)], cwd=folder, timeout=5, check=True)
print("PASS: per-occurrence first failure, retry, slot reuse and independent user selection")
