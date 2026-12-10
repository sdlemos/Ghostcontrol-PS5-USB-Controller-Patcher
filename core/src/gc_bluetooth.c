/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Toolbox-facing Bluetooth status formatter.
 *
 * Bluetooth now runs inside the resident core (gc_bt.c) as one more input
 * source beside USB and GhostPad. This file only turns the live engine
 * snapshot into JSON the Toolbox reads, and validates its saved-device
 * requests. There are no status files, request
 * files, or a separate process any more. */
#define _POSIX_C_SOURCE 200809L
#include "gc_bluetooth.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int append(char **cursor, size_t *left, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(*cursor, *left, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= *left)
        return -1;
    *cursor += n;
    *left -= (size_t)n;
    return 0;
}

static void json_escape(const char *in, char *out, size_t out_size)
{
    size_t j = 0;
    for (size_t i = 0; in && in[i] && j + 2 < out_size; ++i) {
        unsigned char c = (unsigned char)in[i];
        if (c < 0x20)
            continue;
        if (c == '"' || c == '\\') {
            if (j + 3 >= out_size) break;
            out[j++] = '\\';
        }
        out[j++] = (char)c;
    }
    out[j] = '\0';
}

static int append_age(char **cursor, size_t *left, const char *key, long age_ms, int last)
{
    if (age_ms < 0)
        return append(cursor, left, "\"%s\":null%s", key, last ? "" : ",");
    return append(cursor, left, "\"%s\":%ld%s", key, age_ms, last ? "" : ",");
}

/* BT-R01: measured radio diagnostics. null when no engine produced a
 * snapshot; "radio" is null until a radio has been opened at least once.
 * Never includes a radio address or pairing material. */
static int append_diagnostics(const GcBtDiag *d, char **cursor, size_t *left)
{
    if (!d->at_sample_ms)
        return append(cursor, left, "null");
    if (append(cursor, left, "{\"radioOpen\":%s,", d->radio_open ? "true" : "false") != 0)
        return -1;
    if (append_age(cursor, left, "sampleAgeMs", d->sample_age_ms, 0) != 0)
        return -1;
    if (!d->measured) {
        if (append(cursor, left, "\"radio\":null,") != 0)
            return -1;
    } else {
        char usb[32] = "null";
        if (d->have_usb)
            snprintf(usb, sizeof usb, "\"%04x:%04x\"", d->usb_vid, d->usb_pid);
        if (append(cursor, left,
                   "\"radio\":{\"current\":%s,\"usb\":%s,\"interface\":%d,"
                   "\"endpoints\":{\"events\":\"0x%02x\",\"aclIn\":\"0x%02x\",\"aclOut\":\"0x%02x\","
                   "\"fromDescriptor\":%s},\"hciFunctions\":%d,\"aclMtu\":%u,"
                   "\"aclBuffers\":%d,\"le\":%s,",
                   d->radio_open ? "true" : "false", usb, d->iface, d->ep_events, d->ep_acl_in,
                   d->ep_acl_out, d->endpoints_from_descriptor ? "true" : "false",
                   d->hci_functions, d->acl_mtu, d->acl_buffers, d->le ? "true" : "false") != 0)
            return -1;
        if (append(cursor, left,
                   "\"counters\":{\"reads\":%u,\"readsEmpty\":%u,\"events\":%u,\"acl\":%u,"
                   "\"eventQueueDrops\":%u,\"aclQueueDrops\":%u,\"partialEventDrops\":%u,"
                   "\"aclStale\":%u,\"aclMalformed\":%u,\"txNoCredit\":%u,\"txFailed\":%u,"
                   "\"probes\":%u,\"resetAttempts\":%u},",
                   (unsigned)d->reads, (unsigned)d->reads_empty, (unsigned)d->events,
                   (unsigned)d->acl, (unsigned)d->event_queue_drops,
                   (unsigned)d->acl_queue_drops, (unsigned)d->partial_event_drops,
                   (unsigned)d->acl_stale, (unsigned)d->acl_malformed,
                   (unsigned)d->tx_no_credit, (unsigned)d->tx_failed,
                   (unsigned)d->probes, (unsigned)d->reset_attempts) != 0)
            return -1;
        if (append_age(cursor, left, "lastRxAgeMs", d->last_rx_age_ms, 1) != 0)
            return -1;
        if (append(cursor, left, "},") != 0)
            return -1;
    }
    char failure[256];
    json_escape(d->last_failure, failure, sizeof failure);
    if (append(cursor, left,
               "\"failures\":{\"openAttempts\":%u,\"openFailures\":%u,\"transportLosses\":%u,",
               (unsigned)d->open_attempts, (unsigned)d->open_failures,
               (unsigned)d->transport_losses) != 0)
        return -1;
    if (d->last_failure[0]) {
        if (append(cursor, left, "\"last\":\"%s\",", failure) != 0)
            return -1;
    } else if (append(cursor, left, "\"last\":null,") != 0) {
        return -1;
    }
    if (append_age(cursor, left, "lastAgeMs", d->last_failure_age_ms, 1) != 0)
        return -1;
    return append(cursor, left, "}}");
}

