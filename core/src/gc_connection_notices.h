/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

/* Owned by the resident service. PS5 notification calls run off its input loop. */
int gc_connection_notices_start(int tcp_error);
int gc_connection_notices_stop(void);
void gc_connection_notices_tick(uint64_t now_ms);
