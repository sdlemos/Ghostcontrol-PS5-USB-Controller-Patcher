/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "gc_autocompat.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static int hex_field(const char *text, uint8_t *out, size_t size)
{
    if (strlen(text) != size * 2) return -1;
    for (size_t i = 0; i < size; ++i) {
        const int high = hex_digit(text[i * 2]);
        const int low = hex_digit(text[i * 2 + 1]);
        if (high < 0 || low < 0) return -1;
        out[i] = (uint8_t)(high * 16 + low);
    }
    return 0;
}

static int number(const char **cursor, int64_t low, int64_t high, int64_t *value)
{
    const char *start = *cursor;
    const char *p = start + (*start == '-');
    const char *digits = p;
    while (*p >= '0' && *p <= '9') ++p;
    if (p == digits || p - digits > 10) return -1;
    *value = strtoll(start, NULL, 10);
    if (*value < low || *value > high) return -1;
    *cursor = p;
    return 0;
}

static int unsigned_field(const char *text, unsigned low, unsigned high)
{
    int64_t value;
    if (number(&text, low, high, &value) || *text) return -1;
    return (int)value;
}

static int label(char out[GC_AUTOCOMPAT_LABEL_MAX], const char *text)
{
    const size_t n = strlen(text);
    if (!n || n >= GC_AUTOCOMPAT_LABEL_MAX || text[0] == ' ' || text[n - 1] == ' ')
        return -1;
    for (size_t i = 0; i < n; ++i) {
        const char c = text[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == ' ' || c == '.' || c == '_' || c == '-'))
            return -1;
    }
    memcpy(out, text, n + 1);
    return 0;
}

static char *take_field(char **cursor, const char *name)
{
    char *value = *cursor;
    const size_t n = strlen(name);
    if (strncmp(value, name, n) || value[n] != '=') return NULL;
    value += n + 1;
    char *end = strchr(value, '\n');
    if (!end) return NULL;
    *end = '\0';
    *cursor = end + 1;
    return value;
}

static int read_key(char **cursor, GcAutoProfile *entry)
{
    static const char *names[] = {"schema", "transport", "vid", "pid", "interface",
        "descriptor", "report_id", "report_length", "brand", "model", "revision"};
    const char *values[sizeof names / sizeof names[0]];
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
        values[i] = take_field(cursor, names[i]);
        if (!values[i]) return -1;
    }
    if (strcmp(values[0], "1")) return -1;
    if (!strcmp(values[1], "usb")) entry->key.transport = GC_AUTO_USB;
    else if (!strcmp(values[1], "bt-classic")) entry->key.transport = GC_AUTO_BT_CLASSIC;
    else return -1;
    uint8_t vid[2], pid[2];
    if (hex_field(values[2], vid, sizeof vid) || hex_field(values[3], pid, sizeof pid) ||
        hex_field(values[5], entry->key.descriptor, sizeof entry->key.descriptor))
        return -1;
    const int iface = unsigned_field(values[4], 0, 255);
    const int id = unsigned_field(values[6], 0, 255);
    const int length = unsigned_field(values[7], id > 0 ? 2 : 1, 256);
    if (iface < 0 || (entry->key.transport == GC_AUTO_BT_CLASSIC && iface != 0) ||
        id < 0 || length < 0 ||
        label(entry->brand, values[8]) || label(entry->model, values[9]) ||
        label(entry->revision, values[10])) return -1;
    entry->key.vid = (uint16_t)((vid[0] << 8) | vid[1]);
    entry->key.pid = (uint16_t)((pid[0] << 8) | pid[1]);
    entry->key.interface_number = (uint8_t)iface;
    entry->key.report_id = (uint8_t)id;
    entry->key.report_length = (uint16_t)length;
    const uint8_t absent[32] = {0};
    return entry->key.vid && memcmp(entry->key.descriptor, absent, sizeof absent) ? 0 : -1;
}

static int coordinates(const char *value, int axis, const GcAutoKey *key)
{
    static const int64_t low[] = {0, 0, 1, 0, 0, INT32_MIN, INT32_MIN, INT32_MIN, -1};
    static const int64_t high[] = {255, 2047, 32, 65535, 65535, INT32_MAX, INT32_MAX, INT32_MAX, 1};
    int64_t fields[9];
    const int count = axis ? 9 : 8;
    for (int i = 0; i < count; ++i) {
        if (number(&value, low[i], high[i], &fields[i])) return -1;
        if (i == count - 1) {
            if (*value) return -1;
        } else if (*value++ != ',') return -1;
    }
    if (fields[0] != key->report_id || !fields[3]) return -1;
    if (fields[1] + fields[2] > (key->report_length - (key->report_id != 0)) * 8)
        return -1;
    return 0;
}

