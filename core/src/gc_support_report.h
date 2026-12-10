/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef enum { GC_SUPPORT_UNKNOWN, GC_SUPPORT_USB, GC_SUPPORT_BT } GcSupportTransport;
typedef struct {
    unsigned slot, virtual_slot; /* one-based; virtual slot 0 means unassigned */
    GcSupportTransport transport;
    uint16_t vid, pid;
    int decoded, ready, code;
    const char *stage, *first_failure; /* Internal diagnostic tokens only. */
} GcSupportSlot;
typedef struct {
    const char *version, *revision;
    int startup_tcp_error, radio_open;
    unsigned radio_open_failures, radio_transport_losses;
    const char *classic_pair_outcome;
    unsigned classic_pair_status, classic_pair_attempts, classic_ssp_error;
} GcSupportSystem;

int gc_support_report_write(const char *root, const GcSupportSlot *slots, size_t count,
                            const GcSupportSystem *system, char *path, size_t capacity);