int gc_bluetooth_format_status(const GcBtStatus *status, char *response,
                               size_t response_size)
{
    if (!status || !response || response_size < 2)
        return -1;
    char *cursor = response;
    size_t left = response_size;
    char reason[256];
    json_escape(status->reason, reason, sizeof(reason));
    char classic_stage[48], classic_outcome[72];
    json_escape(status->diag.classic_pair_outcome, classic_outcome, sizeof classic_outcome);
    json_escape(status->diag.radio_open ? status->diag.classic_pair_stage : "",
                classic_stage, sizeof classic_stage);

    if (append(&cursor, &left,
               "{\"ok\":true,\"version\":\"%s\",\"bluetooth\":\"%s\","
               "\"reason\":\"%s\",\"pairing\":%d,\"classicPairStage\":\"%s\","
               "\"classicPairOutcome\":\"%s\",\"classicPairHciCode\":\"0x%02x\","
               "\"classicPairAttempts\":%u,\"classicPairSspCode\":\"0x%02x\",\"paired\":[",
               status->version, status->state, reason, status->pairing, classic_stage,
               classic_outcome, status->diag.classic_pair_status, status->diag.classic_pair_attempts,
               status->diag.classic_ssp_error) != 0)
        return -1;

    for (int i = 0; i < status->paired_count; ++i) {
        const GcBtPreference *p = &status->paired[i].preference;
        char nickname[2 * GC_BT_NICKNAME_MAX], profile[2 * GC_BT_SAVED_PROFILE_MAX];
        json_escape(p->nickname, nickname, sizeof nickname);
        json_escape(p->profile_id, profile, sizeof profile);
        if (append(&cursor, &left,
                   "%s{\"device\":\"%s\",\"vid\":\"%04x\",\"pid\":\"%04x\","
                   "\"le\":%s,\"connected\":%s,\"nickname\":\"%s\","
                   "\"preferred_user_id\":%" PRIu32 ",\"preferred_profile_id\":\"%s\"}",
                   i ? "," : "", status->paired[i].device,
                   status->paired[i].vid, status->paired[i].pid,
                   status->paired[i].le ? "true" : "false",
                   status->paired[i].connected ? "true" : "false",
                   nickname, p->user_id, profile) != 0)
            return -1;
    }

    if (append(&cursor, &left, "],\"controllers\":[") != 0)
        return -1;

    for (int i = 0; i < status->controller_count; ++i) {
        char profile[96];
        json_escape(status->controllers[i].profile, profile, sizeof(profile));
        if (append(&cursor, &left,
                   "%s{\"slot\":%d,\"profile\":\"%s\","
                   "\"vid\":\"%04x\",\"pid\":\"%04x\",\"le\":%s,"
                   "\"virtualPad\":%s}",
                   i ? "," : "", status->controllers[i].slot, profile,
                   status->controllers[i].vid, status->controllers[i].pid,
                   status->controllers[i].le ? "true" : "false",
                   status->controllers[i].virtual_pad ? "true" : "false") != 0)
            return -1;
    }

    if (append(&cursor, &left, "],\"diagnostics\":") != 0)
        return -1;
    if (append_diagnostics(&status->diag, &cursor, &left) != 0)
        return -1;
    if (append(&cursor, &left, "}\n") != 0)
        return -1;
    return 0;
}

int gc_bluetooth_canonical_address(const char *argument, char out[18])
{
    if (!argument || strlen(argument) != 17)
        return -1;
    for (size_t index = 0; index < 17; ++index) {
        if (index % 3 == 2) {
            if (argument[index] != ':')
                return -1;
            out[index] = ':';
        } else {
            unsigned char value = (unsigned char)argument[index];
            if (!isxdigit(value))
                return -1;
            out[index] = (char)toupper(value);
        }
    }
    out[17] = '\0';
    return 0;
}

