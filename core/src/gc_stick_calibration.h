/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "gc_controller_instance.h"
#include "gc_types.h"
#include <stddef.h>

#define GC_STICK_AXIS_COUNT 4

typedef struct {
    uint8_t low, center_min, center_max, high;
} GcStickAxisCalibration;

typedef struct {
    int enabled;
    GcStickAxisCalibration axes[GC_STICK_AXIS_COUNT];
} GcStickCalibration;

typedef enum { GC_STICK_IDLE, GC_STICK_CENTER, GC_STICK_RANGE, GC_STICK_REVIEW } GcStickStage;

typedef struct {
    GcStickStage stage;
    GcControllerMatch source;
    uint64_t last_sample_sequence;
    uint64_t center_started_ms, center_last_ms;
    unsigned center_samples, range_samples;
    uint8_t center_min[GC_STICK_AXIS_COUNT], center_max[GC_STICK_AXIS_COUNT];
    uint8_t range_min[GC_STICK_AXIS_COUNT], range_max[GC_STICK_AXIS_COUNT];
    uint8_t latest[GC_STICK_AXIS_COUNT];
    GcStickCalibration before, after;
} GcStickCalibrationDraft;

int gc_stick_calibration_store_open(const char *root);
void gc_stick_calibration_store_close(void);
int gc_stick_calibration_eligible(const GcControllerMatch *source);
int gc_stick_calibration_storage_ready(void);
int gc_stick_calibration_begin(GcStickCalibrationDraft *draft, const GcControllerMatch *source,
                               uint64_t previous_sample_sequence);
void gc_stick_calibration_feed(GcStickCalibrationDraft *draft, const ScePadData *input,
                               uint64_t sample_sequence, uint64_t now);
int gc_stick_calibration_center_ready(const GcStickCalibrationDraft *draft);
int gc_stick_calibration_range_ready(const GcStickCalibrationDraft *draft);
int gc_stick_calibration_range(GcStickCalibrationDraft *draft);
int gc_stick_calibration_review(GcStickCalibrationDraft *draft);
/* The caller holds the exact source lease until this returns. */
int gc_stick_calibration_save(GcStickCalibrationDraft *draft, const GcControllerMatch *current);
void gc_stick_calibration_cancel(GcStickCalibrationDraft *draft);
const char *gc_stick_calibration_stage_name(GcStickStage stage);
void gc_stick_calibration_summary(const GcStickCalibrationDraft *draft, unsigned axis,
                                  char *out, size_t capacity);
/* Axis order is LX, LY, RX, RY in original decoded coordinates. */
void gc_stick_calibration_apply(const GcStickCalibration *calibration, uint8_t sticks[GC_STICK_AXIS_COUNT]);
void gc_stick_calibration_apply_saved(const GcControllerMatch *source, uint8_t sticks[GC_STICK_AXIS_COUNT]);
