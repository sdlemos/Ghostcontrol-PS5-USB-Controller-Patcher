/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "gc_usb.h"
#ifndef GC_GH5_USB_DIAGNOSTIC
#define GC_GH5_USB_DIAGNOSTIC 0
#endif
#include "log.h"
#if GC_AUTOCOMPAT_USB
#include <openssl/evp.h>
#endif
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <dev/usb/usb.h>
#include <dev/usb/usb_ioctl.h>
#include <dev/usb/usbdi.h>
#include <dev/usb/usb_endian.h>

#if GC_GH5_USB_DIAGNOSTIC
typedef struct {
    int used;
    char path[32];
    uint16_t vid, pid;
    int interface_index;
} Gh5TraceKey;
static Gh5TraceKey gh5_trace_keys[16];
static unsigned gh5_trace_next;

/* gc_usb_devices() runs every service pass (8 ms). Keep inventory diagnostics
 * once per device/interface so the log remains useful instead of rotating. */
static int gh5_trace_key_once(const char *path, uint16_t vid, uint16_t pid,
                              int interface_index)
{
    for (unsigned i = 0; i < sizeof gh5_trace_keys / sizeof gh5_trace_keys[0]; ++i) {
        Gh5TraceKey *key = &gh5_trace_keys[i];
        if (key->used && key->vid == vid && key->pid == pid &&
            key->interface_index == interface_index && !strcmp(key->path, path))
            return 0;
    }
    Gh5TraceKey *key = &gh5_trace_keys[gh5_trace_next++ %
        (sizeof gh5_trace_keys / sizeof gh5_trace_keys[0])];
    memset(key, 0, sizeof *key);
    key->used = 1;
    snprintf(key->path, sizeof key->path, "%s", path);
    key->vid = vid;
    key->pid = pid;
    key->interface_index = interface_index;
    return 1;
}
#endif

typedef struct {
    int interface_index, interface_number, alternate_setting;
    uint8_t subclass, protocol;
    GcUsbInterfaceKind kind;
    uint8_t in[15], out[15];
    unsigned in_count, out_count;
    GcHidLayout layout;
} GcUsbCandidate;

static int endpoint_add(GcUsbCandidate *candidate, uint8_t endpoint)
{
    if (!(endpoint & 0x0f) || (endpoint & 0x70)) return -1;
    uint8_t *endpoints = endpoint & 0x80 ? candidate->in : candidate->out;
    unsigned *count = endpoint & 0x80 ? &candidate->in_count : &candidate->out_count;
    for (unsigned i = 0; i < *count; ++i)
        if (endpoints[i] == endpoint) return 0;
    if (*count < 15) endpoints[(*count)++] = endpoint;
    return 0;
}

