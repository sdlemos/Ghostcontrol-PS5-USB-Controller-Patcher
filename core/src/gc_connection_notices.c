/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "gc_connection_notices.h"
#include "gc_connection_banner.h"
#include "gc_notify.h"
#include "gc_service_inject.h"
#include "bt/log.h"
#include "bt/ps5_vpad.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <time.h>

enum { QUEUE_CAPACITY = 24, POLL_MS = 100 };
#ifndef GC_NATIVE_BANNER_GAP_MS
#define GC_NATIVE_BANNER_GAP_MS 2800
#endif

typedef struct {
    uint64_t generation;
    int slot;
    const char *stage;
    char message[240];
} Banner;

static struct {
    Banner queue[QUEUE_CAPACITY];
    uint64_t generations[GC_BT_MAX_PADS];
    unsigned seen[GC_BT_MAX_PADS];
    size_t next, count;
    uint64_t poll_at;
    pthread_t thread;
    int running, joined_needed;
} banners;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;

/* Caller holds lock. The worker copies each request before releasing the queue. */
static int enqueue(int slot, uint64_t generation, const char *stage,
                   const char *title, const char *detail)
{
    if (banners.count == QUEUE_CAPACITY) return 0;
    Banner *item = &banners.queue[(banners.next + banners.count) % QUEUE_CAPACITY];
    item->generation = generation;
    item->slot = slot;
    item->stage = stage;
    snprintf(item->message, sizeof item->message, "%s\n%s", title, detail);
    ++banners.count;
    pthread_cond_signal(&wake);
    return 1;
}

static void display_interval(void)
{
    struct timespec deadline;
    if (clock_gettime(CLOCK_REALTIME, &deadline) != 0) return;
    deadline.tv_sec += GC_NATIVE_BANNER_GAP_MS / 1000;
    deadline.tv_nsec += (GC_NATIVE_BANNER_GAP_MS % 1000) * 1000000L;
    if (deadline.tv_nsec >= 1000000000L) {
        deadline.tv_nsec -= 1000000000L;
        ++deadline.tv_sec;
    }
    while (banners.running && pthread_cond_timedwait(&wake, &lock, &deadline) == 0) {}
}

static void *display_worker(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&lock);
    while (banners.running) {
        if (!banners.count) {
            pthread_cond_wait(&wake, &lock);
            continue;
        }
        const Banner item = banners.queue[banners.next];
        banners.next = (banners.next + 1) % QUEUE_CAPACITY;
        --banners.count;
        if (item.slot >= 0 && banners.generations[item.slot] != item.generation)
            continue;
        pthread_mutex_unlock(&lock);
        const int rc = gc_notify_send_native(item.message);
        log_line("native banner: stage=%s slot=%d rc=%#x", item.stage, item.slot + 1, (unsigned)rc);
        pthread_mutex_lock(&lock);
        if (banners.running) display_interval();
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}

int gc_connection_notices_start(int tcp_error)
{
    pthread_mutex_lock(&lock);
    if (banners.joined_needed) {
        const int rc = banners.running ? 0 : -1;
        pthread_mutex_unlock(&lock);
        return rc;
    }
    memset(&banners, 0, sizeof banners);
    banners.running = 1;
    const int rc = pthread_create(&banners.thread, NULL, display_worker, NULL);
    if (rc) banners.running = 0;
    else {
        banners.joined_needed = 1;
        char detail[128];
        if (tcp_error == ECONNREFUSED || tcp_error == ETIMEDOUT)
            snprintf(detail, sizeof detail, "%s", gc_connection_banner_error(
                tcp_error == ECONNREFUSED ? "tcp_refused" : "tcp_timeout"));
        else if (tcp_error > 0)
            snprintf(detail, sizeof detail, "TCP 3232 indisponível (errno %d). Confira o klogsrv.", tcp_error);
        else
            snprintf(detail, sizeof detail, "%s", tcp_error == 0
                     ? "Serviço iniciado. TCP 3232 conectado."
                     : "Serviço iniciado. TCP 3232 ainda não verificado.");
        (void)enqueue(-1, 0, "startup", "Ghostcontrol", detail);
    }
    pthread_mutex_unlock(&lock);
    return rc;
}

int gc_connection_notices_stop(void)
{
    pthread_mutex_lock(&lock);
    if (!banners.joined_needed) {
        pthread_mutex_unlock(&lock);
        return 0;
    }
    banners.running = 0;
    banners.count = 0;
    pthread_cond_signal(&wake);
    const pthread_t worker = banners.thread;
    pthread_mutex_unlock(&lock);
    if (pthread_join(worker, NULL) != 0) return -1;
    pthread_mutex_lock(&lock);
    banners.joined_needed = 0;
    pthread_mutex_unlock(&lock);
    return 0;
}

static void update_slot(int slot, const GcServiceSource *source)
{
    const uint64_t generation = source ? source->connection_generation : 0;
    if (banners.generations[slot] != generation) {
        banners.generations[slot] = generation;
        banners.seen[slot] = 0;
    }
    if (!source || !generation) return;

    VpadConnectionCheck check = vpad_connection_check(slot, generation);
    const char *blocked = source->output_error;
    if (!*blocked || !strcmp(blocked, "backend_pending")) blocked = NULL;
    vpad_report_current(&check, source->virtual_live, blocked);
    const unsigned pending = gc_connection_banner_events(
        &check, source->input_available, source->virtual_live, banners.seen[slot]);
    if (!pending) return;

    const char *model = !strcmp(source->protocol, "ds3") ? "DS3" :
                        !strcmp(source->protocol, "ds4") ? "DS4" : "Controle";
    char title[96];
    snprintf(title, sizeof title, "Ghostcontrol · %s %s · Slot %d", model,
             !strcmp(source->transport, "usb") ? "USB" : "Bluetooth", slot + 1);
    const struct { unsigned event; const char *stage, *text; } notices[] = {
        {GC_BANNER_DETECTED, "detected", "Controle detectado."},
        {GC_BANNER_DECODED, "decoded", "Primeiro relatório decodificado."},
        {GC_BANNER_TCP, "tcp", "TCP 3232 conectado para a validação."},
        {GC_BANNER_FAILED, "failed", gc_connection_banner_error(check.reason)},
        {GC_BANNER_READY, "ready", "Controle mapeado. Usuário atribuído e entrada aceita pelo PS5."},
    };
    for (size_t i = 0; i < sizeof notices / sizeof notices[0]; ++i) {
        if ((pending & notices[i].event) &&
            enqueue(slot, generation, notices[i].stage, title, notices[i].text))
            banners.seen[slot] |= notices[i].event;
    }
}

void gc_connection_notices_tick(uint64_t now_ms)
{
    /* Only the service owner calls tick/start/stop. No IPC on the input loop. */
    if (now_ms < banners.poll_at) return;
    banners.poll_at = now_ms + POLL_MS;
    GcServiceSource sources[GC_BT_MAX_PADS];
    const size_t count = gc_service_inject_sources(sources, GC_BT_MAX_PADS);
    const GcServiceSource *by_slot[GC_BT_MAX_PADS] = {0};
    for (size_t i = 0; i < count; ++i)
        if (sources[i].slot >= 0 && sources[i].slot < GC_BT_MAX_PADS)
            by_slot[sources[i].slot] = &sources[i];

    pthread_mutex_lock(&lock);
    if (banners.running)
        for (int slot = 0; slot < GC_BT_MAX_PADS; ++slot) update_slot(slot, by_slot[slot]);
    pthread_mutex_unlock(&lock);
}