static int read_bindings(char *cursor, GcAutoProfile *entry)
{
    uint32_t buttons = 0, axes = 0;
    while (*cursor) {
        char *end = strchr(cursor, '\n');
        if (!end) return -1;
        *end = '\0';
        char *value = strchr(cursor, '=');
        if (!value) return -1;
        *value++ = '\0';
        const int axis = !strncmp(cursor, "hid.axis.", 9);
        if (axis) {
            GcAxis target;
            if (gc_axis_from_name(cursor + 9, &target) || (axes & (1u << target))) return -1;
            axes |= 1u << target;
        } else {
            GcButton target;
            if (strncmp(cursor, "hid.button.", 11) || gc_button_from_name(cursor + 11, &target) ||
                target == GC_BUTTON_PS || target >= GC_BUTTON_INPUT15 ||
                (buttons & (1u << target))) return -1;
            buttons |= 1u << target;
        }
        if (coordinates(value, axis, &entry->key) ||
            gc_profile_apply_key(&entry->profile, cursor, value, NULL, 0)) return -1;
        cursor = end + 1;
    }
    for (int i = 0; i < GC_BUTTON_INPUT15; ++i) {
        const GcHidButtonBinding *a = &entry->profile.hid_buttons[i];
        if (!a->present) continue;
        for (int j = 0; j < i; ++j) {
            const GcHidButtonBinding *b = &entry->profile.hid_buttons[j];
            if (b->present && a->active_value == b->active_value &&
                gc_hid_source_equal(&a->source, &b->source)) return -1;
        }
    }
    for (int i = 0; i < GC_AXIS_COUNT; ++i) {
        const GcHidAxisBinding *a = &entry->profile.hid_axes[i];
        if (!a->present) continue;
        if (i < GC_AXIS_L2 && (a->center <= a->source.minimum || a->center >= a->source.maximum))
            return -1;
        for (int j = 0; j < i; ++j) {
            const GcHidAxisBinding *b = &entry->profile.hid_axes[j];
            if (b->present && gc_hid_source_equal(&a->source, &b->source)) return -1;
        }
    }
    return buttons || axes ? 0 : -1;
}

int gc_autocompat_parse(const char *text, size_t size, GcAutoProfile *out)
{
    if (!text || !out || !size || size >= GC_AUTOCOMPAT_TEXT_MAX || memchr(text, '\0', size))
        return -1;
    char buffer[GC_AUTOCOMPAT_TEXT_MAX];
    memcpy(buffer, text, size);
    buffer[size] = '\0';
    char *cursor = buffer;
    GcAutoProfile candidate = {0};
    gc_profile_defaults(&candidate.profile);
    if (read_key(&cursor, &candidate) || read_bindings(cursor, &candidate)) return -1;
    *out = candidate;
    return 0;
}

int gc_autocompat_serialize(const GcAutoProfile *entry, char *text, size_t size)
{
    if (!entry || !text || !size) return -1;
    char brand[GC_AUTOCOMPAT_LABEL_MAX], model[GC_AUTOCOMPAT_LABEL_MAX];
    char revision[GC_AUTOCOMPAT_LABEL_MAX];
    if (!memchr(entry->brand, 0, sizeof entry->brand) ||
        !memchr(entry->model, 0, sizeof entry->model) ||
        !memchr(entry->revision, 0, sizeof entry->revision) ||
        label(brand, entry->brand) || label(model, entry->model) || label(revision, entry->revision))
        return -1;
    const GcAutoKey *key = &entry->key;
    const char *transport;
    if (key->transport == GC_AUTO_USB) transport = "usb";
    else if (key->transport == GC_AUTO_BT_CLASSIC) transport = "bt-classic";
    else return -1;
    char hash[65];
    for (size_t i = 0; i < sizeof key->descriptor; ++i)
        snprintf(hash + i * 2, 3, "%02x", key->descriptor[i]);
    int used = snprintf(text, size,
        "schema=1\ntransport=%s\nvid=%04x\npid=%04x\ninterface=%u\ndescriptor=%s\n"
        "report_id=%u\nreport_length=%u\nbrand=%.*s\nmodel=%.*s\nrevision=%.*s\n",
        transport, key->vid, key->pid, key->interface_number, hash, key->report_id, key->report_length,
        GC_AUTOCOMPAT_LABEL_MAX, brand, GC_AUTOCOMPAT_LABEL_MAX, model,
        GC_AUTOCOMPAT_LABEL_MAX, revision);
    if (used < 0 || (size_t)used >= size) return -1;
    char profile[GC_PROFILE_TEXT_MAX];
    if (gc_profile_serialize(&entry->profile, profile, sizeof profile) < 0) return -1;
    for (const char *line = profile; *line;) {
        const char *end = strchr(line, '\n');
        if (!end) return -1;
        const size_t n = (size_t)(end - line) + 1;
        if (!strncmp(line, "hid.axis.", 9) ||
            (!strncmp(line, "hid.button.", 11) && strncmp(line, "hid.button.PS=", 14))) {
            if (n >= size - (size_t)used) return -1;
            memcpy(text + used, line, n);
            used += (int)n;
        }
        line = end + 1;
    }
    text[used] = '\0';
    GcAutoProfile verified;
    return gc_autocompat_parse(text, (size_t)used, &verified) ? -1 : used;
}

