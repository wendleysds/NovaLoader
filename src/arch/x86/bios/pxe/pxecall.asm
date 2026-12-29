; SPDX-License-Identifier: MIT
;
; NovaLoader - Lightweight, modular, and configurable x86 bootloader for BIOS/MBR
;
; Copyright (c) 2026 Wendley Santos
;
; This file is part of NovaLoader.
; See the LICENSE file in the project root for license information.

[BITS 16]

section .text

global pxecall
global pxenv_call

; uint16_t __regparm(3) pxecall(uint32_t entry_fp, uint16_t opcode, void *param);
;   eax = entry_fp (off16:seg16) -> !PXE->entry_point_sp
;   dx  = opcode (PXENV_*)
;   cx  = param offset (in DS)
;   ret = ax (PXENV_EXIT_SUCCESS / PXENV_EXIT_FAILURE)
pxecall:
	pushfd
	push word ds
	push word es
	push word fs
	push word gs
	push ebx
	push esi
	push edi
	push ebp

	push eax              ; store far pointer (off16:seg16) on stack
	mov bp, sp

	cld
	push word ds          ; arg3: param segment
	push word cx          ; arg2: param offset
	push word dx          ; arg1: opcode
	call far [ss:bp]
	add sp, 10            ; 6 (args) + 4 (entry_fp)

	; Re-establish C environment invariants
	cld
	movzx esp, sp

	pop ebp
	pop edi
	pop esi
	pop ebx
	pop word gs
	pop word fs
	pop word es
	pop word ds
	popfd

	o32 ret

; uint16_t __regparm(3) pxenv_call(uint32_t entry_fp, uint16_t opcode, void *param);
;   eax = entry_fp (off16:seg16) -> PXENV+->rm_entry
;   dx  = opcode (PXENV_*)
;   cx  = param offset (in DS)
;   ret = ax (PXENV_EXIT_SUCCESS / PXENV_EXIT_FAILURE)
pxenv_call:
	pushfd
	push word ds
	push word es
	push word fs
	push word gs
	push ebx
	push esi
	push edi
	push ebp

	push eax              ; store far pointer (off16:seg16) on stack
	mov bp, sp

	cld
	mov ax, ds
	mov es, ax            ; ES:DI = param struct
	mov di, cx
	mov bx, dx            ; BX = opcode
	call far [ss:bp]
	add sp, 4             ; entry_fp

	; Re-establish C environment invariants
	cld
	movzx esp, sp

	pop ebp
	pop edi
	pop esi
	pop ebx
	pop word gs
	pop word fs
	pop word es
	pop word ds
	popfd

	o32 ret
