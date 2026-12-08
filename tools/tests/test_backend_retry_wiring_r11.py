#!/usr/bin/env python3
"""Exercise the post-poll retry fence and Bluetooth's normal add dispatch."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
inject = (root / 'core/src/gc_service_inject.c').read_text()
vpad = (root / 'core/src/bt/ps5_vpad.c').read_text()
start = inject.index('    if (inject_ready) vpad_poll(now);')
retry = inject[start:inject.index('    refresh_policy();', start)]
start = inject.index('static void apply_bt(long now)')
apply_bt = inject[start:inject.index('\n}', start) + 2]
start = vpad.index('int vpad_retryable(int slot)')
retryable = vpad[start:vpad.index('\n}', start) + 2]

c = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#define HOST_MAX_PADS 2
enum { VP_FREE, VP_QUEUED, VP_PREFLIGHT, VP_PENDING, VP_READY, VP_FAILED,
       VP_UNCERTAIN, VP_DELETE_FAILED };
typedef int GcConfigStore;
typedef struct {
    int st;
    int add_attempted;
} vslot;
static vslot g_slot[HOST_MAX_PADS];
static struct {
    int connected;
    uint64_t connection_generation;
    struct { uint32_t user_id; } preference;
} source_info[HOST_MAX_PADS];

static int g_log_fd, g_log_close_uncertain;
static int inject_ready, policy_valid;
static GcConfigStore *inject_config;
static int bt_owned[HOST_MAX_PADS], usb_owned[HOST_MAX_PADS], output_allowed[HOST_MAX_PADS];
static int want_add[HOST_MAX_PADS], want_remove[HOST_MAX_PADS], backend_added[HOST_MAX_PADS];
static int retirement_pending[HOST_MAX_PADS], policy_revoked[HOST_MAX_PADS], bt_source[HOST_MAX_PADS];
static int queued_valid[HOST_MAX_PADS], queued[HOST_MAX_PADS], last_state[HOST_MAX_PADS];
static int last_valid[HOST_MAX_PADS], binding_observed[HOST_MAX_PADS];
static uint64_t slot_epoch[HOST_MAX_PADS], policy_generation[HOST_MAX_PADS];
static long add_retry_at[HOST_MAX_PADS];
static int polls, lock_count, log_count, dispatches, queued_adds;
static uint64_t tracked_connection;
static uint32_t requested_user;

static void vpad_poll(long now)
{
    (void)now;
    polls++;
}

static int source_dispatch_lock(void)
{
    lock_count++;
    return 1;
}

static void source_dispatch_unlock(void)
{
    assert(lock_count > 0);
    lock_count--;
}

static void source_snapshot_lock(void) { source_dispatch_lock(); }
static void source_snapshot_unlock(void) { source_dispatch_unlock(); }
void log_line(const char *fmt, ...) { (void)fmt; log_count++; }

static int begin_dispatch(int slot, GcConfigStore *config, uint64_t generation,
                          uint64_t epoch, int needs_input)
{
    dispatches++;
    assert(config == inject_config && generation == policy_generation[slot]);
    assert(epoch == slot_epoch[slot] && !needs_input);
    return policy_valid && source_info[slot].connected && output_allowed[slot] &&
           !policy_revoked[slot] && !retirement_pending[slot] && source_dispatch_lock();
}

static void end_dispatch(GcConfigStore *config)
{
    assert(config == inject_config);
    source_dispatch_unlock();
}

static void vpad_remove(int slot)
{
    assert(lock_count > 0);
    g_slot[slot].st = VP_FREE;
}

static int vpad_add_is_quarantined(int slot)
{
    return g_slot[slot].st == VP_UNCERTAIN || g_slot[slot].st == VP_DELETE_FAILED;
}

static int vpad_add_preferred(int slot, uint32_t user_id)
{
    assert(lock_count > 0 && !vpad_add_is_quarantined(slot));
    queued_adds++;
    requested_user = user_id;
    g_slot[slot].st = VP_QUEUED;
    return 1;
}

static int __attribute__((unused)) vpad_add(int slot) { return vpad_add_preferred(slot, 0); }

static void vpad_connection_track(int slot, uint64_t generation)
{
    assert(lock_count > 0 && generation == source_info[slot].connection_generation);
    tracked_connection = generation;
}

RETRYABLE

APPLY_BT

static void poll_dispatch(long now)
{
RETRY
}

static void reset(void)
{
    for (int i = 0; i < HOST_MAX_PADS; i++) {
        g_slot[i].st = VP_FREE;
        g_slot[i].add_attempted = 0;
        bt_owned[i] = usb_owned[i] = output_allowed[i] = 0;
        retirement_pending[i] = policy_revoked[i] = 0;
        want_add[i] = want_remove[i] = backend_added[i] = 0;
        add_retry_at[i] = 0;
        slot_epoch[i] = 19;
        policy_generation[i] = 23;
        source_info[i].connected = 0;
        source_info[i].connection_generation = 0;
        source_info[i].preference.user_id = 0;
    }
    inject_ready = policy_valid = 1;
    polls = lock_count = log_count = dispatches = queued_adds = 0;
    tracked_connection = 0;
    requested_user = 0;
    g_log_fd = -1;
    g_log_close_uncertain = 0;
}

static void setup_bt(void)
{
    reset();
    bt_owned[0] = output_allowed[0] = source_info[0].connected = want_add[0] = 1;
    source_info[0].connection_generation = 37;
    source_info[0].preference.user_id = 42;
    apply_bt(11000);
    assert(!want_add[0] && backend_added[0] && queued_adds == 1);
    assert(tracked_connection == 37 && dispatches == 1 && lock_count == 0);
    assert(requested_user == 42);
    /* vpad_poll failed before AddDevice. The physical source remains admitted. */
    g_slot[0].st = VP_FAILED;
}

static void test_bt_recovery(void)
{
    setup_bt();
    poll_dispatch(12000);
    assert(want_add[0] && !backend_added[0] && add_retry_at[0] == 13000);
    assert(bt_owned[0] && slot_epoch[0] == 19 && source_info[0].connection_generation == 37);
    assert(polls == 1 && log_count == 1 && queued_adds == 1 && lock_count == 0);
    poll_dispatch(12500);
    apply_bt(12999);
    assert(dispatches == 1 && log_count == 1 && add_retry_at[0] == 13000);
    policy_valid = 0;
    apply_bt(13000);
    assert(dispatches == 2 && queued_adds == 1 && want_add[0]);
    policy_valid = 1;
    apply_bt(13001);
    assert(dispatches == 3 && queued_adds == 2 && !want_add[0] && backend_added[0]);
    assert(tracked_connection == 37 && lock_count == 0);
}

static void assert_no_retry(void)
{
    poll_dispatch(12000);
    assert(backend_added[0] && !want_add[0] && add_retry_at[0] == 0);
    assert(log_count == 0 && lock_count == 0);
}

static void test_bt_fences(void)
{
    setup_bt();
    g_slot[0].add_attempted = 1;
    assert_no_retry();
    setup_bt();
    g_slot[0].st = VP_PENDING;
    assert_no_retry();
    setup_bt();
    g_slot[0].st = VP_READY;
    assert_no_retry();
    setup_bt();
    g_slot[0].st = VP_UNCERTAIN;
    assert_no_retry();
    setup_bt();
    g_slot[0].st = VP_DELETE_FAILED;
    assert_no_retry();
    setup_bt();
    g_log_close_uncertain = 1;
    assert_no_retry();
    setup_bt();
    g_log_fd = 7;
    assert_no_retry();
    setup_bt();
    want_remove[0] = 1;
    assert_no_retry();
    setup_bt();
    retirement_pending[0] = 1;
    assert_no_retry();
    setup_bt();
    policy_revoked[0] = 1;
    assert_no_retry();
    setup_bt();
    output_allowed[0] = 0;
    assert_no_retry();
    setup_bt();
    source_info[0].connected = 0;
    assert_no_retry();
    setup_bt();
    bt_owned[0] = 0;
    assert_no_retry();
    setup_bt();
    inject_ready = 0;
    assert_no_retry();
    assert(polls == 0);
}

static void test_bt_loss_during_backoff(void)
{
    setup_bt();
    poll_dispatch(12000);
    assert(want_add[0]);
    /* retire_bt() invalidates the slot epoch and cancels all add intent. */
    ++slot_epoch[0];
    source_info[0].connected = want_add[0] = 0;
    want_remove[0] = 1;
    apply_bt(13000);
    assert(!bt_owned[0] && !backend_added[0] && !want_add[0]);
    assert(queued_adds == 1 && dispatches == 1 && lock_count == 0);
}

static void test_usb_variants(void)
{
    reset();
    usb_owned[0] = backend_added[0] = 1;
    g_slot[0].st = VP_FAILED;
#if GC_GH5_USB_DIAGNOSTIC || GC_GH5_TCP_PREFLIGHT_MS > 0
    poll_dispatch(12000);
    assert(!backend_added[0] && !want_add[0] && add_retry_at[0] == 13000);
    assert(lock_count == 0 && log_count == 1);
#else
    assert_no_retry();
#endif
    reset();
    usb_owned[0] = backend_added[0] = g_slot[0].add_attempted = 1;
    g_slot[0].st = VP_FAILED;
    assert_no_retry();
    reset();
    usb_owned[0] = backend_added[0] = want_remove[0] = 1;
    g_slot[0].st = VP_FAILED;
    assert_no_retry();
}

int main(void)
{
    test_bt_recovery();
    test_bt_fences();
    test_bt_loss_during_backoff();
    test_usb_variants();
    puts("Bluetooth and USB backend retry fencing PASS");
    return 0;
}
""".replace('RETRYABLE', retryable).replace('APPLY_BT', apply_bt).replace('RETRY', retry)

with tempfile.TemporaryDirectory() as d:
    f = Path(d) / 'test.c'
    f.write_text(c)
    exe = Path(d) / 'test'
    for flags in ([], ['-DGC_GH5_USB_DIAGNOSTIC=1'], ['-DGC_GH5_TCP_PREFLIGHT_MS=750']):
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', *flags,
                        str(f), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
