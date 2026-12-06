#!/usr/bin/env python3
"""Exercise the service update commands with deterministic GitHub and filesystem fakes."""

import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
HARNESS = r'''
#define _DEFAULT_SOURCE
#include <assert.h>
#include <stdint.h>
#define GC_APP_SERVICE_NO_MAIN 1
#define GC_APP_UPDATE 1
#include "gc_app_service.c"

static int fail_upstream, fail_integrity, downloads, verifications, arms;
static GcUpdateSource downloaded_source;
static char downloaded_tag[GC_UPDATE_TAG_MAX];

int gc_config_snapshot(GcConfigStore *store, GcRuntimeConfig *runtime,
                       uint64_t *revision)
{
    (void)store; (void)revision;
    memset(runtime, 0, sizeof(*runtime));
    runtime->update_enabled = 1;
    return 0;
}

int gc_install_read_version(const char *path, char *out, size_t cap)
{
    (void)path;
    snprintf(out, cap, "2.2.8");
    return 0;
}

int gc_update_check_source(GcUpdateSource source, const char *installed,
                            int include, GcUpdateInfo *info, char *error, size_t cap)
{
    assert(!strcmp(installed, "2.2.8"));
    assert(include == 0);
    if (source == GC_UPDATE_STONEDMODDER && fail_upstream) {
        snprintf(error, cap, "mock HTTP 503");
        return -1;
    }
    info->source = source;
    info->available = 1;
    snprintf(info->tag, sizeof(info->tag), "%s",
             source == GC_UPDATE_SDLEMOS ? "v2.2.9" : "v2.2.10");
    return 0;
}

int gc_install_pending(void) { return 0; }

int gc_update_download(const char *root, const GcUpdateInfo *info,
                       char *error, size_t cap)
{
    (void)root; (void)error; (void)cap;
    downloaded_source = info->source;
    strcpy(downloaded_tag, info->tag);
    ++downloads;
    return 0;
}

int gc_update_verify_staged(const char *root, const GcUpdateInfo *info,
                            char *error, size_t cap)
{
    (void)root;
    assert(info->source == downloaded_source && !strcmp(info->tag, downloaded_tag));
    ++verifications;
    if (fail_integrity) {
        snprintf(error, cap, "mock SHA-256 failure");
        return -1;
    }
    return 0;
}

int gc_install_stage(const char *archive, const char *title, const char *version,
                     const char *work, char *out, size_t cap, unsigned *files,
                     char *error, size_t error_cap)
{
    (void)archive; (void)work; (void)error; (void)error_cap;
    assert(!strcmp(title, "PPSA62838") && !strcmp(version, downloaded_tag + 1));
    snprintf(out, cap, "%s", version);
    *files = 1;
    return 0;
}

int gc_install_arm(const char *title, const char *target, const char *work,
                   const char *version, char *error, size_t cap)
{
    (void)title; (void)target; (void)work; (void)version; (void)error; (void)cap;
    ++arms;
    return 0;
}

int gc_update_rollback(const char *root, char *error, size_t cap)
{
    (void)root; (void)error; (void)cap;
    return 0;
}

static void command(GcAppService *s, const char *name, const char *arg,
                    int succeeds, const char *expected)
{
    char out[8192] = "";
    assert(!pthread_mutex_lock(&s->mutex));
    int rc = app_update_command(s, name, arg, out, sizeof(out));
    assert(!pthread_mutex_unlock(&s->mutex));
    assert((rc == 0) == succeeds);
    assert(strstr(out, expected));
}

int main(void)
{
    GcAppService service = {.mutex = PTHREAD_MUTEX_INITIALIZER,
                            .config = (GcConfigStore *)(uintptr_t)1, .log_fd = -1};
    command(&service, "UPDATE_CHECK", "", 1, "\"recommendation\":\"stonedmodder\"");
    command(&service, "UPDATE_DOWNLOAD", "", 0, "update_selection_required");
    command(&service, "UPDATE_DOWNLOAD", "sdlemos/v2.2.10", 0, "update_selection_stale");
    command(&service, "UPDATE_DOWNLOAD", "sdlemos/v2.2.9", 1, "\"source\":\"sdlemos\"");
    command(&service, "UPDATE_INSTALL", "stonedmodder/v2.2.10", 0, "update_download_required");
    fail_integrity = 1;
    command(&service, "UPDATE_INSTALL", "sdlemos/v2.2.9", 0, "update_failed");
    assert(downloads == 1 && verifications == 1 && arms == 0);
    fail_integrity = 0;
    command(&service, "UPDATE_INSTALL", "sdlemos/v2.2.9", 0, "update_download_required");
    command(&service, "UPDATE_DOWNLOAD", "sdlemos/v2.2.9", 1, "\"staged\":true");
    command(&service, "UPDATE_INSTALL", "sdlemos/v2.2.9", 1, "\"apply_pending\":true");
    assert(downloads == 2 && verifications == 2 && arms == 1);
    command(&service, "UPDATE_DOWNLOAD", "stonedmodder/v2.2.10", 1, "\"source\":\"stonedmodder\"");
    command(&service, "UPDATE_ROLLBACK", "", 1, "\"rolled_back\":true");
    command(&service, "UPDATE_INSTALL", "stonedmodder/v2.2.10", 0, "update_download_required");
    fail_upstream = 1;
    command(&service, "UPDATE_CHECK", "", 1, "\"recommendation\":\"sdlemos\"");
    command(&service, "UPDATE_DOWNLOAD", "stonedmodder/v2.2.10", 0, "update_selection_stale");
    service.update_busy = 1;
    command(&service, "UPDATE_CHECK", "", 0, "update_busy");
    assert(downloads == 3 && arms == 1);
    return 0;
}
'''

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        temp = pathlib.Path(directory)
        source = temp / "updater_sources.c"
        source.write_text(HARNESS, encoding="utf-8")
        binary = temp / "updater_sources"
        flags = subprocess.check_output(["pkg-config", "--cflags", "--libs", "json-c"], text=True).split()
        subprocess.run([
            "cc", "-std=c11", "-ffunction-sections", "-fdata-sections", "-pthread",
            "-I", str(ROOT / "core/src"), str(source),
            str(ROOT / "core/src/gc_update_policy.c"), str(ROOT / "core/src/gc_ipc.c"),
            "-Wl,--gc-sections", "-o", str(binary), *flags,
        ], check=True)
        subprocess.run([binary], check=True)
    print("PASS: independent update channels, explicit selection and verified staging")
