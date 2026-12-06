#!/usr/bin/env python3
"""Exercise the capture's clock, generation binding and byte budget."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
test = r"""
#include <assert.h>
#include <string.h>
#include "gc_setup_trace.h"

int main(void)
{
    GcSetupTrace trace = {0};
    assert(!gc_setup_trace_start(&trace, 0, 100));
    assert(gc_setup_trace_start(&trace, 42, 100));
    assert(!gc_setup_trace_start(&trace, 43, 101));
    assert(gc_setup_trace_state(&trace, 42, 100) == GC_TRACE_RECORDING);
    assert(gc_setup_trace_state(&trace, 43, 100) == GC_TRACE_SOURCE_CHANGED);
    assert(gc_setup_trace_sample(&trace, 100));
    assert(!gc_setup_trace_sample(&trace, 149));
    assert(gc_setup_trace_sample(&trace, 150));
    assert(gc_setup_trace_state(&trace, 42, 30100) == GC_TRACE_COMPLETE);
    gc_setup_trace_stop(&trace);
    assert(gc_setup_trace_state(&trace, 42, 30100) == GC_TRACE_INACTIVE);
    assert(gc_setup_trace_start(&trace, 43, 40000));
    assert(gc_setup_trace_sample(&trace, 40000));

    uint8_t raw[GC_SETUP_TRACE_RAW_MAX + 1];
    for (size_t i = 0; i < sizeof raw; ++i) raw[i] = 0xa5;
    char text[GC_SETUP_TRACE_RAW_MAX * 2 + 1];
    assert(gc_setup_trace_hex(raw, sizeof raw, text) == GC_SETUP_TRACE_RAW_MAX);
    assert(strlen(text) == GC_SETUP_TRACE_RAW_MAX * 2);
    assert(!strncmp(text, "a5a5", 4));
    assert(gc_setup_trace_hex(NULL, 0, text) == 0 && !*text);
}
"""
with tempfile.TemporaryDirectory() as folder:
    exe = Path(folder) / "setup_trace"
    subprocess.run(
        ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(root / "core/src"),
         "-x", "c", "-", "-o", str(exe)],
        input=test, text=True, check=True,
    )
    subprocess.run([str(exe)], check=True)
print("PASS: guided input capture bound to one controller, duration, rate and raw limit")
