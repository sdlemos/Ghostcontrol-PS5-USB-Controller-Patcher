/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <stdint.h>

typedef struct {
    int slot;
    uint64_t generation;
} GcHandoffEndpoint;

typedef struct {
    uint64_t generation;
    uint64_t sequence;
    int ready;
} GcHandoffSample;

/* One route per virtual slot. An empty source[0].generation means no route. */
typedef struct {
    GcHandoffEndpoint source[2];
    uint64_t virtual_generation;
    int active;
    int failover_enabled;
    int neutral_pending;
    int fresh_pending;
    uint64_t sample_floor;
} GcHandoffRoute;

typedef enum {
    GC_HANDOFF_REMOVE,
    GC_HANDOFF_NEUTRAL,
    GC_HANDOFF_INPUT,
} GcHandoffOutput;

static inline void gc_handoff_cutover(GcHandoffRoute *route, int active,
                                      uint64_t sample_sequence)
{
    route->active = active;
    route->neutral_pending = route->fresh_pending = 1;
    route->sample_floor = sample_sequence;
}

static inline void gc_handoff_start(GcHandoffRoute *route, GcHandoffEndpoint from,
                                    GcHandoffEndpoint to, uint64_t to_sequence,
                                    int standby_only)
{
    *route = (GcHandoffRoute){ .source = {from, to},
        .virtual_generation = from.generation, .failover_enabled = standby_only };
    if (!standby_only) gc_handoff_cutover(route, 1, to_sequence);
}

static inline GcHandoffOutput gc_handoff_step(GcHandoffRoute *route,
                                              const GcHandoffSample samples[2])
{
    int active = route->active;
    if (samples[active].generation != route->source[active].generation) {
        if (!route->failover_enabled) return GC_HANDOFF_REMOVE;
        active = 1 - active;
        if (samples[active].generation != route->source[active].generation ||
            !samples[active].ready) return GC_HANDOFF_REMOVE;
        gc_handoff_cutover(route, active, samples[active].sequence);
    }
    if (!samples[active].ready || route->neutral_pending) return GC_HANDOFF_NEUTRAL;
    if (route->fresh_pending && samples[active].sequence == route->sample_floor)
        return GC_HANDOFF_NEUTRAL;
    route->fresh_pending = 0;
    return GC_HANDOFF_INPUT;
}

static inline void gc_handoff_neutral_sent(GcHandoffRoute *route)
{
    route->neutral_pending = 0;
}
