; SPDX-License-Identifier: MIT
;
; NovaLoader - Lightweight, modular, and configurable x86 bootloader for BIOS/MBR
;
; Copyright (c) 2026 Wendley Santos
;
; This file is part of NovaLoader.
; See the LICENSE file in the project root for license information.

#if LOADER_LINUX == __y
[BITS 16]

section .text
global linux_16_boot

linux_16_boot:
	cli

	mov fs, ax
	mov gs, ax
	mov ds, ax
	mov es, ax

	mov ss, ax
	mov sp, 0xFFFE

	xor si, si

	push ax
	push dx

	retf

#endif