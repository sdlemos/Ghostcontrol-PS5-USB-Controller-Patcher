#!/usr/bin/env python3
"""Check banner milestones and the ordinary PS5 notification request layout."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
test = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "gc_connection_banner.h"
#include "gc_notify.h"

int sceNotificationSend(int user, int logged, const char *payload) {
    (void)user; (void)logged; (void)payload;
    assert(0 && "native banners use the kernel notification request");
    return -1;
}
int32_t sceKernelSendNotificationRequest(int device, void *request, size_t size, int flags) {
    int32_t target;
    memcpy(&target, (char *)request + 16, sizeof target);
    assert(device == 0 && flags == 0 && size == 0xc30 && target == -1);
    assert(!strcmp((char *)request + 45, "Ghostcontrol\nTCP 3232 conectado"));
    return 0;
}

int main(void) {
    unsigned seen=0;
    VpadConnectionCheck check={.generation=5,.step="physical",.klog="none",.reason=""};
    assert(gc_connection_banner_events(&check,0,0,seen) == GC_BANNER_DETECTED);
    seen |= GC_BANNER_DETECTED;
    assert(gc_connection_banner_events(&check,1,0,seen) == GC_BANNER_DECODED);
    seen |= GC_BANNER_DECODED;
    check.step="preflight"; check.klog="tcp";
    assert(gc_connection_banner_events(&check,1,0,seen) == GC_BANNER_TCP);
    seen |= GC_BANNER_TCP;
    check.step="bound";
    assert(!gc_connection_banner_events(&check,1,1,seen));
    check.step="ready";
    assert(!gc_connection_banner_events(&check,1,0,seen));
    assert(gc_connection_banner_events(&check,1,1,seen) == GC_BANNER_READY);
    seen |= GC_BANNER_READY;
    assert(!gc_connection_banner_events(&check,1,1,seen));
    check.step="klog_open"; check.reason="tcp_refused"; check.klog="none";
    assert(gc_connection_banner_events(&check,1,0,seen) == GC_BANNER_FAILED);
    assert(!gc_connection_banner_events(&check,1,0,seen | GC_BANNER_FAILED));
    check.reason="disabled_or_ignored";
    assert(!gc_connection_banner_events(&check,1,0,seen));
    check.generation=0;
    assert(!gc_connection_banner_events(&check,0,0,0));

    assert(strstr(gc_connection_banner_error("tcp_refused"), "3232"));
    assert(strstr(gc_connection_banner_error("log_reader_busy"), "ocupado"));
    assert(gc_notify_send_native("Ghostcontrol\nTCP 3232 conectado") == 0);
}
"""
with tempfile.TemporaryDirectory() as folder:
    exe = Path(folder) / "banner_test"
    subprocess.run(
        ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(root / "core/src"),
         "-x", "c", "-", str(root / "core/src/gc_notify.c"), "-o", str(exe)],
        input=test, text=True, check=True,
    )
    subprocess.run([str(exe)], check=True)
print("PASS: PS5 native banner layout and connection milestone gating")

worker_test = r"""
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <pthread.h>
#include <stdarg.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include "bt/ps5_vpad.h"
#include "gc_connection_notices.h"
#include "gc_service_inject.h"

static GcServiceSource source = {.slot=0,.connected=1,.transport="usb",
                                 .protocol="ds3",.connection_generation=5};
static VpadConnectionCheck check = {.generation=5,.step="physical",.klog="none",
                                    .reason="",.bound_user=-1};
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static char messages[8][240];
static unsigned count;

size_t gc_service_inject_sources(GcServiceSource *out, size_t capacity) {
    assert(capacity >= 1);
    *out=source;
    return 1;
}
VpadConnectionCheck vpad_connection_check(int slot, uint64_t generation) {
    assert(slot==0 && generation==check.generation);
    return check;
}
void log_line(const char *format, ...) { (void)format; }
int gc_notify_send_native(const char *text) {
    pthread_mutex_lock(&lock);
    assert(count < 8);
    snprintf(messages[count++], sizeof messages[0], "%s", text);
    pthread_mutex_unlock(&lock);
    return 0;
}

int main(void) {
    assert(gc_connection_notices_start(0)==0);
    gc_connection_notices_tick(0);
    source.input_available=1;
    check.step="klog_open";check.reason="tcp_refused";
    gc_connection_notices_tick(100);
    gc_connection_notices_tick(200);
    check.step="ready";check.klog="tcp";check.reason="";
    source.virtual_live=1;
    gc_connection_notices_tick(300);
    gc_connection_notices_tick(400);
    unsigned n=0;
    for (int i=0; i<100 && n<6; ++i) {
        const struct timespec delay={0,10000000};
        nanosleep(&delay,NULL);
        pthread_mutex_lock(&lock);
        n=count;
        pthread_mutex_unlock(&lock);
    }
    assert(gc_connection_notices_stop()==0);
    assert(count==6);
    assert(strstr(messages[0],"Serviço iniciado"));
    assert(strstr(messages[1],"DS3 USB") && strstr(messages[1],"detectado"));
    assert(strstr(messages[2],"decodificado"));
    assert(strstr(messages[3],"3232") && strstr(messages[3],"recusou"));
    assert(strstr(messages[4],"3232") && strstr(messages[4],"conectado"));
    assert(strstr(messages[5],"mapeado") && strstr(messages[5],"aceita"));
}
"""
with tempfile.TemporaryDirectory() as folder:
    exe = Path(folder) / "banner_worker"
    subprocess.run(
        ["cc", "-std=c11", "-D_POSIX_C_SOURCE=200809L", "-DGC_NATIVE_BANNER_GAP_MS=1",
         "-Wall", "-Wextra", "-Werror", "-pthread", "-I", str(root / "core/src"),
         "-x", "c", "-", str(root / "core/src/gc_connection_notices.c"), "-o", str(exe)],
        input=worker_test, text=True, check=True,
    )
    subprocess.run([str(exe)], check=True, timeout=5)
print("PASS: resident worker emits paced startup, DS3 detection, failure and recovery without duplicates")
