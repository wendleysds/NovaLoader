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

#ifndef _BIOS_REGS_H
#define _BIOS_REGS_H

#include <def/attributes.h>
#include <stdint.h>

#define SEG(ptr) (uint16_t)(((uint32_t)(ptr) >> 4) & 0xFFFF)
#define OFF(ptr) (uint16_t)((uint32_t)(ptr) & 0xF)
#define FAR_PTR(seg, off) ((void*)(((uint32_t)(seg) << 4) + (off)))

struct biosregs {
	union {
		struct {
			uint32_t edi;
			uint32_t esi;
			uint32_t ebp;
			uint32_t _esp;
			uint32_t ebx;
			uint32_t edx;
			uint32_t ecx;
			uint32_t eax;
			uint32_t _fsgs;
			uint32_t _dses;
			uint32_t eflags;
		};
		struct {
			uint16_t di, hdi;
			uint16_t si, hsi;
			uint16_t bp, hbp;
			uint16_t _sp, _hsp;
			uint16_t bx, hbx;
			uint16_t dx, hdx;
			uint16_t cx, hcx;
			uint16_t ax, hax;
			uint16_t gs, fs;
			uint16_t es, ds;
			uint16_t flags, hflags;
		};
		struct {
			uint8_t dil, dih, edi2, edi3;
			uint8_t sil, sih, esi2, esi3;
			uint8_t bpl, bph, ebp2, ebp3;
			uint8_t _spl, _sph, _esp2, _esp3;
			uint8_t bl, bh, ebx2, ebx3;
			uint8_t dl, dh, edx2, edx3;
			uint8_t cl, ch, ecx2, ecx3;
			uint8_t al, ah, eax2, eax3;
		};
	};
} __packed;

static inline uint16_t ds(void){
	uint16_t seg;
	asm("movw %%ds,%0" : "=rm" (seg));
	return seg;
}

static inline uint16_t fs(void){
	uint16_t seg;
	asm volatile("movw %%fs,%0" : "=rm" (seg));
	return seg;
}

static inline uint16_t gs(void){
	uint16_t seg;
	asm volatile("movw %%gs,%0" : "=rm" (seg));
	return seg;
}

static void set_fs(uint16_t fs){
	asm volatile("movw %%fs, %0" : "=r" (fs));
}

static void set_gs(uint16_t gs){
	asm volatile("movw %%gs, %0" : "=r" (gs));
}

static uint32_t rdfs32(uint32_t address){
	uint32_t value;
	asm volatile("movl %%fs:(%1), %0" : "=r" (value) : "r" (address));
	return value;
}

static void wrfs32(uint32_t value, uint32_t address){
	asm volatile("movl %0, %%fs:(%1)" : : "r" (value), "r" (address));
}

static uint32_t rdgs32(uint32_t address){
	uint32_t value;
	asm volatile("movl %%gs:(%1), %0" : "=r" (value) : "r" (address));
	return value;
}

void __regparm(3) intcall(uint8_t int_no, const struct biosregs *ireg, struct biosregs *oreg);
void initregs(struct biosregs *reg);

#endif
