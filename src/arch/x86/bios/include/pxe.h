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

#ifndef _PXE_H
#define _PXE_H

#include <def/attributes.h>
#include <stdint.h>

/* Return codes placed in AX by PXE / PXENV+ API calls */
#define PXENV_EXIT_SUCCESS  0x0000
#define PXENV_EXIT_FAILURE  0x0001

/* Common Status values (PXE 2.1 spec) */
#define PXENV_STATUS_SUCCESS                0x0000
#define PXENV_STATUS_FAILURE                0x0001
#define PXENV_STATUS_BAD_FUNC               0x0002
#define PXENV_STATUS_UNSUPPORTED            0x0003
#define PXENV_STATUS_KEEP_UNDI              0x0004
#define PXENV_STATUS_KEEP_ALL               0x0005
#define PXENV_STATUS_OUT_OF_RESOURCES       0x0006
#define PXENV_STATUS_TFTP_CANNOT_ARP_ADDR   0x0030
#define PXENV_STATUS_TFTP_OPEN_TIMEOUT      0x0032
#define PXENV_STATUS_TFTP_UNKNOWN_OPCODE    0x0033
#define PXENV_STATUS_TFTP_READ_TIMEOUT      0x0035
#define PXENV_STATUS_TFTP_ERROR_OPCODE      0x0036
#define PXENV_STATUS_TFTP_CANNOT_OPEN_CONN  0x0038
#define PXENV_STATUS_TFTP_CANNOT_READ_CONN  0x0039
#define PXENV_STATUS_TFTP_TOO_MANY_PACKAGES 0x003A
#define PXENV_STATUS_TFTP_FILE_NOT_FOUND    0x003B
#define PXENV_STATUS_TFTP_ACCESS_VIOLATION  0x003C
#define PXENV_STATUS_TFTP_NO_MCAST_ADDRESS  0x003D
#define PXENV_STATUS_TFTP_NO_FILESIZE       0x003E
#define PXENV_STATUS_TFTP_INVALID_PACKET_SZ 0x003F

/* PXE API opcodes */
#define PXENV_TFTP_OPEN        0x0020
#define PXENV_TFTP_CLOSE       0x0021
#define PXENV_TFTP_READ        0x0022
#define PXENV_TFTP_READ_FILE   0x0023
#define PXENV_TFTP_GET_FSIZE   0x0025

#define PXENV_UNLOAD_STACK     0x0070
#define PXENV_GET_CACHED_INFO  0x0071

/* Packet types for PXENV_GET_CACHED_INFO */
#define PXENV_PACKET_TYPE_DHCP_DISCOVER  1
#define PXENV_PACKET_TYPE_DHCP_ACK       2
#define PXENV_PACKET_TYPE_CACHED_REPLY   3

#define PXE_TFTP_FILENAME_LEN  128
#define PXE_TFTP_DEFAULT_PORT  0x4500  /* port 69 in network byte order */

/* Real-mode far pointer (off16:seg16) */
typedef struct {
	uint16_t off;
	uint16_t seg;
} __packed pxe_segoff_t;

typedef uint32_t pxe_ip_t;

/* Legacy PXENV+ structure ("PXENV+") */
struct pxenv_plus {
	uint8_t      signature[6];  /* "PXENV+" */
	uint16_t     version;       /* MSB = major, LSB = minor */
	uint8_t      length;        /* structure length in bytes */
	uint8_t      checksum;      /* byte sum mod 256 == 0 */
	pxe_segoff_t rm_entry;      /* real-mode entry point */
	uint32_t     pm_offset;
	uint16_t     pm_selector;
	uint16_t     stack_seg;
	uint16_t     stack_size;
	uint16_t     bc_code_seg;
	uint16_t     bc_code_size;
	uint16_t     bc_data_seg;
	uint16_t     bc_data_size;
	uint16_t     undi_data_seg;
	uint16_t     undi_data_size;
	uint16_t     undi_code_seg;
	uint16_t     undi_code_size;
	pxe_segoff_t pxe_ptr;       /* pointer to !PXE structure (v2.1+) */
} __packed;

/* PXE 2.1 !PXE structure ("!PXE") */
struct pxe_bang {
	uint8_t      signature[4];  /* "!PXE" */
	uint8_t      length;        /* structure length in bytes */
	uint8_t      checksum;      /* byte sum mod 256 == 0 */
	uint8_t      rev;
	uint8_t      reserved;
	pxe_segoff_t undi_rom_id;
	pxe_segoff_t base_rom_id;
	pxe_segoff_t entry_point_sp;
	pxe_segoff_t entry_point_esp;
	pxe_segoff_t status_callout;
	uint8_t      seg_desc_cnt;
	uint16_t     first_selector;
	uint8_t      seg_descs[7 * 8];
} __packed;