static int hex_value(unsigned char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static int valid_nickname(const unsigned char *text, size_t length)
{
    size_t i = 0;
    while (i < length) {
        const unsigned char first = text[i++];
        if (first >= 0x20 && first < 0x7f) continue;
        if (first < 0xc2 || first > 0xf4) return 0;
        const unsigned extra = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
        if (length - i < extra) return 0;
        if ((first == 0xc2 && text[i] < 0xa0) ||
            (first == 0xe0 && text[i] < 0xa0) || (first == 0xed && text[i] >= 0xa0) ||
            (first == 0xf0 && text[i] < 0x90) || (first == 0xf4 && text[i] >= 0x90))
            return 0;
        for (unsigned j = 0; j < extra; ++j)
            if ((text[i++] & 0xc0) != 0x80) return 0;
    }
    return 1;
}

int gc_bluetooth_parse_preference(const char *argument, unsigned field,
                                  char device[GC_BT_DEVICE_MAX], GcBtPreference *out)
{
    if (!argument || !device || !out) return -1;
    char decoded[GC_BT_DEVICE_MAX + GC_BT_NICKNAME_MAX];
    if (field == GC_BT_PREF_NICKNAME) {
        size_t n = strlen(argument);
        if (n % 2 || n / 2 >= sizeof decoded) return -1;
        for (size_t i = 0; i < n / 2; ++i) {
            const int hi = hex_value((unsigned char)argument[2 * i]);
            const int lo = hex_value((unsigned char)argument[2 * i + 1]);
            if (hi < 0 || lo < 0 || (!hi && !lo)) return -1;
            decoded[i] = (char)(hi * 16 + lo);
        }
        decoded[n / 2] = '\0';
        argument = decoded;
    }
    const char *separator = strchr(argument, '|');
    if (!separator || separator - argument != GC_BT_DEVICE_MAX - 1) return -1;
    for (const char *p = argument; p < separator; ++p)
        if (hex_value((unsigned char)*p) < 0) return -1;

    GcBtPreference parsed = {0};
    const char *value = separator + 1;
    const size_t length = strlen(value);
    if (field == GC_BT_PREF_NICKNAME) {
        if (length >= sizeof parsed.nickname || !valid_nickname((const unsigned char *)value, length))
            return -1;
        memcpy(parsed.nickname, value, length + 1);
    } else if (field == GC_BT_PREF_USER) {
        if (!length || length > 10) return -1;
        uint64_t id = 0;
        for (size_t i = 0; i < length; ++i) {
            if (value[i] < '0' || value[i] > '9') return -1;
            id = 10 * id + (unsigned)(value[i] - '0');
        }
        if (id >= UINT32_MAX) return -1;
        parsed.user_id = (uint32_t)id;
    } else if (field == GC_BT_PREF_PROFILE) {
        if (length >= sizeof parsed.profile_id || !strcmp(value, ".") || !strcmp(value, "..")) return -1;
        for (size_t i = 0; i < length; ++i) {
            const unsigned char c = (unsigned char)value[i];
            if (!isalnum(c) && c != '-' && c != '_' && c != '.') return -1;
        }
        memcpy(parsed.profile_id, value, length + 1);
    } else {
        return -1;
    }
    memcpy(device, argument, GC_BT_DEVICE_MAX - 1);
    device[GC_BT_DEVICE_MAX - 1] = '\0';
    *out = parsed;
    return 0;
}

#ifdef __PROSPERO__
int32_t sceUserServiceGetLoginUserIdList(int32_t list[4]);
#endif

int gc_bluetooth_format_users(char *response, size_t response_size)
{
    if (!response || !response_size) return -1;
    char *cursor = response;
    size_t left = response_size;
    if (append(&cursor, &left, "{\"ok\":true,\"users\":[\"0\"") != 0) return -1;
#ifdef __PROSPERO__
    int32_t users[4] = {-1, -1, -1, -1};
    if (sceUserServiceGetLoginUserIdList(users) == 0)
        for (size_t i = 0; i < sizeof users / sizeof users[0]; ++i)
            if (users[i] != 0 && users[i] != -1 &&
                append(&cursor, &left, ",\"%" PRIu32 "\"", (uint32_t)users[i]) != 0)
                return -1;
#endif
    return append(&cursor, &left, "]}\n");
}
