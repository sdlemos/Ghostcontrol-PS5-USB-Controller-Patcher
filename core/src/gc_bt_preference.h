/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef GC_BT_PREFERENCE_H
#define GC_BT_PREFERENCE_H

#include <stdint.h>

#define GC_BT_NICKNAME_MAX 48
#define GC_BT_SAVED_PROFILE_MAX 64

typedef struct {
    char nickname[GC_BT_NICKNAME_MAX];
    uint32_t user_id;           /* 0 uses the established assignment policy */
    char profile_id[GC_BT_SAVED_PROFILE_MAX]; /* empty uses normal matching */
} GcBtPreference;

enum {
    GC_BT_PREF_NICKNAME = 1u << 0,
    GC_BT_PREF_USER = 1u << 1,
    GC_BT_PREF_PROFILE = 1u << 2,
};

#endif
