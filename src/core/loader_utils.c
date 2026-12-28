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

#include <core/platform.h>
#include <string.h>

#define MAX_RESERVED_REGIONS 16

struct mem_region {
	uintptr_t start;
	uintptr_t end;
};

static struct mem_region reserved_regions[MAX_RESERVED_REGIONS];
static size_t reserved_count = 0;

int region_reserve(uintptr_t start, size_t size){
	if(size == 0) return OK;
	if(start > UINTPTR_MAX - size) return -EOVERFLOW;
	if(reserved_count >= MAX_RESERVED_REGIONS) return -ENOSPC;

	reserved_regions[reserved_count].start = start;
	reserved_regions[reserved_count].end = start + size;
	reserved_count++;
	return OK;
}

void region_release(uintptr_t start, size_t size){
	if(size == 0 || start > UINTPTR_MAX - size) return;

	uintptr_t end = start + size;
	for(size_t i = 0; i < reserved_count; i++){
		if(reserved_regions[i].start == start && reserved_regions[i].end == end){
			reserved_regions[i] = reserved_regions[--reserved_count];
			return;
		}
	}
}

bool region_safe(uintptr_t start, size_t size){
	if(size == 0) return true;
	if(start > UINTPTR_MAX - size) return false;

	uintptr_t end = start + size;
	for(size_t i = 0; i < reserved_count; i++){
		if(start < reserved_regions[i].end && reserved_regions[i].start < end){
			return false;
		}
	}

	return true;
}

bool ranges_overlap(uintptr_t a, size_t asz, uintptr_t b, size_t bsz){
	if(!asz || !bsz) return false;
	if(a > UINTPTR_MAX - asz || b > UINTPTR_MAX - bsz) return true;
	return (a < b + bsz) && (b < a + asz);
}

uintptr_t region_find_free(uintptr_t start, uintptr_t min, size_t size, size_t align){
	if(!align || start < min) return 0;

	for(uintptr_t addr = start; addr >= min; addr -= align){
		if(region_safe(addr, size)){
			return addr;
		}
		if(addr < align) break;
	}

	return 0;
}

int read_at(FILE *file, size_t offset, void *buf, size_t size){
	int err = fseek(file, offset, SEEK_SET);
	if(err < 0) return err;

	err = fread(file, (char*)buf, size);
	if(err < 0) return err;

	return OK;
}

int load_file_segment(FILE *file, size_t offset, void* dest, size_t size){
	char buffer[512];
	int bytes_read = 0;
	size_t total = 0;
	uint8_t *ptr = (uint8_t*)dest;

	if((bytes_read = fseek(file, offset, SEEK_SET)) < 0){
		goto out;
	}

	while((bytes_read = fread(file, buffer, sizeof(buffer))) > 0){
		if(total + bytes_read > size){
			bytes_read = size - total;
		}

		memcpy(ptr + total, buffer, bytes_read);
		total += bytes_read;

		if(total >= size) break;
	}

out:
	return bytes_read < 0 ? bytes_read : (int)total;
}