int gc_autocompat_same(const GcAutoKey *a, const GcAutoKey *b)
{
    return a->transport == b->transport && a->vid == b->vid && a->pid == b->pid &&
        a->interface_number == b->interface_number && a->report_id == b->report_id &&
        a->report_length == b->report_length && !memcmp(a->descriptor, b->descriptor, 32);
}

int gc_autocompat_single_input(const GcHidLayout *layout, uint8_t report_id)
{
    return layout && layout->input_report_count == 1 && layout->input_report_id == report_id &&
        !!layout->numbered == (report_id != 0) && layout->count && layout->count <= GC_HID_MAX_FIELDS;
}

static int source_in_layout(const GcHidSource *source, const GcHidLayout *layout, int allow_array)
{
    for (size_t i = 0; i < layout->count; ++i) {
        const GcHidField *f = &layout->fields[i];
        if (source->report != f->report || source->bits != f->bits || source->page != f->page ||
            source->minimum != f->minimum || source->maximum != f->maximum) continue;
        if (f->is_array) {
            if (allow_array && source->offset == f->array_base && source->usage >= f->array_usage_min &&
                source->usage <= f->array_usage_max) return 1;
        } else if (source->offset == f->offset && source->usage == f->usage) return 1;
    }
    return 0;
}

int gc_autocompat_matches_layout(const GcAutoProfile *entry, const GcHidLayout *layout)
{
    if (!entry || !gc_autocompat_single_input(layout, entry->key.report_id)) return 0;
    for (int i = 0; i < GC_BUTTON_INPUT15; ++i)
        if (entry->profile.hid_buttons[i].present &&
            !source_in_layout(&entry->profile.hid_buttons[i].source, layout, 1)) return 0;
    for (int i = 0; i < GC_AXIS_COUNT; ++i)
        if (entry->profile.hid_axes[i].present &&
            !source_in_layout(&entry->profile.hid_axes[i].source, layout, 0)) return 0;
    return 1;
}

int gc_autocompat_map(const GcAutoProfile *entry, const GcAutoKey *key,
    const GcHidLayout *layout, const uint8_t *raw, size_t size, ScePadData *pad)
{
    if (!entry || !key || !layout || !raw || !pad || !size || size != key->report_length ||
        (layout->numbered && raw[0] != key->report_id) || !gc_autocompat_single_input(layout, key->report_id) ||
        !gc_autocompat_same(&entry->key, key) || layout->ps3_gh_guitar ||
        layout->dualshock3_layout || layout->ps2_twin_usb) return 0;
    ScePadData mapped = {0};
    mapped.leftStick.x = mapped.leftStick.y = mapped.rightStick.x = mapped.rightStick.y = 128;
    GcHidValue values[GC_HID_MAX_FIELDS];
    size_t count = 0;
    if (!gc_hid_values(layout, raw, size, values, GC_HID_MAX_FIELDS, &count)) return 0;
    gc_hid_apply_profile_values(layout, values, count, &entry->profile, &mapped);
    if (!entry->profile.hid_axes[GC_AXIS_L2].present && (mapped.buttons & SCE_PAD_BUTTON_L2))
        mapped.analogButtons.l2 = 255;
    if (!entry->profile.hid_axes[GC_AXIS_R2].present && (mapped.buttons & SCE_PAD_BUTTON_R2))
        mapped.analogButtons.r2 = 255;
    *pad = mapped;
    return 1;
}

void gc_autocompat_check_start(GcAutoCheck *check, uint32_t button, uint64_t sequence,
                               uint32_t current_buttons)
{
    *check = (GcAutoCheck){.button = button, .sequence = sequence, .neutral = current_buttons == 0};
}

void gc_autocompat_check_feed(GcAutoCheck *check, uint64_t sequence, uint32_t buttons)
{
    if (!check->button || check->passed || sequence <= check->sequence) return;
    check->sequence = sequence;
    if (buttons == 0) {
        check->passed = check->pressed;
        check->neutral = 1;
    } else if (check->neutral && buttons == check->button) {
        check->pressed = 1;
    } else {
        check->neutral = 0;
        check->pressed = 0;
    }
}
