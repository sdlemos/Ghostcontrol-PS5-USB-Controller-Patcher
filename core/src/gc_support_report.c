/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "gc_support_report.h"
#include "gc_file_safety.h"
#include <stdio.h>
#include <string.h>

static const char *report_token(const char *input)
{
    if (!input || !*input || strnlen(input, 64) == 64) return "none";
    for (const char *c = input; *c; ++c)
        if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
              (*c >= '0' && *c <= '9') || *c == '_' || *c == '-' || *c == '.'))
            return "unknown";
    return input;
}

int gc_support_report_write(const char *root, const GcSupportSlot *slots, size_t count,
                            const GcSupportSystem *system, char *path, size_t capacity)
{
    if (!root || root[0] != '/' || !path || !capacity || !system || count > 4 || (!slots && count))
        return -1;
    char directory[512], text[1536];
    int n = snprintf(directory, sizeof directory, "%s/exports", root);
    if (n < 0 || (size_t)n >= sizeof directory) return -1;
    n = snprintf(path, capacity, "%s/ghostcontrol-diagnostics.txt", directory);
    if (n < 0 || (size_t)n >= capacity || gc_ensure_real_directory_tree(directory, 0700))
        return -1;
    const char *tcp = system->startup_tcp_error < 0 ? "not checked" :
                      system->startup_tcp_error == 0 ? "reachable" : "failed";
    n = snprintf(text, sizeof text,
                 "Ghostcontrol %s (revision %s)\nTCP 3232 at startup: %s (code %d)\n"
                 "Bluetooth radio: %s; open failures=%u; transport losses=%u\n"
                 "Classic pairing: %s; attempts=%u; HCI code=0x%02x; last SSP error=0x%02x\n"
                 "Controller slots: %zu\n",
                 report_token(system->version), report_token(system->revision),
                 tcp, system->startup_tcp_error, system->radio_open ? "open" : "closed",
                 system->radio_open_failures, system->radio_transport_losses,
                 report_token(system->classic_pair_outcome), system->classic_pair_attempts,
                 system->classic_pair_status, system->classic_ssp_error, count);
    if (n < 0 || (size_t)n >= sizeof text) return -1;
    size_t used = (size_t)n;
    for (size_t i = 0; i < count; ++i) {
        const GcSupportSlot *s = &slots[i];
        const char *transport = s->transport == GC_SUPPORT_USB ? "USB" :
                                s->transport == GC_SUPPORT_BT ? "Bluetooth" : "unknown";
        n = snprintf(text + used, sizeof text - used,
                     "Slot %u | %s %04x:%04x | decoded=%s | output=%s | virtual_slot=%u | step=%s | first_failure=%s | code=%#x\n",
                     s->slot, transport, (unsigned)s->vid, (unsigned)s->pid,
                     s->decoded ? "yes" : "no", s->ready ? "ready" : "waiting",
                     s->virtual_slot, report_token(s->stage), report_token(s->first_failure), (unsigned)s->code);
        if (n < 0 || (size_t)n >= sizeof text - used) return -1;
        used += (size_t)n;
    }
    return gc_replace_private_regular(path, text, used);
}
