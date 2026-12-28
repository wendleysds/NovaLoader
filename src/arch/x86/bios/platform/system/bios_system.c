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

#include <core/interpreter.h>
#include <core/loader.h>
#include <biosregs.h>
#include <string.h>

#include "../internal.h"

#define PXE_DRVNUM 0xFF

extern const uint16_t boot_drvnum;

struct e820_entry {
	uint64_t base_addr;
	uint64_t length;
	uint32_t type;
} __packed;

typedef void (*e820_iter_cb)(const struct e820_entry *entry);

static void __no_return _exit(void) {
	asm volatile("int $0x18\n1: hlt\njmp 1b");
	__builtin_unreachable();
}

static struct block_device* bdev_alloc(int drv, int part) {
	struct block_device* dev = malloc(sizeof(struct block_device));
	if (!dev) return NULL;

	INIT_LIST_HEAD(&dev->partitions);
	INIT_LIST_HEAD(&dev->list);

	char *p = dev->name;

#if PXE_SUPPORT == __y
	if(drv != PXE_DRVNUM){
		*p++ = (drv & 0x80) ? 'h' : 'f';
		*p++ = 'd';
		*p++ = 'a' + (drv & 0x7F);
	}
	else{
		*p++ = 'p';
		*p++ = 'x';
		*p++ = 'e';
	}
#else
	*p++ = (drv & 0x80) ? 'h' : 'f';
	*p++ = 'd';
	*p++ = 'a' + (drv & 0x7F);
#endif

	if (part) {
		dec(part, p);
	}

	if (drv == boot_drvnum && (part == DEFAULT_CONFIG_SCRIPT_PARTITION || part == 0)) {
		set_var("root", dev->name);
	}

	return dev;
}

static int _bios_e820_iterate(e820_iter_cb cb) {
	struct e820_entry entry;
	struct biosregs ireg, oreg;

	oreg.ebx = 0;
	do {
		initregs(&ireg);
		ireg.ax  = 0xe820;
		ireg.cx  = sizeof(entry);
		ireg.edx = 0x534d4150; /* 'SMAP' */
		ireg.ebx = oreg.ebx;
		ireg.di  = (size_t)&entry;

		intcall(0x15, &ireg, &oreg);

		if ((oreg.eflags & 1) || oreg.eax != 0x534d4150)
			return -1;

		cb(&entry);
	} while (oreg.ebx != 0);

	return 0;
}

static void _reserve_memory(const struct e820_entry *entry){
	if(entry->type != 1 && entry->base_addr < MiB(16)){
		region_reserve(entry->base_addr, entry->length);
	}
}

static int _init_disks(struct list_head *table_head) {
	uint8_t sec0[512];

	for (int i = 0x80; i <= 0x8F; i++) {
		if (bios_disk_exists(i) <= 0) continue;

		struct block_device* dev = bdev_alloc(i, 0);
		if (!dev) return -ENOMEM;

		if (bios_init_disk(i, dev) || disk_read(dev, 0, sec0, 1)) {
			if (dev->private) free(dev->private);
			free(dev);
			continue;
		}

		list_add_tail(&dev->list, table_head);

		struct MBRPartitionEntry* mbrs = (void*)(sec0 + 0x1BE);
		for (int j = 0; j < 4; j++) {
			if (!mbrs[j].totalSectors) continue;

			struct block_device* part_dev = bdev_alloc(i, j + 1);
			if (part_dev) {
				part_dev->private = dev->private;
				part_dev->start_lba = mbrs[j].lbaFirstSector;
				part_dev->total_lba = mbrs[j].totalSectors;
				list_add_tail(&part_dev->partitions, &dev->partitions);
				list_add_tail(&part_dev->list, table_head);
			}
		}
	}

#if PXE_SUPPORT == __y
	if(boot_drvnum == PXE_DRVNUM){
		struct block_device* dev =  bdev_alloc(PXE_DRVNUM, 0);
		if (!dev) return -ENOMEM;
		
		list_add_tail(&dev->list, table_head);
	}
#endif

	return SUCCESS;
}

static int bios_system_init(){
	_bios_e820_iterate(_reserve_memory);

	return SUCCESS;
}

const struct platform_system bios_platform_system = {
	.init = bios_system_init,
	.disks_init = _init_disks,
	.exit = _exit,
};
