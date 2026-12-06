/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <stddef.h>
#include <stdint.h>

enum { GC_SETUP_TRACE_RAW_MAX = 96, GC_SETUP_TRACE_MS = 30000, GC_SETUP_TRACE_INTERVAL_MS = 50 };

typedef struct {
    uint64_t generation, started_ms, next_ms;
} GcSetupTrace;

typedef enum {
    GC_TRACE_INACTIVE,
    GC_TRACE_RECORDING,
    GC_TRACE_COMPLETE,
    GC_TRACE_SOURCE_CHANGED
} GcSetupTraceState;

static inline int gc_setup_trace_start(GcSetupTrace *trace, uint64_t generation, uint64_t now)
{
    if (trace->generation || !generation) return 0;
    *trace = (GcSetupTrace){generation, now, now};
    return 1;
}

static inline GcSetupTraceState gc_setup_trace_state(const GcSetupTrace *trace,
                                                     uint64_t generation, uint64_t now)
{
    if (!trace->generation) return GC_TRACE_INACTIVE;
    if (trace->generation != generation) return GC_TRACE_SOURCE_CHANGED;
    if (now < trace->started_ms || now - trace->started_ms >= GC_SETUP_TRACE_MS)
        return GC_TRACE_COMPLETE;
    return GC_TRACE_RECORDING;
}

static inline void gc_setup_trace_stop(GcSetupTrace *trace)
{
    *trace = (GcSetupTrace){0};
}

static inline int gc_setup_trace_sample(GcSetupTrace *trace, uint64_t now)
{
    if (gc_setup_trace_state(trace, trace->generation, now) != GC_TRACE_RECORDING ||
        now < trace->next_ms) return 0;
    trace->next_ms = now + GC_SETUP_TRACE_INTERVAL_MS;
    return 1;
}

static inline size_t gc_setup_trace_hex(const uint8_t *raw, size_t count,
                                        char out[GC_SETUP_TRACE_RAW_MAX * 2 + 1])
{
    static const char hex[] = "0123456789abcdef";
    const size_t size = count < GC_SETUP_TRACE_RAW_MAX ? count : GC_SETUP_TRACE_RAW_MAX;
    for (size_t i = 0; i < size; ++i) {
        out[i * 2] = hex[raw[i] >> 4];
        out[i * 2 + 1] = hex[raw[i] & 15u];
    }
    out[size * 2] = 0;
    return size;
}
