/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "gc_stick_calibration.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static GcControllerMatch source(void)
{
    return (GcControllerMatch){
        .transport = GC_INSTANCE_TRANSPORT_CLASSIC,
        .session_id = "session",
        .path = "bt-controller",
        .connection_generation = 1,
        .occurrence_generation = 2,
        .vid = 0x054c,
        .pid = 0x09cc,
        .protocol = "ds4",
        .identity = {GC_INSTANCE_STABLE, GC_INSTANCE_PROOF_CLASSIC_PEER,
                     "bt-classic:010203040506"},
    };
}

static void feed(GcStickCalibrationDraft *draft, uint8_t x, uint8_t y,
                 uint8_t rx, uint8_t ry, uint64_t at)
{
    const ScePadData sample = {.leftStick = {x, y}, .rightStick = {rx, ry}, .connected = 1};
    gc_stick_calibration_feed(draft, &sample, at, at);
}

static void cached_reports_do_not_advance_center(const GcControllerMatch *controller)
{
    GcStickCalibrationDraft draft = {0};
    assert(gc_stick_calibration_begin(&draft, controller, 50) == 0);
    const ScePadData same_report = {.leftStick = {139, 120}, .rightStick = {129, 129},
                                    .connected = 1};
    for (uint64_t at = 100; at <= 700; at += 200)
        gc_stick_calibration_feed(&draft, &same_report, 51, at);
    assert(draft.center_samples == 1);
    assert(!gc_stick_calibration_center_ready(&draft));
    gc_stick_calibration_feed(&draft, &same_report, 50, 720);
    assert(draft.center_samples == 1);
    for (uint64_t at = 800; at <= 1400; at += 200)
        gc_stick_calibration_feed(&draft, &same_report, at / 200 + 50, at);
    assert(gc_stick_calibration_center_ready(&draft));
}

static void save_second_controller(const GcControllerMatch *controller)
{
    GcStickCalibrationDraft draft = {0};
    assert(gc_stick_calibration_begin(&draft, controller, 0) == 0);
    assert(!draft.before.enabled);
    for (uint64_t at = 100; at <= 700; at += 200)
        feed(&draft, 118, 125, 124, 119, at);
    assert(gc_stick_calibration_range(&draft) == 0);
    feed(&draft, 12, 22, 17, 6, 800);
    feed(&draft, 249, 200, 243, 255, 900);
    assert(gc_stick_calibration_review(&draft) == 0);
    assert(gc_stick_calibration_save(&draft, controller) == 0);
}

int main(void)
{
    char root[] = "/tmp/gc-stick-test-XXXXXX";
    assert(mkdtemp(root));
    assert(gc_stick_calibration_store_open(root) == 0);
    GcControllerMatch controller = source();
    cached_reports_do_not_advance_center(&controller);
    GcControllerMatch other = controller;
    strcpy(other.identity.instance_id, "bt-classic:010203040507");
    GcControllerMatch reconnected = controller;
    ++reconnected.connection_generation;
    GcControllerMatch collision = controller;
    collision.identity.state = GC_INSTANCE_COLLISION;
    collision.identity.proof = GC_INSTANCE_PROOF_NONE;
    assert(!gc_stick_calibration_eligible(&collision));

    GcStickCalibrationDraft draft = {0};
    assert(gc_stick_calibration_begin(&draft, &collision, 0) != 0);
    assert(gc_stick_calibration_begin(&draft, &controller, 0) == 0);
    assert(gc_stick_calibration_range(&draft) != 0);
    feed(&draft, 137, 122, 127, 131, 100);
    feed(&draft, 137, 122, 127, 131, 250);
    feed(&draft, 141, 118, 131, 127, 450);
    assert(gc_stick_calibration_range(&draft) != 0);
    feed(&draft, 139, 120, 129, 129, 700);
    assert(gc_stick_calibration_range(&draft) == 0);

    assert(gc_stick_calibration_review(&draft) != 0);
    feed(&draft, 20, 16, 30, 5, 800);
    assert(gc_stick_calibration_review(&draft) != 0);
    feed(&draft, 240, 229, 230, 255, 900);
    assert(gc_stick_calibration_review(&draft) == 0);
    assert(draft.after.axes[0].center_min == 137);
    assert(draft.after.axes[0].center_max == 141);
    feed(&draft, 100, 120, 129, 129, 1000);
    char preview[96];
    gc_stick_calibration_summary(&draft, 0, preview, sizeof preview);
    assert(strstr(preview, "Live 100 to 87"));
    uint8_t neutral[] = {137, 122, 127, 131};
    gc_stick_calibration_apply(&draft.after, neutral);
    assert(memcmp(neutral, (uint8_t[]){128, 128, 128, 128}, 4) == 0);
    uint8_t endpoints[] = {20, 229, 30, 255};
    gc_stick_calibration_apply(&draft.after, endpoints);
    assert(memcmp(endpoints, (uint8_t[]){0, 255, 0, 255}, 4) == 0);
    uint8_t intermediate[] = {78, 175, 0, 127};
    gc_stick_calibration_apply(&draft.after, intermediate);
    assert(intermediate[0] > 62 && intermediate[0] < 66 &&
           intermediate[1] > 188 && intermediate[1] < 193 &&
           intermediate[2] == 0 && intermediate[3] == 128);

    uint8_t unchanged[] = {139, 120, 129, 129};
    gc_stick_calibration_apply_saved(&controller, unchanged);
    assert(unchanged[0] == 139);
    assert(gc_stick_calibration_save(&draft, &other) != 0);
    assert(gc_stick_calibration_save(&draft, &reconnected) != 0);
    assert(gc_stick_calibration_save(&draft, &controller) == 0);
    assert(gc_stick_calibration_save(&draft, &controller) != 0);
    gc_stick_calibration_store_close();
    assert(gc_stick_calibration_store_open(root) == 0);
    for (int attempt = 0; attempt < 4; ++attempt) {
        const GcControllerMatch *selected[] = {&other, &collision, &controller, &reconnected};
        uint8_t values[] = {139, 120, 129, 129};
        gc_stick_calibration_apply_saved(selected[attempt], values);
        assert(values[0] == (attempt < 2 ? 139 : 128));
    }
    assert(gc_stick_calibration_begin(&draft, &reconnected, 0) == 0);
    assert(draft.before.enabled);
    gc_stick_calibration_cancel(&draft);
    assert(draft.stage == GC_STICK_IDLE);

    save_second_controller(&other);
    gc_stick_calibration_store_close();
    assert(gc_stick_calibration_store_open(root) == 0);
    uint8_t second_neutral[] = {118, 125, 124, 119};
    gc_stick_calibration_apply_saved(&other, second_neutral);
    assert(memcmp(second_neutral, (uint8_t[]){128, 128, 128, 128}, 4) == 0);
    uint8_t first_neutral[] = {139, 120, 129, 129};
    gc_stick_calibration_apply_saved(&reconnected, first_neutral);
    assert(memcmp(first_neutral, (uint8_t[]){128, 128, 128, 128}, 4) == 0);

    gc_stick_calibration_store_close();
    char path[256];
    snprintf(path, sizeof path, "%s/stick-calibration.db", root);
    assert(unlink(path) == 0);
    assert(rmdir(root) == 0);
    puts("stick calibration passed");
    return 0;
}
