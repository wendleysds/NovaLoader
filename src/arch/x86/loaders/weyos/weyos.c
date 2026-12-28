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

#if LOADER_WEYOS == __y
#include <core/loader.h>
#include <string.h>

#include "weyos.h"

#define PAGE_SIZE 4096
#define SETUP_LOAD_ADDR   0x90000
#define SETUP_MIN_ADDR    0x20000
#define SETUP_REGION_SIZE (64 * 512)
#define INITRD_LOAD_ADDR  0x20000

struct weyos_ctx {
	uintptr_t setup_addr;
	uintptr_t kernel_end;
	uint16_t  code16_start;
};

static struct weyos_ctx weyos_ctx;

extern __no_return __regparm(2) void weyos_16_boot(uint16_t segment, uint16_t entry_point);

static int weyos_probe(FILE *file){
	struct boot_tag_setup header;
	if(read_at(file, 0, &header, sizeof(header))){
		return 1;
	}

	if(header.boot_sig != 0xAA55){
		return 1;
	}

	return 0;
}

static int __optimize("O0") weyos_load(FILE *file, void **out_ctx, char *args[]){
	struct boot_tag_setup header;
	if((errno = read_at(file, 0, &header, sizeof(header)))){
		return errno;
	}

	uint16_t setup_size = header.setup_sectors * 0x200;
	uint32_t start_kernel = (setup_size + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
	uint32_t kernel_size = file->size - start_kernel;

	if((header.syssize * 16) < kernel_size){
		return -EINVAL;
	}

	uintptr_t setup_addr = region_find_free(SETUP_LOAD_ADDR, SETUP_MIN_ADDR, SETUP_REGION_SIZE, PAGE_SIZE);
	if (!setup_addr) {
		return -ENOMEM;
	}

	errno = load_file_segment(file, 0, (void*)setup_addr, setup_size);
	if(errno < 0){
		return errno;
	}

	memset(
		(void*)(setup_addr + (header.setup_sectors + 1) * 512),
		0x0,
		(64 - (header.setup_sectors + 1)) * 512
	);

	errno = load_file_segment(file, start_kernel, (void*)header.pref_address, kernel_size);
	if(errno < 0){
		return errno;
	}

	weyos_ctx.setup_addr = setup_addr;
	weyos_ctx.kernel_end = ALIGN_UP((uintptr_t)header.pref_address + (header.syssize * 16), PAGE_SIZE);
	weyos_ctx.code16_start = header.code16_start;

	*out_ctx = &weyos_ctx;

	return SUCCESS;
}

static int __optimize("O0") weyos_load_initrd(void *ctx, FILE *file, char *args[]){
	struct weyos_ctx *wctx = (struct weyos_ctx*)ctx;
	struct boot_tag_setup* header = (void*)wctx->setup_addr;

	uintptr_t initrd_addr = INITRD_LOAD_ADDR;
	if (!region_safe(initrd_addr, file->size) ||
		ranges_overlap(initrd_addr, file->size, wctx->setup_addr, SETUP_REGION_SIZE) ||
		(initrd_addr < 0xA0000 && initrd_addr + file->size > 0xA0000)) {
		initrd_addr = wctx->kernel_end;
		if (!region_safe(initrd_addr, file->size)) {
			return -ENOMEM;
		}
	}

	errno = load_file_segment(file, 0, (void*)initrd_addr, file->size);
	if(errno < 0){
		return errno;
	}

	header->ramdisk_ptr = initrd_addr;
	header->ramdisk_size = file->size;
	
	memcpy((void*)wctx->setup_addr, header, sizeof(struct boot_tag_setup));

	return SUCCESS;
}

static void weyos_boot(void *ctx){
	struct weyos_ctx *wctx = (struct weyos_ctx*)ctx;
	weyos_16_boot(wctx->setup_addr >> 4, wctx->code16_start);
	__builtin_unreachable();
}

static struct loader_ops weyos_ops = {
	.probe = weyos_probe,
	.load = weyos_load,
	.load_initrd = weyos_load_initrd,
	.boot = weyos_boot,
};

REGISTER_LOADER(weyos, "weyos", &weyos_ops);

#endif