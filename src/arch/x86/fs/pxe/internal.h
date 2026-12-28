#ifndef _PXE_INTERNAL_H
#define _PXE_INTERNAL_H

#include <core/fs.h>
#include <core/disk.h>
#include <stdbool.h>

#include <pxe.h>

#define PXE_TFTP_PKT_SIZE 512

struct pxe_super_private {
	uint32_t client_ip;
	uint32_t server_ip;
	uint32_t gateway_ip;
	uint32_t entry_fp;

	uint16_t port;

	bool use_pxenv;
};

struct pxe_file_private {
	struct pxe_super_private *super;
	char     filename[PXE_TFTP_FILENAME_LEN];
	uint8_t *pkt_buf;
	uint16_t pkt_size;
	uint16_t pkt_len;
	uint16_t pkt_pos;
	uint16_t pkt_num;
	uint32_t file_pos;
	bool     opened;
	bool     eof;
};

#endif /* _PXE_INTERNAL_H */