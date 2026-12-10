#!/usr/bin/env python3
"""Exercise the resident handoff state machine with decoded input generations."""
from pathlib import Path
import subprocess
import tempfile


root = Path(__file__).resolve().parents[2]
injector = (root / "core/src/gc_service_inject.c").read_text()


def production_function(name):
    start = injector.index(name)
    return injector[start:injector.index("\n}", start) + 2]


source = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "bt/pad.h"
#include "gc_service_handoff.h"
#include "gc_service_inject.h"

enum { HOST_MAX_PADS = 4 };
enum { VP_FREE, VP_READY, VP_UNCERTAIN, VP_DELETE_FAILED, VP_FAILED, VP_PENDING };
enum { DISPATCH_INPUT, DISPATCH_NEUTRAL };
static struct { int st, add_attempted; } g_slot[HOST_MAX_PADS];
static int backend_added[HOST_MAX_PADS], slot_live[HOST_MAX_PADS];
static int output_allowed[HOST_MAX_PADS], last_valid[HOST_MAX_PADS];
static int bt_owned[HOST_MAX_PADS], usb_owned[HOST_MAX_PADS];
static int want_remove[HOST_MAX_PADS], want_add[HOST_MAX_PADS];
static int retirement_pending[HOST_MAX_PADS];
static uint64_t sample_sequence[HOST_MAX_PADS];
static GcHidLayout source_hid_layout[HOST_MAX_PADS];
PRODUCTION_AUTOCOMPAT_STORAGE
static uint64_t slot_epoch[HOST_MAX_PADS], policy_generation[HOST_MAX_PADS];
static pad_state last_state[HOST_MAX_PADS];
static long add_retry_at[HOST_MAX_PADS];
static GcHandoffRoute handoff_routes[HOST_MAX_PADS];
static struct { GcHandoffEndpoint from, to; int standby_only; } handoff_request;
static GcServiceSource source_info[HOST_MAX_PADS];
static int neutralized_slot, removed_slot, delete_fails, replace_on_delete;
static int inject_ready = 1, output_paused, reject_neutral, resume_on_dispatch;
static GcConfigStore *inject_config;
static GcBt *inject_bt;
static int bt_map[GC_BT_MAX_PADS] = {-1, -1, -1, -1};
static GcBtOrigin bt_active[GC_BT_MAX_PADS];
static uint32_t sent_buttons[HOST_MAX_PADS];
static int sent_reports[HOST_MAX_PADS];

static int source_dispatch_lock(void) { return 1; }
static void source_dispatch_unlock(void) {}
static void source_snapshot_lock(void) {}
static void source_snapshot_unlock(void) {}
static int source_output_admitted(int slot, GcConfigStore *config, uint64_t generation)
{
    (void)config; (void)generation;
    return output_allowed[slot];
}
static int begin_dispatch(int slot, GcConfigStore *config, uint64_t generation,
                          uint64_t epoch, int operation)
{
    assert(epoch == slot_epoch[slot]);
    assert(operation == DISPATCH_NEUTRAL || last_valid[slot]);
    if (resume_on_dispatch) output_paused = 0;
    return source_output_admitted(slot, config, generation);
}
static void end_dispatch(GcConfigStore *config) { (void)config; }
uint64_t gc_config_generation(const GcConfigStore *config) { (void)config; return 0; }
int gc_config_resolve_controller_preferred(GcConfigStore *config, const GcControllerMatch *match,
    const char *preferred, GcControllerResolution *out)
{
    (void)config; (void)match; (void)preferred; (void)out;
    assert(!"no config in test");
    return -1;
}
static void remap_state(int slot, const GcProfile *profile, pad_state *state)
{
    (void)slot; (void)profile; (void)state;
    assert(!"no remap in test");
}
static void gc_stick_calibration_apply_saved(const GcControllerMatch *binding, uint8_t sticks[4])
{
    (void)binding; (void)sticks;
}
void gc_bt_set_virtual(GcBt *bt, int slot, const GcBtOrigin *origin, int live)
{
    (void)bt; (void)slot; (void)origin; (void)live;
    assert(!"no BT host in test");
}
static int vpad_live(int slot) { return g_slot[slot].st == VP_READY; }
static int vpad_update(int slot, const pad_state *state)
{
    assert(vpad_live(slot));
    if (state->buttons == 0) {
        assert(state->lx == 128 && state->ry == 128);
        neutralized_slot = slot;
        if (reject_neutral) return 0;
    }
    sent_buttons[slot] = state->buttons;
    ++sent_reports[slot];
    return 1;
}
static void vpad_remove(int slot)
{
    assert(neutralized_slot == slot && vpad_live(slot));
    removed_slot = slot;
    g_slot[slot].st = delete_fails ? VP_DELETE_FAILED : VP_FREE;
    if (replace_on_delete) ++source_info[slot].connection_generation;
}

