/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *step, *klog, *reason;
    int32_t code;
    long elapsed_ms;
} VpadFirstFailure;

typedef struct {
    uint64_t generation;
    const char *step, *klog, *reason;
    int32_t code, bound_user;
    long started_ms;
    VpadFirstFailure first_failure;
} VpadConnectionCheck;

static inline void vpad_report_track(VpadConnectionCheck *check, uint64_t generation, long now)
{
    const int same_connection = generation && check->generation == generation;
    const VpadFirstFailure first = same_connection ? check->first_failure : (VpadFirstFailure){0};
    const long started = same_connection ? check->started_ms : now;
    *check = (VpadConnectionCheck){
        .generation = generation, .step = "queued", .klog = "none", .reason = "",
        .bound_user = -1, .started_ms = started, .first_failure = first,
    };
}

static inline int vpad_report_note(VpadConnectionCheck *check, const char *step, const char *klog,
                                   const char *reason, int32_t code, long now)
{
    check->step = step;
    if (klog) check->klog = klog;
    check->reason = reason;
    check->code = code;
    if (!check->generation || !*reason || check->first_failure.reason) return 0;
    check->first_failure = (VpadFirstFailure){
        step, check->klog, reason, code, now >= check->started_ms ? now - check->started_ms : 0,
    };
    return 1;
}

/* A successful past injection is not evidence that output is still live. Keep
 * the first failure, but never expose an old binding as the current owner. */
static inline void vpad_report_current(VpadConnectionCheck *check, int live, const char *blocked)
{
    if (!blocked && (live || strcmp(check->step, "ready"))) return;
    check->step = "physical";
    check->klog = "none";
    check->reason = blocked ? blocked : "";
    check->code = 0;
    check->bound_user = -1;
}

static inline int32_t vpad_explicit_user(const int32_t login[4], int32_t initial, const char *want)
{
    if (!want || !*want) return -1;
    if (strcmp(want, "other") == 0) {
        for (int i = 0; i < 4; ++i)
            if (login[i] != -1 && login[i] != 0 && login[i] != initial) return login[i];
        return -1;
    }
    if (!isxdigit((unsigned char)want[0])) return -1;
    char *end;
    errno = 0;
    const unsigned long value = strtoul(want, &end, 16);
    if (errno || end == want || *end || !value || value >= UINT32_MAX) return -1;
    for (int i = 0; i < 4; ++i)
        if (login[i] != -1 && (uint32_t)login[i] == value) return login[i];
    return -1;
}
