/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <stddef.h>
#include "gc_bt.h"

/* Formats the Toolbox status without exporting Bluetooth addresses or keys. */
int gc_bluetooth_format_status(const GcBtStatus *status, char *response,
                               size_t response_size);

/* Validates and canonicalises "AA:BB:CC:DD:EE:FF" (upper-case, 17 chars)
 * into out[18]. Returns 0 on success. */
int gc_bluetooth_canonical_address(const char *argument, char out[18]);

int gc_bluetooth_parse_preference(const char *argument, unsigned field,
                                  char device[GC_BT_DEVICE_MAX], GcBtPreference *out);
int gc_bluetooth_format_users(char *response, size_t response_size);