/* BOOTP / DHCP packet header returned by PXENV_GET_CACHED_INFO */
struct pxe_bootph {
	uint8_t  opcode;
	uint8_t  hardware;
	uint8_t  hardlen;
	uint8_t  gatehops;
	uint32_t ident;
	uint16_t seconds;
	uint16_t flags;
	pxe_ip_t cip;            /* Client IP (ciaddr) */
	pxe_ip_t yip;            /* Your IP (yiaddr) */
	pxe_ip_t sip;            /* Server IP (siaddr) */
	pxe_ip_t gip;            /* Gateway IP (giaddr) */
	uint8_t  caddr[16];      /* Client hardware address */
	uint8_t  sname[64];      /* Server host name */
	uint8_t  bootfile[128];  /* Boot file name */
	uint8_t  options[0];
} __packed;

/* PXENV_GET_CACHED_INFO (0x0071) */
struct pxenv_get_cached_info {
	uint16_t     status;
	uint16_t     packet_type;
	uint16_t     buffer_size;
	pxe_segoff_t buffer;
	uint16_t     buffer_limit;
} __packed;

/* PXENV_TFTP_OPEN (0x0020) */
struct pxenv_tftp_open {
	uint16_t status;
	pxe_ip_t server_ip;
	pxe_ip_t gateway_ip;
	uint8_t  filename[PXE_TFTP_FILENAME_LEN];
	uint16_t tftp_port;      /* network byte order */
	uint16_t packet_size;    /* negotiated packet size */
} __packed;

/* PXENV_TFTP_CLOSE (0x0021) */
struct pxenv_tftp_close {
	uint16_t status;
} __packed;

/* PXENV_TFTP_READ (0x0022) */
struct pxenv_tftp_read {
	uint16_t     status;
	uint16_t     packet_number;
	uint16_t     buffer_size;
	pxe_segoff_t buffer;
} __packed;

/* PXENV_TFTP_READ_FILE (0x0023) */
struct pxenv_tftp_read_file {
	uint16_t status;
	uint8_t  filename[PXE_TFTP_FILENAME_LEN];
	uint32_t buffer_size;
	uint32_t buffer;         /* flat 32-bit physical address */
	pxe_ip_t server_ip;
	pxe_ip_t gateway_ip;
	pxe_ip_t mcast_ip;
	uint16_t client_port;    /* network byte order */
	uint16_t server_port;    /* network byte order */
	uint16_t open_timeout;
	uint16_t reopen_delay;
} __packed;

/* PXENV_TFTP_GET_FSIZE (0x0025) */
struct pxenv_tftp_get_fsize {
	uint16_t status;
	pxe_ip_t server_ip;
	pxe_ip_t gateway_ip;
	uint8_t  filename[PXE_TFTP_FILENAME_LEN];
	uint32_t file_size;
} __packed;

/* PXENV_UNLOAD_STACK (0x0070) */
struct pxenv_unload_stack {
	uint16_t status;
	uint8_t  reserved[10];
} __packed;

/* Saved by stage2.asm at boot when PXE_SUPPORT == __y */
struct pxe_boot_info {
	pxe_segoff_t pxe_bang;
	pxe_segoff_t pxenv_plus;
} __packed;

extern struct pxe_boot_info pxe_info;

/*
 * Invoke the !PXE 16-bit real-mode API (EntryPointSP).
 * entry_fp: far pointer (off16:seg16) to !PXE->entry_point_sp
 * opcode:   PXENV_* opcode
 * param:    pointer to parameter struct (in current DS)
 * returns:  PXENV_EXIT_SUCCESS (0) or PXENV_EXIT_FAILURE (1)
 */
uint16_t __regparm(3) pxecall(uint32_t entry_fp, uint16_t opcode, void *param);

/*
 * Invoke the legacy PXENV+ 16-bit real-mode API (rm_entry).
 * entry_fp: far pointer (off16:seg16) to PXENV+->rm_entry
 * opcode:   PXENV_* opcode
 * param:    pointer to parameter struct (in current DS)
 * returns:  PXENV_EXIT_SUCCESS (0) or PXENV_EXIT_FAILURE (1)
 */
uint16_t __regparm(3) pxenv_call(uint32_t entry_fp, uint16_t opcode, void *param);

#endif