PRODUCTION_FUNCTIONS

static void set_up_three_running_controllers(void)
{
    for (int i = 0; i < 3; ++i) {
        source_info[i].connected = bt_owned[i] = output_allowed[i] = last_valid[i] = 1;
        usb_owned[i] = 0;
        backend_added[i] = slot_live[i] = 1;
        source_info[i].slot = i;
        source_info[i].connection_generation = 41 + (uint64_t)i;
        g_slot[i].st = VP_READY;
        g_slot[i].add_attempted = 0;
        retirement_pending[i] = want_add[i] = want_remove[i] = 0;
        pad_state_reset(&last_state[i]);
        last_state[i].buttons = 1u << i;
        sent_buttons[i] = sent_reports[i] = 0;
    }
    memset(handoff_routes, 0, sizeof handoff_routes);
    memset(auto_source, 0, sizeof auto_source);
    handoff_request.from = (GcHandoffEndpoint){0, 41};
    handoff_request.to = (GcHandoffEndpoint){2, 43};
    handoff_request.standby_only = 0;
    neutralized_slot = removed_slot = -1;
    delete_fails = replace_on_delete = reject_neutral = output_paused = resume_on_dispatch = 0;
}

static void only_the_confirmed_duplicate_is_removed(void)
{
    set_up_three_running_controllers();
    assert(apply_handoff(NULL, 0) == NULL);
    assert(removed_slot == 2 && g_slot[2].st == VP_FREE && !backend_added[2]);
    assert(g_slot[0].st == VP_READY && g_slot[1].st == VP_READY);
    assert(virtual_slot_for_source(0) == -1 && virtual_slot_for_source(2) == 0);
    assert(virtual_slot_for_source(1) == 1);
}

static void unresolved_duplicate_keeps_the_active_route(void)
{
    set_up_three_running_controllers();
    g_slot[2].st = VP_UNCERTAIN;
    assert(apply_handoff(NULL, 0) != NULL && removed_slot == -1);
    assert(virtual_slot_for_source(0) == 0);

    g_slot[2].st = VP_READY;
    delete_fails = 1;
    assert(apply_handoff(NULL, 0) != NULL && removed_slot == 2);
    assert(virtual_slot_for_source(0) == 0);
    assert(!slot_live[2]);
}

static void pre_add_failure_leaves_no_device_to_retire(void)
{
    set_up_three_running_controllers();
    g_slot[2].st = VP_FAILED;
    g_slot[2].add_attempted = 1;
    assert(apply_handoff(NULL, 0) != NULL && removed_slot == -1);
    g_slot[2].add_attempted = 0;
    assert(apply_handoff(NULL, 0) == NULL && removed_slot == -1);
    assert(!backend_added[2] && virtual_slot_for_source(2) == 0);
}

static void changed_connection_or_policy_cannot_be_routed(void)
{
    set_up_three_running_controllers();
    replace_on_delete = 1;
    assert(apply_handoff(NULL, 0) != NULL && virtual_slot_for_source(0) == 0);

    set_up_three_running_controllers();
    output_allowed[2] = 0;
    assert(apply_handoff(NULL, 0) != NULL && removed_slot == -1);
    assert(virtual_slot_for_source(0) == 0);
}

static void manual_switch_waits_for_neutral_and_fresh_input(void)
{
    GcHandoffRoute route = {0};
    GcHandoffSample samples[] = {{41, 8, 1}, {42, 16, 1}};
    gc_handoff_start(&route, (GcHandoffEndpoint){0, 41},
                     (GcHandoffEndpoint){2, 42}, samples[1].sequence, 0);
    assert(route.source[route.active].slot == 2);
    samples[1].sequence = 17;
    assert(gc_handoff_step(&route, samples) == GC_HANDOFF_NEUTRAL);
    assert(gc_handoff_step(&route, samples) == GC_HANDOFF_NEUTRAL);
    gc_handoff_neutral_sent(&route);
    assert(gc_handoff_step(&route, samples) == GC_HANDOFF_INPUT);
}

static void manual_switch_does_not_arm_the_old_controller(void)
{
    GcHandoffRoute route = {0};
    GcHandoffSample samples[] = {{41, 8, 1}, {0, 16, 0}};
    gc_handoff_start(&route, (GcHandoffEndpoint){0, 41},
                     (GcHandoffEndpoint){2, 42}, samples[1].sequence, 0);
    assert(gc_handoff_step(&route, samples) == GC_HANDOFF_REMOVE);
}

