; SPDX-License-Identifier: MIT
;
; NovaLoader - Lightweight, modular, and configurable x86 bootloader for BIOS/MBR
;
; Copyright (c) 2026 Wendley Santos
;
; This file is part of NovaLoader.
; See the LICENSE file in the project root for license information.

[BITS 16]

global _start

global boot_drvnum
global pxe_info

extern main

extern __binary_size
extern __bss_start
extern __bss_end

section .text.start

abs_offset      equ (0x8000 - 0x7C00)
pxe_info_abs    equ (pxe_info - abs_offset)
boot_drvnum_abs equ (boot_drvnum - abs_offset)

_start:

#if PXE_SUPPORT == __y
	cli

	; boot_data -> 12 B
	;  u32 !PXE
	;  u32 PXENV+
	;  u16 drvNum

	mov bp, sp
	mov eax, [bp + 4]

	xor cx, cx
	mov ds, cx

	mov [pxe_info_abs], eax
	mov word [pxe_info_abs + 4], bx
	mov word [pxe_info_abs + 6], es

	mov word [boot_drvnum_abs], 0xFF ; spec dont initialize DL on PXE boot

	mov ax, 0x0000
	mov ss, ax
	mov es, ax
	mov fs, ax
	mov gs, ax

	; relocate from 0x7C00 to 0x8000 (backwards due to overlap)
	mov cx, __binary_size
	mov si, 0x7C00 - 1
	add si, cx
	mov di, 0x8000 - 1
	add di, cx
	std
	rep movsb
	cld

	jmp 0x0000:.relocated
.relocated:

#else
	mov word [boot_drvnum], dx
#endif

	mov sp, 0x8000
	mov bp, sp

.enter_unreal:
	cli
	push ds
	push es
	push fs
	push gs

	lgdt [gdt_descriptor]

	mov eax, cr0
	or al, 1
	mov cr0, eax
	jmp 0x08:.l1

.l1:
	mov bx, 0x10
	mov ds, bx
	mov es, bx
	mov fs, bx
	mov gs, bx

	and al, 0xFE
	mov cr0, eax
	jmp 0x00:.l2

.l2:
	pop gs
	pop fs
	pop es
	pop ds
	sti

.clear_bss:
	cld
	xor eax, eax
	mov di, __bss_start
	mov cx, __bss_end
	sub cx, di
	add cx, 3
	shr cx, 2
	rep stosd

	call main
	jmp $

section .data

pxe_info:
	dd 0  ; !pxe   (off16:seg16)
	dd 0  ; pxenv+ (off16:seg16)

boot_drvnum: dw 0

section .rodata

gdt_descriptor:
dw gdt_end - gdt - 1
dd gdt

gdt:        dd 0,0
codedesc:   db 0xff, 0xff, 0, 0, 0, 10011010b, 00000000b, 0
flatdesc:   db 0xff, 0xff, 0, 0, 0, 10010010b, 11001111b, 0
gdt_end: