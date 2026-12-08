/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "gc_stick_calibration.h"
#include "gc_file_safety.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define GC_STICK_SAVED_MAX 32
#define GC_STICK_PATH_MAX 384
#define GC_STICK_SCHEMA "GC_STICK_CALIBRATION 1\n"
#define GC_STICK_RECORD_MAX 160
#define GC_STICK_MIN_TRAVEL 24

typedef struct {
    char id[GC_INSTANCE_ID_MAX], protocol[32];
    uint16_t vid, pid;
    GcStickCalibration calibration;
} SavedCalibration;

static pthread_mutex_t store_lock = PTHREAD_MUTEX_INITIALIZER;
static char store_path[GC_STICK_PATH_MAX];
static SavedCalibration store[GC_STICK_SAVED_MAX];
static size_t store_count;

static int valid_id(const char id[GC_INSTANCE_ID_MAX])
{
    return !memcmp(id, "bt-classic:", 11) && id[23] == '\0' &&
           strspn(id + 11, "0123456789ABCDEF") == 12 &&
           strcmp(id + 11, "000000000000") && strcmp(id + 11, "FFFFFFFFFFFF");
}

static int valid_protocol(const char protocol[32])
{
    size_t length = strnlen(protocol, 32);
    return length && length < 32 && strspn(protocol,
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == length;
}

int gc_stick_calibration_eligible(const GcControllerMatch *source)
{
    return source && source->transport == GC_INSTANCE_TRANSPORT_CLASSIC &&
           source->connection_generation && source->occurrence_generation && source->vid &&
           source->identity.state == GC_INSTANCE_STABLE &&
           source->identity.proof == GC_INSTANCE_PROOF_CLASSIC_PEER &&
           valid_id(source->identity.instance_id) && valid_protocol(source->protocol);
}

static int same_connection(const GcControllerMatch *expected, const GcControllerMatch *current)
{
    return gc_stick_calibration_eligible(expected) && gc_stick_calibration_eligible(current) &&
           expected->connection_generation == current->connection_generation &&
           expected->occurrence_generation == current->occurrence_generation &&
           expected->vid == current->vid && expected->pid == current->pid &&
           !strncmp(expected->session_id, current->session_id, sizeof expected->session_id) &&
           !strncmp(expected->path, current->path, sizeof expected->path) &&
           !strcmp(expected->protocol, current->protocol) &&
           !strcmp(expected->identity.instance_id, current->identity.instance_id);
}

static int valid_axis(const GcStickAxisCalibration *axis)
{
    return axis->center_min >= 64 && axis->center_max <= 192 &&
           axis->center_max >= axis->center_min && axis->center_max - axis->center_min <= 32 &&
           axis->center_min - axis->low >= GC_STICK_MIN_TRAVEL &&
           axis->high - axis->center_max >= GC_STICK_MIN_TRAVEL;
}

static int number(const char *token, unsigned maximum, unsigned *value)
{
    if (!token || !*token || strspn(token, "0123456789") != strlen(token)) return -1;
    char *end;
    errno = 0;
    unsigned long decoded = strtoul(token, &end, 10);
    if (errno || *end || decoded > maximum) return -1;
    *value = (unsigned)decoded;
    return 0;
}

static int read_record(char *line, SavedCalibration *record)
{
    static const char separator[] = " \t\r\n";
    char *save = NULL;
    const char *id = strtok_r(line, separator, &save);
    const char *protocol = strtok_r(NULL, separator, &save);
    unsigned vid, pid;
    if (!id || strlen(id) != sizeof record->id - 1 || !valid_id(id) || !protocol ||
        strlen(protocol) >= sizeof record->protocol || !valid_protocol(protocol) ||
        number(strtok_r(NULL, separator, &save), UINT16_MAX, &vid) || !vid ||
        number(strtok_r(NULL, separator, &save), UINT16_MAX, &pid)) return -1;
    snprintf(record->id, sizeof record->id, "%s", id);
    snprintf(record->protocol, sizeof record->protocol, "%s", protocol);
    record->vid = (uint16_t)vid;
    record->pid = (uint16_t)pid;
    for (unsigned i = 0; i < GC_STICK_AXIS_COUNT; ++i) {
        unsigned low, center_min, center_max, high;
        if (number(strtok_r(NULL, separator, &save), UINT8_MAX, &low) ||
            number(strtok_r(NULL, separator, &save), UINT8_MAX, &center_min) ||
            number(strtok_r(NULL, separator, &save), UINT8_MAX, &center_max) ||
            number(strtok_r(NULL, separator, &save), UINT8_MAX, &high)) return -1;
        GcStickAxisCalibration *axis = &record->calibration.axes[i];
        *axis = (GcStickAxisCalibration){low, center_min, center_max, high};
        if (!valid_axis(axis)) return -1;
    }
    record->calibration.enabled = 1;
    return strtok_r(NULL, separator, &save) ? -1 : 0;
}

static int read_store(const char *path)
{
    int fd = gc_open_private_regular(path, O_RDONLY, 0);
    if (fd < 0) return errno == ENOENT ? 0 : -1;
    FILE *file = fdopen(fd, "r");
    if (!file) { close(fd); return -1; }
    char line[256];
    int rc = -1;
    if (!fgets(line, sizeof line, file) || strcmp(line, GC_STICK_SCHEMA)) goto done;
    while (fgets(line, sizeof line, file)) {
        if (!strchr(line, '\n') || store_count == GC_STICK_SAVED_MAX ||
            read_record(line, &store[store_count])) goto done;
        for (size_t i = 0; i < store_count; ++i)
            if (!strcmp(store[i].id, store[store_count].id)) goto done;
        ++store_count;
    }
    if (!ferror(file)) rc = 0;
done:
    if (fclose(file)) rc = -1;
    return rc;
}

int gc_stick_calibration_store_open(const char *root)
{
    pthread_mutex_lock(&store_lock);
    store_path[0] = 0;
    store_count = 0;
    int rc = -1;
    if (root && *root) {
        int length = snprintf(store_path, sizeof store_path, "%s/stick-calibration.db", root);
        if (length > 0 && (size_t)length < sizeof store_path) rc = read_store(store_path);
    }
    if (rc) { store_path[0] = 0; store_count = 0; }
    pthread_mutex_unlock(&store_lock);
    return rc;
}

void gc_stick_calibration_store_close(void)
{
    pthread_mutex_lock(&store_lock);
    store_path[0] = 0;
    store_count = 0;
    pthread_mutex_unlock(&store_lock);
}

int gc_stick_calibration_storage_ready(void)
{
    pthread_mutex_lock(&store_lock);
    int ready = store_path[0] != 0;
    pthread_mutex_unlock(&store_lock);
    return ready;
}

static int write_record(char *out, size_t capacity, const SavedCalibration *record)
{
    int prefix = snprintf(out, capacity, "%s %s %u %u", record->id, record->protocol,
                          (unsigned)record->vid, (unsigned)record->pid);
    if (prefix < 0 || (size_t)prefix >= capacity) return -1;
    size_t used = (size_t)prefix;
    for (unsigned i = 0; i < GC_STICK_AXIS_COUNT; ++i) {
        const GcStickAxisCalibration *axis = &record->calibration.axes[i];
        int size = snprintf(out + used, capacity - used, " %u %u %u %u", (unsigned)axis->low,
                            (unsigned)axis->center_min, (unsigned)axis->center_max, (unsigned)axis->high);
        if (size < 0 || (size_t)size >= capacity - used) return -1;
        used += (size_t)size;
    }
    if (used + 1 >= capacity) return -1;
    out[used++] = '\n';
    out[used] = '\0';
    return (int)used;
}

/* The in-memory copy changes only after the complete replacement is published. */
static int write_store(const SavedCalibration *record, size_t index)
{
    struct stat destination;
    if (!lstat(store_path, &destination) && (!S_ISREG(destination.st_mode) || destination.st_nlink != 1))
        return -1;
    char data[sizeof GC_STICK_SCHEMA + GC_STICK_SAVED_MAX * GC_STICK_RECORD_MAX] = GC_STICK_SCHEMA;
    size_t used = sizeof GC_STICK_SCHEMA - 1;
    size_t count = index == store_count ? store_count + 1 : store_count;
    for (size_t i = 0; i < count; ++i) {
        int size = write_record(data + used, sizeof data - used, i == index ? record : &store[i]);
        if (size < 0) return -1;
        used += (size_t)size;
    }
    if (gc_replace_private_regular(store_path, data, used)) return -1;
    store[index] = *record;
    store_count = count;
    return 0;
}

static size_t saved_index(const GcControllerMatch *source)
{
    for (size_t i = 0; i < store_count; ++i)
        if (!strcmp(store[i].id, source->identity.instance_id)) return i;
    return store_count;
}

static GcStickCalibration read_saved(const GcControllerMatch *source)
{
    size_t i = saved_index(source);
    if (i == store_count || store[i].vid != source->vid || store[i].pid != source->pid ||
        strcmp(store[i].protocol, source->protocol)) return (GcStickCalibration){0};
    return store[i].calibration;
}

int gc_stick_calibration_begin(GcStickCalibrationDraft *draft, const GcControllerMatch *source,
                               uint64_t previous_sample_sequence)
{
    if (!draft || !gc_stick_calibration_eligible(source)) return -1;
    pthread_mutex_lock(&store_lock);
    int ready = store_path[0] != 0;
    if (ready) {
        *draft = (GcStickCalibrationDraft){.stage = GC_STICK_CENTER,
                .source = *source, .last_sample_sequence = previous_sample_sequence,
                .before = read_saved(source)};
    }
    pthread_mutex_unlock(&store_lock);
    return ready ? 0 : -1;
}

static void widen(uint8_t samples[], uint8_t minimum[], uint8_t maximum[], unsigned count)
{
    for (unsigned i = 0; i < GC_STICK_AXIS_COUNT; ++i) {
        if (!count || samples[i] < minimum[i]) minimum[i] = samples[i];
        if (!count || samples[i] > maximum[i]) maximum[i] = samples[i];
    }
}

static int center_bounds(const GcStickCalibrationDraft *draft)
{
    for (unsigned i = 0; i < GC_STICK_AXIS_COUNT; ++i)
        if (draft->center_min[i] < 64 || draft->center_max[i] > 192 ||
            draft->center_max[i] - draft->center_min[i] > 32) return 0;
    return 1;
}

void gc_stick_calibration_feed(GcStickCalibrationDraft *draft, const ScePadData *input,
                               uint64_t sample_sequence, uint64_t now)
{
    if (!draft || !input || !input->connected || draft->stage == GC_STICK_IDLE ||
        sample_sequence <= draft->last_sample_sequence) return;
    draft->last_sample_sequence = sample_sequence;
    const uint8_t samples[] = {input->leftStick.x, input->leftStick.y,
                               input->rightStick.x, input->rightStick.y};
    memcpy(draft->latest, samples, sizeof samples);
    if (draft->stage == GC_STICK_CENTER) {
        if (now < draft->center_last_ms || now - draft->center_last_ms > 500)
            draft->center_samples = 0;
        widen(draft->latest, draft->center_min, draft->center_max, draft->center_samples);
        if (!center_bounds(draft)) {
            draft->center_samples = 0;
            return;
        }
        if (!draft->center_samples) draft->center_started_ms = now;
        if (draft->center_samples < UINT_MAX) ++draft->center_samples;
        draft->center_last_ms = now;
    } else if (draft->stage == GC_STICK_RANGE) {
        widen(draft->latest, draft->range_min, draft->range_max, draft->range_samples);
        if (draft->range_samples < UINT_MAX) ++draft->range_samples;
    }
}

int gc_stick_calibration_center_ready(const GcStickCalibrationDraft *draft)
{
    return draft && draft->stage == GC_STICK_CENTER && draft->center_samples >= 4 &&
           draft->center_last_ms - draft->center_started_ms >= 500;
}

int gc_stick_calibration_range(GcStickCalibrationDraft *draft)
{
    if (!gc_stick_calibration_center_ready(draft)) return -1;
    draft->stage = GC_STICK_RANGE;
    return 0;
}

static GcStickAxisCalibration measured_axis(const GcStickCalibrationDraft *draft, unsigned i)
{
    return (GcStickAxisCalibration){draft->range_min[i], draft->center_min[i],
                                    draft->center_max[i], draft->range_max[i]};
}

int gc_stick_calibration_range_ready(const GcStickCalibrationDraft *draft)
{
    if (!draft || draft->stage != GC_STICK_RANGE || !draft->range_samples) return 0;
    for (unsigned i = 0; i < GC_STICK_AXIS_COUNT; ++i) {
        const GcStickAxisCalibration axis = measured_axis(draft, i);
        if (!valid_axis(&axis)) return 0;
    }
    return 1;
}

int gc_stick_calibration_review(GcStickCalibrationDraft *draft)
{
    if (!gc_stick_calibration_range_ready(draft)) return -1;
    draft->after.enabled = 1;
    for (unsigned i = 0; i < GC_STICK_AXIS_COUNT; ++i)
        draft->after.axes[i] = measured_axis(draft, i);
    draft->stage = GC_STICK_REVIEW;
    return 0;
}

int gc_stick_calibration_save(GcStickCalibrationDraft *draft, const GcControllerMatch *current)
{
    if (!draft || draft->stage != GC_STICK_REVIEW || !draft->after.enabled ||
        !same_connection(&draft->source, current)) return -1;
    SavedCalibration record = {.vid = current->vid, .pid = current->pid, .calibration = draft->after};
    for (unsigned i = 0; i < GC_STICK_AXIS_COUNT; ++i)
        if (!valid_axis(&draft->after.axes[i])) return -1;
    snprintf(record.id, sizeof record.id, "%s", current->identity.instance_id);
    snprintf(record.protocol, sizeof record.protocol, "%s", current->protocol);
    pthread_mutex_lock(&store_lock);
    size_t index = saved_index(current);
    int rc = store_path[0] && index < GC_STICK_SAVED_MAX ? write_store(&record, index) : -1;
    pthread_mutex_unlock(&store_lock);
    if (!rc) gc_stick_calibration_cancel(draft);
    return rc;
}

void gc_stick_calibration_cancel(GcStickCalibrationDraft *draft)
{
    if (draft) memset(draft, 0, sizeof *draft);
}

static unsigned apply_axis(const GcStickCalibration *calibration, unsigned i, unsigned value)
{
    if (!calibration->enabled) return value;
    const GcStickAxisCalibration *axis = &calibration->axes[i];
    if (value <= axis->low) return 0;
    if (value >= axis->high) return 255;
    if (value < axis->center_min)
        return (value - axis->low) * 128u / (axis->center_min - axis->low);
    if (value > axis->center_max)
        return 128u + (value - axis->center_max) * 127u / (axis->high - axis->center_max);
    return 128;
}

void gc_stick_calibration_apply(const GcStickCalibration *calibration, uint8_t sticks[GC_STICK_AXIS_COUNT])
{
    for (unsigned i = 0; i < GC_STICK_AXIS_COUNT; ++i)
        sticks[i] = (uint8_t)apply_axis(calibration, i, sticks[i]);
}

void gc_stick_calibration_apply_saved(const GcControllerMatch *source, uint8_t sticks[GC_STICK_AXIS_COUNT])
{
    if (!gc_stick_calibration_eligible(source)) return;
    pthread_mutex_lock(&store_lock);
    const GcStickCalibration calibration = read_saved(source);
    pthread_mutex_unlock(&store_lock);
    gc_stick_calibration_apply(&calibration, sticks);
}

const char *gc_stick_calibration_stage_name(GcStickStage stage)
{
    switch (stage) {
    case GC_STICK_CENTER: return "center";
    case GC_STICK_RANGE: return "range";
    case GC_STICK_REVIEW: return "review";
    default: return "idle";
    }
}

void gc_stick_calibration_summary(const GcStickCalibrationDraft *draft, unsigned i,
                                  char *out, size_t capacity)
{
    if (!out || !capacity) return;
    out[0] = '\0';
    if (!draft || i >= GC_STICK_AXIS_COUNT) return;
    if (draft->stage == GC_STICK_REVIEW) {
        snprintf(out, capacity, "Rest %u-%u to 128  |  Range %u-%u to 0-255  |  Live %u to %u",
                 apply_axis(&draft->before, i, draft->center_min[i]),
                 apply_axis(&draft->before, i, draft->center_max[i]),
                 apply_axis(&draft->before, i, draft->range_min[i]),
                 apply_axis(&draft->before, i, draft->range_max[i]),
                 apply_axis(&draft->before, i, draft->latest[i]),
                 apply_axis(&draft->after, i, draft->latest[i]));
    } else if (draft->stage == GC_STICK_CENTER && draft->center_samples) {
        snprintf(out, capacity, "Rest %u-%u", (unsigned)draft->center_min[i],
                 (unsigned)draft->center_max[i]);
    } else if (draft->stage == GC_STICK_RANGE && draft->range_samples) {
        snprintf(out, capacity, "Measured %u-%u", (unsigned)draft->range_min[i],
                 (unsigned)draft->range_max[i]);
    }
}
