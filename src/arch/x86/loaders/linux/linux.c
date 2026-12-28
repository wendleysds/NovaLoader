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

#if LOADER_LINUX == __y
#include <core/loader.h>
#include <string.h>

#include "linux.h"

#define PAGE_SIZE         4096
#define SETUP_LOAD_ADDR   0x90000
#define SETUP_MIN_ADDR    0x20000
#define SETUP_REGION_SIZE 0x9000  /* 32 KiB setup/heap + 4 KiB cmdline */
#define CMDLINE_OFFSET    0x8000
#define INITRD_LOAD_ADDR  0x400000

#define SETUP_VERSION 0x206
#define SETUP_HDR     0x53726448 // HdrS

struct linux_ctx {
	uintptr_t setup_addr;
	uintptr_t kernel_end;
};

static struct linux_ctx linux_ctx;

extern __no_return __regparm(2) void linux_16_boot(uint16_t segment, uint16_t entry_point);

static int linux_probe(FILE *file){
	struct setup_header header;
	if(read_at(file, 0x1F1, &header, sizeof(header))){
		return 1;
	}

	if(header.boot_flag != 0xAA55 || header.header != SETUP_HDR ||
		header.version < 0x0202 || header.version < SETUP_VERSION){
		return 1;
	}

	return 0;
}

static int __optimize("O0") linux_load(FILE *file, void **out_ctx, char *args[]){
	struct setup_header header;
	if((errno = read_at(file, 0x1F1, &header, sizeof(header)))){
		return errno;
	}

	if (header.version < 0x0202) {
		return -ENOTSUP;
	}

	size_t setup_sects = header.setup_sects ? header.setup_sects : 4;
	size_t setup_size = (setup_sects + 1) * 512;
	size_t kernel_size = file->size - setup_size;

	uintptr_t setup_addr = region_find_free(SETUP_LOAD_ADDR, SETUP_MIN_ADDR, SETUP_REGION_SIZE, PAGE_SIZE);
	if (!setup_addr) {
		return -ENOMEM;
	}

	uintptr_t kernel_load_addr = (header.loadflags & 0x01) ? 0x100000 : 0x10000;
	if (!region_safe(kernel_load_addr, kernel_size)) {
		return -ENOMEM;
	}

	errno = load_file_segment(file, 0, (char*)setup_addr, setup_size);
	if(errno < 0) return errno;

	errno = load_file_segment(file, setup_size, (char*)kernel_load_addr, kernel_size);
	if(errno < 0) return errno;

	uintptr_t cmdline_addr = setup_addr + CMDLINE_OFFSET;
	char *cmdline_buf = (char*)cmdline_addr;
	cmdline_buf[0] = '\0';

	if (args) {
		for (int i = 0; args[i] != NULL; i++) {
			if (i > 0) strcat(cmdline_buf, " ");
			strcat(cmdline_buf, args[i]);
		}
	}

	size_t cmdline_len = strlen(cmdline_buf);
	if (cmdline_len > 0) {
		header.cmd_line_ptr = (uint32_t)cmdline_addr;
		header.cmdline_size = cmdline_len + 1;
	}

	// the loader_id is reserved but we don't care right?
	header.loadflags |= 0x80; // CAN_USE_HEAP
	header.type_of_loader = 0xE0;   // Nibble
	header.ext_loader_type = 0xCF; // CaFe
	header.ext_loader_ver = 0x01;  // 1

	header.heap_end_ptr = 0x8000;
	header.hardware_subarch = X86_SUBARCH_PC;

	memcpy((char*)setup_addr + 0x1F1, &header, sizeof(struct setup_header));

	linux_ctx.setup_addr = setup_addr;
	linux_ctx.kernel_end = ALIGN_UP(kernel_load_addr + kernel_size, PAGE_SIZE);

	*out_ctx = &linux_ctx;
	return 0;
}

static __optimize("O0") int linux_load_initrd(void *ctx, FILE *file, char *args[]){
	struct linux_ctx *lctx = (struct linux_ctx*)ctx;
	struct setup_header *header = (struct setup_header*)(lctx->setup_addr + 0x1F1);

	uintptr_t initrd_addr = INITRD_LOAD_ADDR;
	if (!region_safe(initrd_addr, file->size) ||
		ranges_overlap(initrd_addr, file->size, 0x100000, lctx->kernel_end > 0x100000 ? lctx->kernel_end - 0x100000 : 0)) {
		initrd_addr = lctx->kernel_end;
		if (!region_safe(initrd_addr, file->size)) {
			return -ENOMEM;
		}
	}

	errno = load_file_segment(file, 0, (char*)initrd_addr, file->size);
	if(errno < 0) return errno;

	header->ramdisk_image = initrd_addr;
	header->ramdisk_size = file->size;

	return 0;
}

static void linux_boot(void *ctx){
	struct linux_ctx *lctx = (struct linux_ctx*)ctx;
	linux_16_boot(lctx->setup_addr >> 4, 0x0200);
	__builtin_unreachable();
}

static struct loader_ops linux_ops = {
	.probe = linux_probe,
	.load = linux_load,
	.load_initrd = linux_load_initrd,
	.boot = linux_boot,
};

REGISTER_LOADER(linux, "linux", &linux_ops);

#endif