static void dispatch_uses_one_fresh_source_on_the_original_virtual_slot(void)
{
    set_up_three_running_controllers();
    assert(apply_handoff(NULL, 0) == NULL);
    reject_neutral = 1;
    ++sample_sequence[2];
    sent_reports[2] = 0;
    push_sources();
    assert(!sent_reports[0] && !sent_reports[2]);
    assert(sent_buttons[1] == 2 && sent_reports[1] == 1);

    reject_neutral = 0;
    push_sources();
    assert(sent_buttons[0] == 0 && sent_reports[0] == 1 && !sent_reports[2]);
    push_sources();
    assert(sent_buttons[0] == 4 && sent_reports[0] == 2 && !sent_reports[2]);
    assert(sent_buttons[1] == 2 && sent_reports[1] == 3);
}

static void pause_sends_neutral_without_a_valid_sample(void)
{
    set_up_three_running_controllers();
    last_valid[0] = 0;
    output_paused = 1;
    push_sources();
    assert(sent_reports[0] == 1 && sent_buttons[0] == 0 && slot_live[0]);

    resume_on_dispatch = 1;
    push_sources();
    assert(sent_reports[0] == 1 && slot_live[0]);
}

static void inventory_keeps_the_original_virtual_slot_and_report_generation(void)
{
    set_up_three_running_controllers();
    assert(apply_handoff(NULL, 0) == NULL);
    GcServiceSource snapshot[HOST_MAX_PADS];
    assert(gc_service_inject_sources(snapshot, HOST_MAX_PADS) == 3);
    assert(snapshot[0].virtual_slot < 0 && !snapshot[0].virtual_connection_generation);
    assert(snapshot[1].virtual_slot == 1 && snapshot[1].virtual_connection_generation == 42);
    assert(snapshot[2].virtual_slot == 0 && snapshot[2].connection_generation == 43);
    assert(snapshot[2].virtual_connection_generation == 41);
    snprintf(snapshot[2].name, sizeof snapshot[2].name, "Controller B");
    snprintf(snapshot[2].transport, sizeof snapshot[2].transport, "bluetooth");
    const GcServiceSource *source = &snapshot[2];
    for (int second = 0; second <= 1; ++second) {
        char label[144];
        PRODUCTION_PICKER_LABEL
        assert(!strcmp(label, second ? "Controller B (bluetooth, input 3)" :
            "Controller B (bluetooth, virtual output 1)"));
    }

    handoff_request.from = (GcHandoffEndpoint){2, 43};
    handoff_request.to = (GcHandoffEndpoint){1, 42};
    assert(apply_handoff(NULL, 0) == NULL);
    assert(gc_service_inject_sources(snapshot, HOST_MAX_PADS) == 3);
    assert(snapshot[1].virtual_slot == 0 && snapshot[1].virtual_connection_generation == 41);
    assert(snapshot[2].virtual_slot < 0 && !snapshot[2].virtual_connection_generation);
}

static void explicitly_selected_cross_transport_backup_keeps_the_virtual_slot(void)
{
    for (int usb_active = 0; usb_active <= 1; ++usb_active) {
        set_up_three_running_controllers();
        usb_owned[0] = bt_owned[2] = usb_active;
        bt_owned[0] = usb_owned[2] = !usb_active;
        handoff_request.standby_only = 1;
        assert(apply_handoff(NULL, 0) == NULL);
        assert(virtual_slot_for_source(0) == 0 && virtual_slot_for_source(2) < 0);
        sent_reports[2] = 0;
        push_sources();
        assert(sent_buttons[0] == 1 && sent_reports[0] == 1 && !sent_reports[2]);

        last_valid[0] = 0;
        push_sources();
        assert(sent_buttons[0] == 0 && virtual_slot_for_source(0) == 0);
        source_info[0].connected = bt_owned[0] = usb_owned[0] = 0;
        push_sources();
        assert(virtual_slot_for_source(2) == 0 && sent_buttons[0] == 0 && !sent_reports[2]);
        push_sources();
        assert(sent_buttons[0] == 0);
        ++sample_sequence[2];
        push_sources();
        assert(sent_buttons[0] == 4 && sent_buttons[1] == 2 && !sent_reports[2]);
    }
}

static void route_retirement_clears_live_flags_before_releasing_sources(void)
{
    set_up_three_running_controllers();
    assert(apply_handoff(NULL, 0) == NULL);
    assert(slot_live[2]);
    retire_handoff(0);
    assert(!slot_live[0] && !slot_live[2] && slot_live[1]);
    assert(retirement_pending[0] && want_add[0] && want_add[2]);
}

