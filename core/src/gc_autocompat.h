/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "gc_hid.h"

#define GC_AUTOCOMPAT_TEXT_MAX 4096
#define GC_AUTOCOMPAT_LABEL_MAX 48

typedef enum { GC_AUTO_USB, GC_AUTO_BT_CLASSIC } GcAutoTransport;

typedef struct {
    GcAutoTransport transport;
    uint8_t descriptor[32];
    uint16_t vid, pid, report_length;
    uint8_t interface_number, report_id;
} GcAutoKey;

typedef struct {
    GcAutoKey key;
    char brand[GC_AUTOCOMPAT_LABEL_MAX], model[GC_AUTOCOMPAT_LABEL_MAX];
    char revision[GC_AUTOCOMPAT_LABEL_MAX];
    GcProfile profile;
} GcAutoProfile;

typedef struct {
    uint64_t sequence;
    uint32_t button;
    int neutral, pressed, passed;
} GcAutoCheck;

int gc_autocompat_same(const GcAutoKey *a, const GcAutoKey *b);
int gc_autocompat_single_input(const GcHidLayout *layout, uint8_t report_id);
int gc_autocompat_matches_layout(const GcAutoProfile *entry, const GcHidLayout *layout);
int gc_autocompat_parse(const char *text, size_t size, GcAutoProfile *out);
int gc_autocompat_serialize(const GcAutoProfile *entry, char *text, size_t size);
int gc_autocompat_map(const GcAutoProfile *entry, const GcAutoKey *key,
    const GcHidLayout *layout, const uint8_t *raw, size_t size, ScePadData *pad);

void gc_autocompat_check_start(GcAutoCheck *check, uint32_t button, uint64_t sequence,
                               uint32_t current_buttons);
void gc_autocompat_check_feed(GcAutoCheck *check, uint64_t sequence, uint32_t buttons);
