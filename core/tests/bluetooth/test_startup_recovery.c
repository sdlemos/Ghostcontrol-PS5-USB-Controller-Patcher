#include "gc_bt.c"
#include <assert.h>

struct host { int initialized; };
static host_t failed_host, ready_host = {1};
static int host_setup_ok, cleanup_ok, usb_open;
static int closes, pairs, writes, abandons;
static const hci_ops fake_hci = {0};

int gc_bt_open_hci(void *out)
{
    if (usb_open) ((hci_t *)out)->ops = &fake_hci;
    return usb_open;
}

int host_open_checked(hci_t hci, const char *db, const host_events *events, host_t **out)
{
    (void)hci; (void)db; (void)events;
    *out = host_setup_ok ? &ready_host : &failed_host;
    return host_setup_ok ? 0 : -1;
}

int host_close_checked(host_t *host)
{
    assert(host);
    ++closes;
    return cleanup_ok ? 0 : -1;
}

void host_abandon(host_t *host) { (void)host; ++abandons; }
int host_pair(host_t *host, int seconds)
{
    assert(host->initialized && seconds == 60);
    ++pairs;
    return 1;
}

void log_line(const char *format, ...) { (void)format; ++writes; }
void host_diag_get(const host_t *host, host_diag *diag)
{
    (void)host; memset(diag, 0, sizeof *diag);
}
int host_forget(host_t *host, const unsigned char addr[6])
{
    (void)host; (void)addr; return 1;
}
int host_set_output(host_t *host, int slot, const pad_output *out)
{
    (void)host; (void)slot; (void)out; return 1;
}
int host_pad_get_qualified(host_t *h, int slot, host_origin *origin, pad_info *info, pad_state *state)
{
    (void)h; (void)slot; (void)origin; (void)info; (void)state; return 0;
}
int host_pairing_left(const host_t *host) { (void)host; return 0; }
int host_paired_count(const host_t *host) { (void)host; return 0; }
int host_saved_list(const char *path, host_paired_info *out, int capacity)
{
    (void)path; (void)out; (void)capacity; return 0;
}

static int saved_bonds;
int host_has_saved_bonds(const char *path)
{
    assert(!strcmp(path, "saved-test.db"));
    return saved_bonds;
}
int host_paired_get(const host_t *host, int i, host_paired_info *out)
{
    (void)host; (void)i; (void)out; return 0;
}
const char *host_release_blocker(host_t *host) { (void)host; return NULL; }

int main(void)
{
    GcBt saved = {.lock = PTHREAD_MUTEX_INITIALIZER, .state = BT_STOPPED,
                  .db_path = "saved-test.db"};
    assert(!gc_bt_resume_saved(&saved) && !saved.enabled);
    saved_bonds = 1;
    assert(gc_bt_resume_saved(&saved) && saved.enabled && saved.state == BT_TRYING);
    assert(!saved.req_pair_seconds && pairs == 0);
    assert(pthread_mutex_destroy(&saved.lock) == 0);

    GcBt bt = {.lock = PTHREAD_MUTEX_INITIALIZER, .enabled = 1, .state = BT_TRYING};
    usb_open = 1;
    engine_try_open(&bt);
    assert(bt.host == &failed_host && bt.state == BT_FAILED);
    assert(bt.open_attempts == 1 && bt.open_failures == 1);
    int initial_closes = closes;
    assert(gc_bt_retry(&bt) == 0);
    engine_service_requests(&bt);
    assert(bt.state == BT_FAILED && bt.host == &failed_host && closes == initial_closes + 1);
    engine_service_requests(&bt);
    assert(closes == initial_closes + 1 && pairs == 0);
    engine_refresh_snapshot(&bt);
    assert(!bt.snap.diag.radio_open && bt.snap.controller_count == 0);
    assert(gc_bt_pair(&bt, 60) == 0);
    cleanup_ok = 1;
    engine_service_requests(&bt);
    assert(!bt.host && bt.state == BT_TRYING && pairs == 0);
    host_setup_ok = 1;
    engine_try_open(&bt);
    engine_service_requests(&bt);
    assert(bt.state == BT_READY && bt.host == &ready_host && pairs == 1);
    assert(bt.open_attempts == 2 && bt.open_failures == 1);

    cleanup_ok = 0;
    engine_lost(&bt);
    assert(bt.state == BT_FAILED && bt.host == &ready_host && abandons == 0);
    assert(gc_bt_retry(&bt) == 0);
    engine_service_requests(&bt);
    assert(bt.state == BT_FAILED && bt.host == &ready_host);
    cleanup_ok = 1;
    assert(gc_bt_retry(&bt) == 0);
    engine_service_requests(&bt);
    assert(!bt.host && bt.state == BT_TRYING);

    host_setup_ok = 0;
    bt.attempt = BT_OPEN_TRIES - 1;
    engine_try_open(&bt);
    assert(!bt.host && bt.state == BT_FAILED);
    assert(strstr(bt.reason, "host setup") && writes > 0);

    usb_open = 0;
    engine_try_open(&bt);
    assert(bt.open_attempts == 4 && bt.open_failures == 3);
    assert(strstr(bt.reason, "USB transport"));
    assert(pthread_mutex_destroy(&bt.lock) == 0);
    return 0;
}