static int read_hid_layout(int fd, const char *path, uint16_t vid, uint16_t pid,
                           int interface_index, uint8_t interface_number,
                           uint16_t report_length, GcHidLayout *layout)
{
    if (interface_index < 0 || interface_index > 255) return -1;
    uint8_t report[4096];
    if (report_length > sizeof(report)) return -1;
    const size_t receive_length = report_length ? report_length : sizeof(report);
    struct usb_gen_descriptor request;
    memset(&request, 0, sizeof(request));
    request.ugd_data = report;
    request.ugd_maxlen = receive_length;
    request.ugd_iface_index = (uint8_t)interface_index;
    int read_ok = ioctl(fd, USB_GET_REPORT_DESC, &request) == 0;
    if (!read_ok) {
        struct usb_ctl_request control;
        memset(&control, 0, sizeof(control));
        control.ucr_data = report;
        /* Report descriptors are normally much shorter than our bounded
         * receive buffer.  FreeBSD treats that as an error unless short
         * device-to-host control transfers are explicitly accepted. */
        control.ucr_flags = USB_SHORT_XFER_OK;
        control.ucr_request.bmRequestType = 0x81;
        control.ucr_request.bRequest = 6;
        USETW(control.ucr_request.wValue, 0x2200);
        USETW(control.ucr_request.wIndex, interface_number);
        USETW(control.ucr_request.wLength, receive_length);
        read_ok = ioctl(fd, USB_DO_REQUEST, &control) == 0;
        request.ugd_actlen = control.ucr_actlen;
    }
    const int actlen = request.ugd_actlen;
    if (!read_ok || actlen <= 0 || (size_t)actlen > receive_length) {
        /* Two very different failures used to share one silent -1: the console
         * never gave us the descriptor, or it did and we could not read it. A
         * device in this state looks like a dead pad with no explanation. */
        static int noted_unreadable;
        if (noted_unreadable++ < 3)
            log_line("usb hid: iface %u report descriptor unreadable (read_ok=%d actlen=%d errno=%d)",
                     (unsigned)interface_number, read_ok, actlen, errno);
        return -1;
    }
    const int parsed = gc_hid_parse_descriptor(report, (size_t)actlen, layout);
    if (parsed == 0) {
        gc_hid_set_device(layout, vid, pid);
#if GC_AUTOCOMPAT_USB
        unsigned digest_size = 0;
        if (!EVP_Digest(report, (size_t)actlen, layout->descriptor_sha256, &digest_size,
                EVP_sha256(), NULL) || digest_size != sizeof layout->descriptor_sha256)
            memset(layout->descriptor_sha256, 0, sizeof layout->descriptor_sha256);
#endif
    }
#if GC_GH5_USB_DIAGNOSTIC
    if (vid == 0x12ba && pid == 0x0100) {
        static int gh5_descriptor_dumped;
        if (!gh5_descriptor_dumped) {
            gh5_descriptor_dumped = 1;
            log_line("gh5: HID descriptor path=%s vid=%04x pid=%04x iface_index=%d iface=%u report_len=%d read_ok=%d parse=%d fields=%u raw=%u numbered=%d",
                     path, vid, pid, interface_index, (unsigned)interface_number,
                     actlen, read_ok, parsed, (unsigned)layout->count,
                     (unsigned)layout->raw_count, layout->numbered);
            for (int off = 0; off < actlen; off += 16) {
                char line[16 * 3 + 1];
                size_t used = 0;
                for (int j = off; j < actlen && j < off + 16; ++j) {
                    int n = snprintf(line + used, sizeof line - used,
                                     "%s%02x", j == off ? "" : " ", report[j]);
                    if (n < 0 || (size_t)n >= sizeof line - used) break;
                    used += (size_t)n;
                }
                line[used] = '\0';
                log_line("gh5: HID_DESC[%03d..%03d] %s", off,
                         (off + 15 < actlen) ? off + 15 : actlen - 1, line);
            }
        }
    }
#else
    (void)path; (void)vid; (void)pid;
#endif
    /* This path runs on every scan, so say it a few times and not a few
     * hundred: at full rate it rotates vpad.log away within seconds. */
    static int noted_parsed;
    if (noted_parsed++ < 3)
        log_line("usb hid: iface %u descriptor %d bytes parse=%d fields=%u raw=%u numbered=%d",
                 (unsigned)interface_number, actlen, parsed,
                 (unsigned)layout->count, (unsigned)layout->raw_count, layout->numbered);
    return parsed == 0 ? 0 : -1;
}

/* PR #32: cache parsed HID layouts so frequent USB scans do not repeatedly
 * fetch a device's report descriptor and restart device-side setup state. */
#define HID_LAYOUT_CACHE 8
static struct {
    int used;
    char path[32];
    uint16_t vid, pid, bcd_device, report_length;
    int interface_index;
    GcHidLayout layout;
} hid_layout_cache[HID_LAYOUT_CACHE];
static unsigned hid_layout_cache_next;
/* PR32 beb1d93: table synchronization. Device I/O is not performed with this mutex held. */
static pthread_mutex_t hid_layout_cache_lock = PTHREAD_MUTEX_INITIALIZER;
/* Prevent two concurrent full scans from invalidating each other's seen mask. */
static pthread_mutex_t hid_layout_scan_lock = PTHREAD_MUTEX_INITIALIZER;

/* A node can be recycled with identical VID/PID/interface/report length.
 * Forget its descriptor at feed retirement, or after a completed scan finds
 * its path missing. Retain gc_usb_forget_path as a compatibility alias for
 * previously integrated GH5 diagnostics/tests. */
void gc_usb_hid_layout_forget(const char *path)
{
    if (!path || !*path) return;
    pthread_mutex_lock(&hid_layout_cache_lock);
    for (unsigned i = 0; i < HID_LAYOUT_CACHE; ++i)
        if (hid_layout_cache[i].used && !strcmp(hid_layout_cache[i].path, path))
            memset(&hid_layout_cache[i], 0, sizeof hid_layout_cache[i]);
    pthread_mutex_unlock(&hid_layout_cache_lock);
}

