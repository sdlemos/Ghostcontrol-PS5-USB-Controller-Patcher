#!/usr/bin/env python3
from pathlib import Path
import subprocess
import tempfile


SOURCE = Path(__file__).resolve().parents[2] / "core" / "src"
HARNESS = r'''
#include "gc_hid.h"
#include "gc_rawmap.h"
#include "gc_setup.h"
#include "controller_ds3.h"
#include "controller_ds4.h"
#include <assert.h>
#include <string.h>

static void test_ds3_layout(void)
{
    /* Minimal HID descriptor with the standard DS3 button/axis positions. */
    const uint8_t descriptor[] = {
        0x05, 0x01, 0x09, 0x04, 0xa1, 0x01, 0x85, 0x01,
        0x75, 0x08, 0x95, 0x01, 0x81, 0x03,
        0x05, 0x09, 0x19, 0x01, 0x29, 0x13, 0x15, 0x00, 0x25, 0x01,
        0x75, 0x01, 0x95, 0x13, 0x81, 0x02, 0x95, 0x0d, 0x81, 0x03,
        0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35,
        0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x04, 0x81, 0x02,
        0xc0,
    };
    static const uint32_t expected[] = {
        SCE_PAD_BUTTON_SHARE, SCE_PAD_BUTTON_L3, SCE_PAD_BUTTON_R3,
        SCE_PAD_BUTTON_OPTIONS, SCE_PAD_BUTTON_UP, SCE_PAD_BUTTON_RIGHT,
        SCE_PAD_BUTTON_DOWN, SCE_PAD_BUTTON_LEFT, SCE_PAD_BUTTON_L2,
        SCE_PAD_BUTTON_R2, SCE_PAD_BUTTON_L1, SCE_PAD_BUTTON_R1,
        SCE_PAD_BUTTON_TRIANGLE, SCE_PAD_BUTTON_CIRCLE, SCE_PAD_BUTTON_CROSS,
        SCE_PAD_BUTTON_SQUARE, SCE_PAD_BUTTON_PS, 0, 0,
    };
    GcHidLayout layout;
    ScePadData pad = {0};
    uint8_t report[49] = {[0] = 1, [6] = 18, [7] = 118, [8] = 213, [9] = 238};
    assert(gc_hid_parse_descriptor(descriptor, sizeof(descriptor), &layout) == 0);
    assert(layout.count == 23);
    gc_hid_set_device(&layout, 0x054c, 0x0268);
    for (size_t button = 0; button < sizeof(expected) / sizeof(expected[0]); ++button) {
        const size_t byte = 2 + button / 8;
        report[byte] = (uint8_t)(1u << (button % 8));
        assert(gc_hid_input(&layout, report, sizeof(report), &pad));
        assert(pad.buttons == expected[button]);
        assert(pad.analogButtons.l2 == (button == 8 ? 255 : 0));
        assert(pad.analogButtons.r2 == (button == 9 ? 255 : 0));
        report[byte] = 0;
        assert(gc_hid_input(&layout, report, sizeof(report), &pad));
        assert(pad.buttons == 0 && pad.analogButtons.l2 == 0 && pad.analogButtons.r2 == 0);
    }
    assert(pad.leftStick.x == 18 && pad.leftStick.y == 118);
    assert(pad.rightStick.x == 213 && pad.rightStick.y == 238);
    report[2] = 1;

    GcProfile profile = {.schema = GC_PROFILE_SCHEMA};
    GcHidState state = {0};
    profile.hid_buttons[GC_BUTTON_CROSS] = (GcHidButtonBinding){
        .present = 1, .active_value = 1, .source = {
            .offset = 8, .bits = 1, .page = 9, .usage = 1, .report = 1,
            .minimum = 0, .maximum = 1,
        },
    };
    assert(gc_hid_input_profile(&layout, report, sizeof(report), &state, &profile, &pad));
    assert(pad.buttons == SCE_PAD_BUTTON_CROSS);

    memset(&pad, 0, sizeof(pad));
    gc_hid_set_device(&layout, 0x12ba, 0x0100);
    assert(gc_hid_input(&layout, report, sizeof(report), &pad));
    assert(pad.buttons == SCE_PAD_BUTTON_SQUARE);
    memset(&pad, 0, sizeof(pad));
    gc_hid_set_device(&layout, 0x054c, 0x05c4);
    assert(gc_hid_input(&layout, report, sizeof(report), &pad));
    assert(pad.buttons == SCE_PAD_BUTTON_CROSS);

    memset(&pad, 0, sizeof(pad));
    layout.fields[1].offset = 0;
    gc_hid_set_device(&layout, 0x054c, 0x0268);
    assert(gc_hid_input(&layout, report, sizeof(report), &pad));
    assert(pad.buttons == SCE_PAD_BUTTON_CROSS);
}

static void test_long_wake_baseline(void)
{
    const GcProfile profile = {0};
    GcSetup setup = {0};
    const ScePadData input = {0};
    uint8_t report[49] = {[0] = 1, [48] = 1};
    gc_setup_begin(&setup, &profile, "pad");
    assert(gc_setup_arm(&setup, GC_BUTTON_CROSS, 0, 1) == 0);
    gc_setup_set_raw_span(&setup, 48, 1);
    (void)gc_setup_feed_raw(&setup, "pad", report, sizeof(report), &input, 2);
    assert(setup.neutral);
    assert(!setup.profile.hid_buttons[GC_BUTTON_CROSS].present);
}

static void test_raw_span(void)
{
    const GcProfile profile = {0};
    GcSetup setup = {0};
    const ScePadData input = {0};
    uint8_t report[8] = {1};
    gc_setup_begin(&setup, &profile, "pad");
    assert(gc_setup_arm(&setup, GC_BUTTON_CROSS, 0, 1) == 0);
    gc_setup_set_raw_span(&setup, 6, 1);
    (void)gc_setup_feed_raw(&setup, "pad", report, sizeof(report), &input, 2);
    report[6] = 1;
    (void)gc_setup_feed_raw(&setup, "pad", report, sizeof(report), &input, 100);
    const GcHidButtonBinding *binding = &setup.profile.hid_buttons[GC_BUTTON_CROSS];
    assert(binding->present && binding->source.offset == 48);
}

static void test_rawmap_protocol(void)
{
    GcProfile profile = {0};
    ScePadData pad = {.buttons = SCE_PAD_BUTTON_UP};
    const uint8_t hid[49] = {1, 0, 1};
    const uint8_t xusb[20] = {0, 0x14, 1};
    profile.hid_buttons[GC_BUTTON_CROSS] = (GcHidButtonBinding){
        .present = 1, .source = {
            .offset = 16, .bits = 1, .page = GC_RAWMAP_PAGE, .report = GC_RAWMAP_REPORT,
        },
    };
    gc_rawmap_apply(&profile, hid, sizeof(hid), &pad);
    assert(pad.buttons == (SCE_PAD_BUTTON_UP | SCE_PAD_BUTTON_CROSS));
    pad.buttons = SCE_PAD_BUTTON_UP;
    gc_rawmap_apply(&profile, xusb, sizeof(xusb), &pad);
    assert(pad.buttons == SCE_PAD_BUTTON_CROSS);
}

static void test_native_controllers(void)
{
    ScePadData pad = {0};
    const uint8_t ds3[49] = {[0] = 1, [2] = 0x10, [3] = 0x40, [6] = 80, [18] = 31, [19] = 190};
    const uint8_t ds4[64] = {[0] = 1, [1] = 80, [5] = 0x21, [6] = 1, [8] = 31, [9] = 190};
    assert(ds3_is_compatible_vidpid(0x054c, 0x0268));
    assert(!ds3_is_compatible_vidpid(0x12ba, 0x0100));
    assert(!ds4_is_compatible_vidpid(0x054c, 0x0268));
    assert(ds4_is_compatible_vidpid(0x054c, 0x05c4));
    assert(ds4_is_compatible_vidpid(0x054c, 0x09cc));
    assert(ds3_handle_packet(-1, NULL, ds3, sizeof(ds3), &pad));
    assert(pad.buttons == (SCE_PAD_BUTTON_UP | SCE_PAD_BUTTON_CROSS));
    assert(pad.leftStick.x == 80 && pad.analogButtons.l2 == 31 && pad.analogButtons.r2 == 190);
    assert(ds4_handle_packet(-1, NULL, ds4, sizeof(ds4), &pad));
    assert(pad.buttons == (SCE_PAD_BUTTON_UP | SCE_PAD_BUTTON_RIGHT | SCE_PAD_BUTTON_CROSS | SCE_PAD_BUTTON_L1));
    assert(pad.leftStick.x == 80 && pad.analogButtons.l2 == 31 && pad.analogButtons.r2 == 190);
}


static void test_ps2_twin_usb(void)
{
    /* Twin USB 202-byte descriptor input fields, excluding output and units. */
#define PORT(report) \
    0x05, 0x01, 0x09, 0x04, 0xa1, 0x01, 0x85, report, \
    0x09, 0x32, 0x09, 0x35, 0x09, 0x30, 0x09, 0x31, \
    0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x04, 0x81, 0x02, \
    0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42, \
    0x05, 0x09, 0x19, 0x01, 0x29, 0x0c, 0x15, 0x00, 0x25, 0x01, \
    0x75, 0x01, 0x95, 0x0c, 0x81, 0x02, 0x75, 0x08, 0x95, 0x01, 0x81, 0x03, 0xc0
    const uint8_t descriptor[] = {PORT(1), PORT(2)};
#undef PORT
    static const uint32_t buttons[] = {
        SCE_PAD_BUTTON_TRIANGLE, SCE_PAD_BUTTON_CIRCLE, SCE_PAD_BUTTON_CROSS,
        SCE_PAD_BUTTON_SQUARE, SCE_PAD_BUTTON_L2, SCE_PAD_BUTTON_R2,
        SCE_PAD_BUTTON_L1, SCE_PAD_BUTTON_R1, SCE_PAD_BUTTON_SHARE,
        SCE_PAD_BUTTON_OPTIONS, SCE_PAD_BUTTON_L3, SCE_PAD_BUTTON_R3,
    };
    GcHidLayout layout;
    GcHidState state = {0};
    ScePadData pad = {0};
    uint8_t port1[8] = {1, 167, 219, 41, 92, 8};
    const uint8_t port2[8] = {2, 128, 128, 128, 128, 8};
    assert(gc_hid_parse_descriptor(descriptor, sizeof descriptor, &layout) == 0);
    assert(layout.numbered && layout.count == 34);
    assert(!ds3_is_compatible_vidpid(0x0810, 0x0001));
    assert(ds3_is_compatible_vidpid(0x0810, 0x0003));
    gc_hid_set_device(&layout, 0x0810, 0x0001);
    for (size_t button = 0; button < sizeof buttons / sizeof buttons[0]; ++button) {
        const size_t bit = 4 + button;
        port1[5 + bit / 8] |= (uint8_t)(1u << (bit % 8));
        assert(gc_hid_input(&layout, port1, sizeof port1, &pad));
        assert(pad.buttons == buttons[button]);
        assert(pad.analogButtons.l2 == (button == 4 ? 255 : 0));
        assert(pad.analogButtons.r2 == (button == 5 ? 255 : 0));
        port1[5 + bit / 8] &= (uint8_t)~(1u << (bit % 8));
    }
    assert(pad.leftStick.x == 41 && pad.leftStick.y == 92);
    assert(pad.rightStick.x == 219 && pad.rightStick.y == 167);
    port1[5] = 0x41;
    assert(gc_hid_input(&layout, port1, sizeof port1, &pad));
    assert(pad.buttons == (SCE_PAD_BUTTON_UP | SCE_PAD_BUTTON_RIGHT | SCE_PAD_BUTTON_CROSS));
    assert(gc_hid_state_update(&state, &layout, port1, sizeof port1));
    assert(!gc_hid_input(&layout, port1, sizeof port1 - 1, &pad));
    assert(!gc_hid_input(&layout, port2, sizeof port2, &pad));
    assert(!gc_hid_state_update(&state, &layout, port2, sizeof port2));
    assert(pad.buttons == (SCE_PAD_BUTTON_UP | SCE_PAD_BUTTON_RIGHT | SCE_PAD_BUTTON_CROSS));
    port1[5] = 8;
    assert(gc_hid_input(&layout, port1, sizeof port1, &pad));
    assert(pad.buttons == 0);
    gc_hid_set_device(&layout, 0x0810, 0x0002);
    assert(gc_hid_input(&layout, port2, sizeof port2, &pad));
    assert(gc_hid_parse_descriptor(descriptor, sizeof descriptor / 2, &layout) == 0);
    gc_hid_set_device(&layout, 0x0810, 0x0001);
    port1[5] = 0x18;
    assert(gc_hid_input(&layout, port1, sizeof port1, &pad));
    assert(pad.buttons == SCE_PAD_BUTTON_CROSS); /* Same USB ID, different descriptor. */
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    if (strcmp(argv[1], "ds3") == 0) test_ds3_layout();
    else if (strcmp(argv[1], "baseline") == 0) test_long_wake_baseline();
    else if (strcmp(argv[1], "span") == 0) test_raw_span();
    else if (strcmp(argv[1], "rawmap") == 0) test_rawmap_protocol();
    else if (strcmp(argv[1], "native") == 0) test_native_controllers();
    else if (strcmp(argv[1], "ps2") == 0) test_ps2_twin_usb();
    else assert(0);
}
'''

with tempfile.TemporaryDirectory(prefix="gc-ds3-usb-") as temporary:
    work = Path(temporary)
    test = work / "ds3_usb_mapping.c"
    executable = work / "ds3_usb_mapping"
    test.write_text(HARNESS, encoding="utf-8")
    subprocess.run([
        "cc", "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror",
        "-ffunction-sections", "-fdata-sections", "-I", str(SOURCE), str(test),
        "-I", str(SOURCE.parent / "tests" / "usb" / "stub"),
        *(str(SOURCE / f"gc_{part}.c") for part in ("hid", "profile", "rawmap", "setup")),
        str(SOURCE / "controller_ds3.c"), str(SOURCE / "controller_ds4.c"),
        "-Wl,--gc-sections", "-lm", "-o", str(executable),
    ], check=True)
    results = {case: subprocess.run([str(executable), case], cwd=work).returncode
               for case in ("ds3", "baseline", "span", "rawmap", "native", "ps2")}
    assert not any(results.values()), results
    print("PASS: DS3 HID mapping, native DS3/DS4, GH5 isolation, PS2 Twin USB, 49-byte baseline and raw bindings")
