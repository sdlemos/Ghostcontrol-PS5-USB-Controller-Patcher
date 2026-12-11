#!/usr/bin/env python3
"""Compile and exercise the updater's source and version policy on the host."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "core" / "src"
CC = os.environ.get("CC", "cc")

HARNESS = r"""
#include "gc_update_policy.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static GcUpdateInfo package(GcUpdateSource source, const char *owner)
{
    GcUpdateInfo info = {
        .source = source,
        .tag = "v2.2.9",
        .asset_name = "Ghostcontrol-Toolbox-2.2.9-PPSA62838.zip",
        .size = 47900001,
    };
    memset(info.sha256, 'a', 64);
    snprintf(info.url, sizeof(info.url),
             "https://github.com/%s/Ghostcontrol-PS5-USB-Controller-Patcher"
             "/releases/download/%s/%s", owner, info.tag, info.asset_name);
    return info;
}

static void order(const char *left, const char *right, int expected)
{
    int result;
    assert(gc_update_version_compare(left, right, &result) == 0);
    assert(result == expected);
}

int main(void)
{
    char error[128] = "";
    GcUpdateInfo fork = package(GC_UPDATE_SDLEMOS, "sdlemos");
    GcUpdateInfo upstream = package(GC_UPDATE_STONEDMODDER, "StonedModder");
    assert(strcmp(gc_update_source_name(fork.source), "sdlemos") == 0);
    assert(strcmp(gc_update_source_name(upstream.source), "stonedmodder") == 0);
    assert(gc_update_source_name(GC_UPDATE_SOURCE_COUNT) == NULL);
    assert(gc_update_info_validate(&fork, error, sizeof(error)) == 0);
    assert(gc_update_info_validate(&upstream, error, sizeof(error)) == 0);

    GcUpdateInfo wrong_source = fork;
    wrong_source.source = upstream.source;
    assert(gc_update_info_validate(&wrong_source, error, sizeof(error)) < 0);
    wrong_source.source = GC_UPDATE_SOURCE_COUNT;
    assert(gc_update_info_validate(&wrong_source, error, sizeof(error)) < 0);

    GcUpdateInfo wrong_tag = fork;
    strcpy(wrong_tag.tag, "v2.2.8");
    assert(gc_update_info_validate(&wrong_tag, error, sizeof(error)) < 0);

    GcUpdateInfo wrong_asset = fork;
    strcpy(wrong_asset.asset_name, "Ghostcontrol-Toolbox-2.2.8-PPSA62838.zip");
    assert(gc_update_info_validate(&wrong_asset, error, sizeof(error)) < 0);
    GcUpdateInfo suffixed = fork;
    strcat(suffixed.url, "?unrelated");
    assert(gc_update_info_validate(&suffixed, error, sizeof(error)) < 0);

    fork.sha256[0] = 'g';
    assert(gc_update_info_validate(&fork, error, sizeof(error)) < 0);
    upstream.size = GC_UPDATE_SIZE_MAX + 1;
    assert(gc_update_info_validate(&upstream, error, sizeof(error)) < 0);
    assert(!gc_update_is_app_zip("Ghostcontrol-Toolbox-../bad-PPSA62838.zip"));

    order("2.2.10", "2.2.9", 1);
    order("v2.2.8", "02.002.008", 0);
    order("2.2.8", "v2.2.8-rc.3", 1);
    order("v2.4.0", "2.4.0-beta.4", 1);
    order("v2.4.0", "2.3.0", 1);
    order("2.2.8-rc.10", "2.2.8-rc.2", 1);
    order("2.2.8-2", "2.2.8-rc", -1);
    order("2.2.8+test.3", "2.2.8+test.5", 0);
    order("2.2.8-alpha.1", "2.2.8-alpha", 1);

    int ignored;
    assert(gc_update_version_compare("2.2.8-", "2.2.8", &ignored) < 0);
    assert(gc_update_version_compare("2.2.8-rc..2", "2.2.8", &ignored) < 0);
    assert(gc_update_version_compare("2.2.8-rc/a", "2.2.8", &ignored) < 0);
    assert(gc_update_version_compare("2.2.8-rc.02", "2.2.8", &ignored) < 0);
    assert(gc_update_version_compare("2.2.8+", "2.2.8", &ignored) < 0);
}
"""


@unittest.skipUnless(shutil.which(CC), "a host C compiler is required")
class UpdatePolicyTest(unittest.TestCase):
    def test_release_identity_version_and_limits(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            harness = work / "update_policy.c"
            harness.write_text(HARNESS, encoding="utf-8")
            binary = work / "update_policy"
            subprocess.run(
                [CC, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(SRC),
                 str(harness), str(SRC / "gc_update_policy.c"), "-o", str(binary)],
                check=True,
            )
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    unittest.main()