void gc_usb_forget_path(const char *path)
{
    gc_usb_hid_layout_forget(path);
}

/* The bitmask marks cache positions still backed by a node in this scan.
 * All nodes are considered, even when the returned device array is full. */
static unsigned hid_layout_cache_mark_seen(const char *path, unsigned seen)
{
    pthread_mutex_lock(&hid_layout_cache_lock);
    for (unsigned i = 0; i < HID_LAYOUT_CACHE; ++i)
        if (hid_layout_cache[i].used && !strcmp(hid_layout_cache[i].path, path))
            seen |= 1u << i;
    pthread_mutex_unlock(&hid_layout_cache_lock);
    return seen;
}

static void hid_layout_cache_drop_unseen(unsigned seen)
{
    pthread_mutex_lock(&hid_layout_cache_lock);
    for (unsigned i = 0; i < HID_LAYOUT_CACHE; ++i)
        if (hid_layout_cache[i].used && !(seen & (1u << i)))
            memset(&hid_layout_cache[i], 0, sizeof hid_layout_cache[i]);
    pthread_mutex_unlock(&hid_layout_cache_lock);
}

static int read_hid_layout_cached(int fd, const char *path, uint16_t vid, uint16_t pid,
                                  uint16_t bcd_device, int interface_index, uint8_t interface_number,
                                  uint16_t report_length, GcHidLayout *layout)
{
    pthread_mutex_lock(&hid_layout_cache_lock);
    for (unsigned i = 0; i < HID_LAYOUT_CACHE; ++i) {
        if (hid_layout_cache[i].used && hid_layout_cache[i].vid == vid &&
            hid_layout_cache[i].pid == pid &&
            hid_layout_cache[i].bcd_device == bcd_device &&
            hid_layout_cache[i].interface_index == interface_index &&
            hid_layout_cache[i].report_length == report_length &&
            !strcmp(hid_layout_cache[i].path, path)) {
            *layout = hid_layout_cache[i].layout;
            pthread_mutex_unlock(&hid_layout_cache_lock);
            return 0;
        }
    }
    pthread_mutex_unlock(&hid_layout_cache_lock);
    if (read_hid_layout(fd, path, vid, pid, interface_index, interface_number,
                        report_length, layout) != 0)
        return -1;
    pthread_mutex_lock(&hid_layout_cache_lock);
    unsigned slot = HID_LAYOUT_CACHE;
    for (unsigned i = 0; i < HID_LAYOUT_CACHE && slot == HID_LAYOUT_CACHE; ++i) {
        if (hid_layout_cache[i].used && !strcmp(hid_layout_cache[i].path, path) &&
            hid_layout_cache[i].interface_index == interface_index)
            slot = i;
    }
    if (slot == HID_LAYOUT_CACHE) slot = hid_layout_cache_next++ % HID_LAYOUT_CACHE;
    hid_layout_cache[slot].used = 1;
    snprintf(hid_layout_cache[slot].path, sizeof hid_layout_cache[slot].path, "%s", path);
    hid_layout_cache[slot].vid = vid;
    hid_layout_cache[slot].pid = pid;
    hid_layout_cache[slot].bcd_device = bcd_device;
    hid_layout_cache[slot].report_length = report_length;
    hid_layout_cache[slot].interface_index = interface_index;
    hid_layout_cache[slot].layout = *layout;
    pthread_mutex_unlock(&hid_layout_cache_lock);
    return 0;
}

static void select_candidate(GcUsbDevice *device, const GcUsbCandidate *candidate)
{
    /* Replace every candidate-owned field together; endpoints and HID layout
     * from an earlier interface must never leak into the selected interface. */
    memset(device->in, 0, sizeof(device->in));
    memset(device->out, 0, sizeof(device->out));
    device->in_count = candidate->in_count;
    device->out_count = candidate->out_count;
    memcpy(device->in, candidate->in, sizeof(candidate->in));
    memcpy(device->out, candidate->out, sizeof(candidate->out));
    device->interface_index = candidate->interface_index;
    device->interface_number = candidate->interface_number;
    device->alternate_setting = candidate->alternate_setting;
    device->subclass = candidate->subclass;
    device->protocol = candidate->protocol;
    device->kind = candidate->kind;
    device->hid = candidate->kind == GC_USB_INTERFACE_HID;
    memset(&device->layout, 0, sizeof(device->layout));
    if (device->hid) device->layout = candidate->layout;
}

