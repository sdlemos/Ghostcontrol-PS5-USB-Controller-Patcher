/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#define GC_TITLE_ID_SIZE 10
#define GC_TITLE_PAUSE_MAX 16
typedef struct {
    size_t count;
    char title[GC_TITLE_PAUSE_MAX][GC_TITLE_ID_SIZE];
} GcTitlePause;

int gc_title_id(const char *raw, char out[GC_TITLE_ID_SIZE]);
int gc_title_pause_load(GcTitlePause *rules, const char *root);
int gc_title_pause_matches(const GcTitlePause *rules, const char *title);
int gc_title_pause_update(GcTitlePause *rules, const char *root, const char *title, int add);