static void standby_takes_over_only_when_the_active_connection_is_lost(void)
{
    GcHandoffRoute route = {0};
    GcHandoffSample samples[] = {{41, 8, 1}, {42, 16, 1}};
    gc_handoff_start(&route, (GcHandoffEndpoint){0, 41},
                     (GcHandoffEndpoint){2, 42}, samples[1].sequence, 1);
    assert(gc_handoff_step(&route, samples) == GC_HANDOFF_INPUT);
    assert(route.source[route.active].slot == 0);
    samples[0].ready = 0;
    assert(gc_handoff_step(&route, samples) == GC_HANDOFF_NEUTRAL);
    assert(route.source[route.active].slot == 0);
    samples[0].generation = 0;
    assert(gc_handoff_step(&route, samples) == GC_HANDOFF_NEUTRAL);
    assert(route.source[route.active].slot == 2);
    gc_handoff_neutral_sent(&route);
    assert(gc_handoff_step(&route, samples) == GC_HANDOFF_NEUTRAL);
    samples[1].sequence = 17;
    assert(gc_handoff_step(&route, samples) == GC_HANDOFF_INPUT);
    samples[0].generation = 100;
    samples[0].ready = 1;
    samples[1].generation = 0;
    assert(gc_handoff_step(&route, samples) == GC_HANDOFF_REMOVE);
}

static void unavailable_standby_cannot_claim_the_virtual_device(void)
{
    GcHandoffRoute route = {0};
    GcHandoffSample samples[] = {{0, 8, 0}, {42, 16, 0}};
    gc_handoff_start(&route, (GcHandoffEndpoint){0, 41},
                     (GcHandoffEndpoint){2, 42}, samples[1].sequence, 1);
    assert(gc_handoff_step(&route, samples) == GC_HANDOFF_REMOVE);
}

static void trial_waits_for_accepted_neutral_and_new_input(void)
{
    set_up_three_running_controllers();
    GcAutoSource *trial = &auto_source[0];
    trial->neutral_pending = 1;
    sample_sequence[0] = 8;
    reject_neutral = 1;
    push_sources();
    assert(trial->neutral_pending);
    reject_neutral = 0;
    push_sources();
    assert(!trial->neutral_pending && trial->neutral_sequence == 8 && sent_buttons[0] == 0);
    push_sources();
    assert(sent_buttons[0] == 0);
    ++sample_sequence[0];
    push_sources();
    assert(sent_buttons[0] == last_state[0].buttons);
}

int main(void)
{
    only_the_confirmed_duplicate_is_removed();
    unresolved_duplicate_keeps_the_active_route();
    pre_add_failure_leaves_no_device_to_retire();
    changed_connection_or_policy_cannot_be_routed();
    manual_switch_waits_for_neutral_and_fresh_input();
    manual_switch_does_not_arm_the_old_controller();
    dispatch_uses_one_fresh_source_on_the_original_virtual_slot();
    pause_sends_neutral_without_a_valid_sample();
    inventory_keeps_the_original_virtual_slot_and_report_generation();
    explicitly_selected_cross_transport_backup_keeps_the_virtual_slot();
    route_retirement_clears_live_flags_before_releasing_sources();
    standby_takes_over_only_when_the_active_connection_is_lost();
    unavailable_standby_cannot_claim_the_virtual_device();
    trial_waits_for_accepted_neutral_and_new_input();
    return 0;
}
'''
vpad = (root / "core/src/bt/ps5_vpad.c").read_text()
start = vpad.index("int vpad_slot_unused(")
slot_unused = vpad[start:vpad.index("\n}", start) + 2]
features = (root / "core/src/gc_service_features.c").read_text()
start = features.index("const int display_slot =", features.index("static int handoff_options("))
picker_label = features[start:features.index("\n        struct json_object *item", start)]
source = source.replace("PRODUCTION_PICKER_LABEL", picker_label)
auto_start = injector.index("typedef struct {\n    GcAutoKey key;")
auto_end = injector.index(";", injector.index("static GcAutoSource auto_source", auto_start)) + 1
source = source.replace("PRODUCTION_AUTOCOMPAT_STORAGE", injector[auto_start:auto_end])
source = source.replace("PRODUCTION_FUNCTIONS", slot_unused + "\n\n" + "\n\n".join(map(production_function, (
    "static int handoff_for_source(", "static void restore_independent_source(",
    "static void retire_handoff(", "static int handoff_owns_anchor(",
    "static int virtual_slot_for_source(", "static GcHandoffSample handoff_sample(",
    "static const char *handoff_pair_error(", "static const char *apply_handoff(",
    "static void push_sources(", "size_t gc_service_inject_sources(",
))))

with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    (work / "test.c").write_text(source)
    src = root / "core/src"
    subprocess.run(["cc", "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror", "-I",
                    str(src), "test.c", *(str(src / name) for name in
                        ("gc_autocompat.c", "gc_hid.c", "gc_profile.c", "gc_ini.c", "gc_rawmap.c")),
                    "-lm", "-o", "test"], cwd=work, check=True)
    subprocess.run([str(work / "test")], cwd=work, check=True)

print("PASS: controller handoff requires neutral and fresh input from the exact selected connection")
