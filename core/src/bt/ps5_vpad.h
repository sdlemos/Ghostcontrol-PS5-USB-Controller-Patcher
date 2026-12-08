/* Each connected Bluetooth pad becomes a virtual DualSense on the console,
 * bound to the main user (the one in the foreground, who ran the jailbreak).
 *
 * The PS5 path:
 *
 *   0. The process gets system-service credentials (checked, read back).
 *   1. libSceMbus is loaded before any scePad call (libScePad imports it).
 *   2. scePadVirtualDeviceAddDevice({32, user 1, ...}, DualSense) creates an
 *      MBus device. Its return value is a status, not a handle.
 *   3. The kernel log announces the device:
 *        SCE_MBUS_EVENT_DEVICE_ADDED [DeviceId:0x...][type:1][subType:22]...
 *   4. sceMbusBindDeviceWithUserId(DeviceId, user) gives it to the user.
 *   5. scePadVirtualDeviceInsertData(DeviceId & 0xffffffff, &ScePadData)
 *      feeds it.
 *
 * Only a device identified without doubt is ever bound, fed or deleted:
 * one DEVICE_ADDED line, and only one, between our AddDevice and a few
 * seconds later. Anything else is logged and left alone.
 */
#ifndef PH_PS5_VPAD_H
#define PH_PS5_VPAD_H

#include "pad.h"
#include "vpad_connection_report.h"

/* Raises this process's credentials (checked), loads MBus and libScePad.
 * Returns 0 if any step fails; virtual pads then stay off. */
int  vpad_init(void);

/* Asks for a virtual pad for `slot`. It is created and identified by
 * vpad_poll() without blocking the caller; vpad_live() says when it is. */
int  vpad_add(int slot);
int  vpad_add_preferred(int slot, uint32_t user_id);

/* Read-only connection milestones. The generation ties them to one source. */
void vpad_connection_track(int slot, uint64_t generation);
VpadConnectionCheck vpad_connection_check(int slot, uint64_t generation);
/* -1 untested, 0 connected, positive errno on failure. */
int vpad_startup_tcp_error(void);

typedef struct {
    uint32_t buttons;
    int32_t result;
    uint64_t sent_ms;
    uint8_t axes[6];
    int valid;
} VpadTraceInput;

void vpad_trace_select(int slot, uint64_t generation);
VpadTraceInput vpad_trace_input(int slot, uint64_t generation);
/* True when the slot cannot safely be retried in this process. */
int  vpad_add_is_quarantined(int slot);
void vpad_poll(long now);
/* Removes every identified pad and lets an in-flight identification finish
 * long enough to delete the device it discovers. Safe before vpad_init. */
void vpad_shutdown(void);
const char *vpad_release_blocker(void);
int vpad_shutdown_checked(void);
int  vpad_live(int slot);
/* Resident-loop query: this slot has no owned or unresolved virtual device. */
int  vpad_slot_unused(int slot);
/* Safe retry only if the request failed before scePadVirtualDeviceAddDevice. */
int  vpad_retryable(int slot);

/* Optional PR34 game-vibration readback. Compiled only with explicit
 * RUMBLE_READBACK=1; the normal GH5 builds leave this off. */
#if defined(GC_VPAD_RUMBLE_READBACK) && GC_VPAD_RUMBLE_READBACK
int  vpad_rumble(int slot, uint8_t *strong, uint8_t *weak);
#endif
/* Returns 1 when the report was accepted, or 0 when it could not be sent. */
int  vpad_update(int slot, const pad_state *st);
void vpad_remove(int slot);

/* The user's own DualSense, read only. Returns 0 if it cannot be read;
 * vpad_physical_error() then says why (a libScePad error, or 0xFFFF0001 not
 * ready, 0xFFFF0002 no pad connected, 0xFFFF0003 the system has the input, 0xFFFF0004
 * nobody is signed in; 0x809B0081 the user chosen is not signed in). */
int     vpad_read_physical(uint32_t *buttons);
int32_t vpad_physical_error(void);
void    vpad_close_physical(void);      /* closes the physical pad opened here, if any */

/* Gives the process its original credentials back, and raises them again.
 * They are raised for virtual pads and put back, if the Bluetooth controller
 * turns out not to answer while they are raised. Both check what they did. */
int  vpad_creds_restore(void);
int  vpad_creds_raise(void);

void notify(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Which signed-in user gets the pads (see ps5_vpad.c); `want` is NULL, "other"
 * or a hexadecimal user id. -1 if nobody is signed in. */
int32_t vpad_choose_user(const int32_t login[4], int32_t init, int32_t fore, const char *want);

#endif
