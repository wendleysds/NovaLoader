/*
 * SPDX-License-Identifier: MIT
 *
 * NovaLoader - Lightweight, modular, and configurable x86 bootloader for BIOS/MBR
 *
 * Copyright (c) 2026 Wendley Santos
 *
 * This file is part of NovaLoader.
 * See the LICENSE file in the project root for license information.
 */

#include <stdlib.h>
#include <stdint.h>
#include <def/errno.h>

#define ATEXIT_MAX 4

static atexit_fn_t handlers[ATEXIT_MAX];
static uint8_t count = 0;

int atexit(atexit_fn_t fn) {
	if (!fn || count >= ATEXIT_MAX) {
		return -ENOMEM;
	}
	handlers[count++] = fn;
	return OK;
}

void run_atexit(void) {
	while (count > 0) {
		handlers[--count]();
	}
}