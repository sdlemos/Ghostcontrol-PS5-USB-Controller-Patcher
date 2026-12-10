/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "gc_autocompat.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define HASH "89e2f25adbb3dcb314811a7988ee99a18c7d849d350e61ef45f72afa94164f73"
#define HEADER "schema=1\ntransport=usb\nvid=1234\npid=5678\ninterface=2\n" \
    "descriptor=" HASH "\nreport_id=0\nreport_length=1\n" \
    "brand=Example\nmodel=Gamepad\nrevision=V2\n"
#define CROSS "hid.button.CROSS=0,0,1,9,1,0,1,1\n"

static void rejects(const char *text)
{
    GcAutoProfile output = {0};
    memset(output.model, 'm', sizeof output.model);
    assert(gc_autocompat_parse(text, strlen(text), &output) != 0);
    assert(output.model[0] == 'm');
}

int main(void)
{
    const char wire[] = HEADER CROSS;
    GcAutoProfile entry;
    assert(!gc_autocompat_parse(wire, sizeof wire - 1, &entry));
    assert(!strcmp(entry.model, "Gamepad"));
    const char classic[] = "schema=1\ntransport=bt-classic\nvid=1234\npid=5678\ninterface=0\n"
        "descriptor=" HASH "\nreport_id=0\nreport_length=1\n"
        "brand=Example\nmodel=Gamepad\nrevision=V2\n" CROSS;
    GcAutoProfile wireless;
    assert(!gc_autocompat_parse(classic, sizeof classic - 1, &wireless));
    assert(wireless.key.transport == GC_AUTO_BT_CLASSIC);
    GcAutoKey same_hardware = wireless.key;
    same_hardware.transport = GC_AUTO_USB;
    assert(!gc_autocompat_same(&wireless.key, &same_hardware));
    assert(gc_autocompat_same(&entry.key, &entry.key));
    GcAutoKey other = entry.key;
    other.interface_number++;
    assert(!gc_autocompat_same(&entry.key, &other));
    other = entry.key;
    other.descriptor[0] ^= 1;
    assert(!gc_autocompat_same(&entry.key, &other));
    other = entry.key;
    other.report_length++;
    assert(!gc_autocompat_same(&entry.key, &other));

    rejects(HEADER);
    rejects(HEADER CROSS CROSS);
    rejects(HEADER CROSS "hid.button.CIRCLE=0,0,1,9,1,0,1,1\n");
    rejects(HEADER "hid.button.CIRCLE=0,8,1,9,1,0,1,1\n");
    rejects(HEADER "hid.button.PS=0,0,1,9,1,0,1,1\n");
    rejects(HEADER "hid.button.CROSS=0,999999999999,1,9,1,0,1,1\n");
    rejects(HEADER CROSS "url=https://example.org/file\n");
    rejects(HEADER CROSS "serial=123\n");
    assert(gc_autocompat_parse(wire, sizeof wire, &entry) != 0);

    char exported[GC_AUTOCOMPAT_TEXT_MAX];
    int n = gc_autocompat_serialize(&entry, exported, sizeof exported);
    assert(n == (int)(sizeof wire - 1) && !strcmp(wire, exported));
    const uint8_t descriptor[] = {
        0x05,1,0x09,5,0xa1,1,0x05,9,0x09,1,0x15,0,0x25,1,
        0x75,1,0x95,1,0x81,2,0x75,7,0x95,1,0x81,1,0xc0
    };
    GcHidLayout layout;
    assert(!gc_hid_parse_descriptor(descriptor, sizeof descriptor, &layout));
    assert(gc_autocompat_matches_layout(&entry, &layout));
    GcAutoProfile unbound = entry;
    unbound.profile.hid_buttons[GC_BUTTON_CROSS].source.usage++;
    assert(!gc_autocompat_matches_layout(&unbound, &layout));
    ScePadData pad;
    uint8_t report[] = {1};
    assert(gc_autocompat_map(&entry, &entry.key, &layout, report, sizeof report, &pad));
    assert(pad.buttons == SCE_PAD_BUTTON_CROSS);
    GcAutoProfile trigger = entry;
    trigger.profile.hid_buttons[GC_BUTTON_L2] = trigger.profile.hid_buttons[GC_BUTTON_CROSS];
    trigger.profile.hid_buttons[GC_BUTTON_CROSS].present = 0;
    assert(gc_autocompat_map(&trigger, &trigger.key, &layout, report, sizeof report, &pad));
    assert(pad.buttons == SCE_PAD_BUTTON_L2 && pad.analogButtons.l2 == 255);
    report[0] = 0;
    assert(gc_autocompat_map(&entry, &entry.key, &layout, report, sizeof report, &pad));
    assert(!pad.buttons);
    assert(!gc_autocompat_map(&entry, &other, &layout, report, sizeof report, &pad));
    assert(gc_autocompat_single_input(&layout, 0));
    const uint8_t multiple_reports[] = {
        0x05,1,0x09,5,0xa1,1,0x85,1,0x05,9,0x09,1,0x15,0,0x25,1,
        0x75,1,0x95,1,0x81,2,0x75,7,0x95,1,0x81,1,
        0x85,2,0x05,1,0x09,0x30,0x75,8,0x95,1,0x81,6,0xc0
    };
    assert(!gc_hid_parse_descriptor(multiple_reports, sizeof multiple_reports, &layout));
    assert(layout.count == 1 && layout.raw_count == 0);
    assert(!gc_autocompat_single_input(&layout, 1));

    GcAutoCheck check;
    gc_autocompat_check_start(&check, SCE_PAD_BUTTON_CROSS, 3, SCE_PAD_BUTTON_CROSS);
    gc_autocompat_check_feed(&check, 3, 0);
    gc_autocompat_check_feed(&check, 4, SCE_PAD_BUTTON_CROSS);
    gc_autocompat_check_feed(&check, 5, 0);
    gc_autocompat_check_feed(&check, 6, SCE_PAD_BUTTON_CROSS | SCE_PAD_BUTTON_CIRCLE);
    gc_autocompat_check_feed(&check, 7, SCE_PAD_BUTTON_CROSS);
    gc_autocompat_check_feed(&check, 8, 0);
    assert(!check.passed);
    gc_autocompat_check_feed(&check, 9, SCE_PAD_BUTTON_CROSS);
    gc_autocompat_check_feed(&check, 9, 0);
    assert(!check.passed);
    gc_autocompat_check_feed(&check, 10, 0);
    assert(check.passed);
    gc_autocompat_check_start(&check, SCE_PAD_BUTTON_CROSS, 10, 0);
    gc_autocompat_check_feed(&check, 11, SCE_PAD_BUTTON_CROSS);
    gc_autocompat_check_feed(&check, 12, 0);
    assert(check.passed);
    strcpy(entry.revision, "V2\nhid.button.CIRCLE=0,1,1,9,2,0,1,1");
    assert(gc_autocompat_serialize(&entry, exported, sizeof exported) < 0);
    puts("AutoCompat replay passed");
}