int gc_usb_hid_set_idle(int fd, uint8_t interface_number,
                        uint8_t duration_4ms)
{
    struct usb_ctl_request control;
    memset(&control, 0, sizeof(control));
    control.ucr_request.bmRequestType = 0x21; /* host-to-device, class, iface */
    control.ucr_request.bRequest = 0x0a;      /* HID SET_IDLE */
    USETW(control.ucr_request.wValue, (uint16_t)duration_4ms << 8);
    USETW(control.ucr_request.wIndex, interface_number);
    USETW(control.ucr_request.wLength, 0);
    return ioctl(fd, USB_DO_REQUEST, &control);
}

int gc_usb_inspect_matching(const char *path, GcUsbInterfaceKind required_kind,
                            int required_interface_number,
                            GcUsbDevice *device)
{
    if (!path || !device || required_kind < GC_USB_INTERFACE_NONE ||
        required_kind > GC_USB_INTERFACE_GIP ||
        (required_interface_number < -1 || required_interface_number > 255))
        return -1;
    memset(device, 0, sizeof(*device));
    device->interface_index = -1;
    device->interface_number = -1;
    device->alternate_setting = -1;
    int fd = open(path, O_RDWR | O_NONBLOCK);
    if (fd < 0) return -1;
    struct usb_device_descriptor desc;
    if (ioctl(fd, USB_GET_DEVICE_DESC, &desc) != 0) { close(fd); return -1; }
    device->vid = UGETW(desc.idVendor);
    device->pid = UGETW(desc.idProduct);
    const uint16_t bcd_device = UGETW(desc.bcdDevice);
    snprintf(device->path, sizeof(device->path), "%s", path);
#if GC_GH5_USB_DIAGNOSTIC
    if (device->vid == 0x12ba && device->pid == 0x0100 &&
        gh5_trace_key_once(path, device->vid, device->pid, -1))
        log_line("gh5: USB device path=%s VID=%04x PID=%04x", path, device->vid, device->pid);
#endif
    int config = 0;
    if (ioctl(fd, USB_GET_CONFIG, &config) != 0 || config < 0 || config > 255) {
        close(fd); return -1;
    }
    uint8_t data[8192];
    struct usb_gen_descriptor request;
    memset(&request, 0, sizeof(request));
    request.ugd_data = data;
    request.ugd_maxlen = sizeof(data);
    request.ugd_config_index = (uint8_t)config;
    if (ioctl(fd, USB_GET_FULL_DESC, &request) != 0 || request.ugd_actlen > sizeof(data)) {
        close(fd); return -1;
    }
    int index = -1;
    int last_interface = -1;
    for (size_t pos = 0; pos + 2 <= request.ugd_actlen;) {
        const uint8_t *d = data + pos;
        if (d[0] < 2 || d[0] > request.ugd_actlen - pos) { close(fd); return -1; }
        if (d[1] == 4 && d[0] >= 9) {
            if (d[2] != last_interface) { ++index; last_interface = d[2]; }
            GcUsbCandidate candidate;
            memset(&candidate, 0, sizeof(candidate));
            candidate.interface_index = index;
            candidate.interface_number = d[2];
            candidate.alternate_setting = d[3];
#if GC_GH5_USB_DIAGNOSTIC
            const int gh5_trace_iface = device->vid == 0x12ba && device->pid == 0x0100 &&
                gh5_trace_key_once(path, device->vid, device->pid, index);
#endif
            candidate.subclass = d[6];
            candidate.protocol = d[7];

            size_t next = pos + d[0];
            int endpoints_valid = 1;
            uint16_t hid_report_length = 0;
            while (next + 2 <= request.ugd_actlen) {
                const uint8_t *child = data + next;
                if (child[0] < 2 || child[0] > request.ugd_actlen - next) {
                    close(fd); return -1;
                }
                if (child[1] == 4) break;
                if (child[1] == 0x21 && child[0] >= 9) {
                    const unsigned descriptors = child[5];
                    for (unsigned item = 0; item < descriptors; ++item) {
                        const size_t offset = 6u + (size_t)item * 3u;
                        if (offset + 3u > child[0]) break;
                        if (child[offset] == 0x22)
                            hid_report_length = (uint16_t)child[offset + 1] |
                                ((uint16_t)child[offset + 2] << 8);
                    }
                }
                if (child[1] == 5 && child[0] >= 7 && (child[3] & 3u) == 3) {
#if GC_GH5_USB_DIAGNOSTIC
                    if (gh5_trace_iface) {
                        const unsigned mps = ((unsigned)child[4] | ((unsigned)child[5] << 8)) & 0x07ffu;
                        log_line("gh5: endpoint iface=%u addr=%02x attr=%02x max_packet=%u interval=%u",
                                 (unsigned)candidate.interface_number, child[2], child[3], mps, child[6]);
                    }
#endif
                    if (endpoint_add(&candidate, child[2]) != 0) endpoints_valid = 0;
                }
                next += child[0];
            }
            int hid_valid = 0;
            if (d[5] == 3 && d[6] != 1 && d[3] == 0)
                hid_valid = read_hid_layout_cached(fd, path, device->vid, device->pid,
                    bcd_device, index, d[2], hid_report_length, &candidate.layout) == 0;
            candidate.kind = gc_usb_classify_interface(
                d[5], d[6], d[7], d[3], hid_valid);
#if GC_GH5_USB_DIAGNOSTIC
            if (gh5_trace_iface)
                log_line("gh5: interface index=%d number=%u alt=%u class=%02x subclass=%02x protocol=%02x kind=%d hid_valid=%d IN=%u OUT=%u report_desc=%u fields=%u raw=%u numbered=%d",
                         candidate.interface_index, (unsigned)candidate.interface_number,
                         (unsigned)candidate.alternate_setting, d[5], d[6], d[7],
                         (int)candidate.kind, hid_valid, candidate.in_count,
                         candidate.out_count, hid_report_length,
                         (unsigned)candidate.layout.count,
                         (unsigned)candidate.layout.raw_count, candidate.layout.numbered);
#endif
            int eligible = candidate.kind != GC_USB_INTERFACE_NONE &&
                gc_usb_interface_matches(required_kind, candidate.kind) &&
                (required_interface_number < 0 ||
                 candidate.interface_number == required_interface_number);
            /* Ranking applies inside a compatible required set too. In
             * particular HID_RAW accepts both raw and descriptor-validated
             * HID, and must prefer the latter instead of the first interface. */
            int replace = device->kind == GC_USB_INTERFACE_NONE ||
                gc_usb_interface_should_replace(device->kind,
                                                 candidate.kind);
            if (candidate.kind == GC_USB_INTERFACE_HID &&
                device->kind == GC_USB_INTERFACE_HID &&
                gc_usb_hid_layout_score(&candidate.layout) >
                    gc_usb_hid_layout_score(&device->layout))
                replace = 1;
            if (eligible && endpoints_valid && candidate.in_count && replace)
                select_candidate(device, &candidate);
            pos = next;
            continue;
        }
        pos += d[0];
    }
    close(fd);
    return device->interface_index >= 0 && device->in_count ? 0 : -1;
}

int gc_usb_inspect(const char *path, GcUsbDevice *device)
{
    return gc_usb_inspect_matching(path, GC_USB_INTERFACE_NONE, -1, device);
}

/* PR32 beb1d93, adapted to the GH5 diagnostic reader. Walk the full
 * /dev scan even when the caller's return array has no more capacity. */
size_t gc_usb_devices(GcUsbDevice *devices, size_t capacity)
{
    if (!devices && capacity) return 0;
    pthread_mutex_lock(&hid_layout_scan_lock);
    DIR *directory = opendir("/dev");
    if (!directory) {
        pthread_mutex_unlock(&hid_layout_scan_lock);
        return 0; /* Do not invalidate on a failed directory read. */
    }
    size_t count = 0;
    unsigned seen = 0;
    struct dirent *entry;
    while ((entry = readdir(directory))) {
        unsigned bus, address;
        char extra;
        if (sscanf(entry->d_name, "ugen%u.%u%c", &bus, &address, &extra) != 2 || address <= 1)
            continue;
        char path[32];
        int length = snprintf(path, sizeof(path), "/dev/ugen%u.%u", bus, address);
        if (length < 0 || (size_t)length >= sizeof(path)) continue;
        if (count < capacity && gc_usb_inspect(path, &devices[count]) == 0) ++count;
        seen = hid_layout_cache_mark_seen(path, seen);
    }
    closedir(directory);
    hid_layout_cache_drop_unseen(seen);
    pthread_mutex_unlock(&hid_layout_scan_lock);
    return count;
}
