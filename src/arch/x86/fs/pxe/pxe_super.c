#include <core/disk.h>
#include <core/fs.h>
#include <core/loader.h>
#include <stdlib.h>
#include <string.h>
#include <def/errno.h>

#include "internal.h"
#include <biosregs.h>
#include <pxe.h>

#define MAX_PXE_REGIONS 8

struct pxe_segdesc {
	uint16_t sel;
	uint32_t addr;
	uint16_t size;
} __packed;

static struct pxe_super_private *pxe_active = NULL;
static struct {
	uintptr_t start;
	size_t size;
} pxe_regions[MAX_PXE_REGIONS];
static uint8_t pxe_region_cnt = 0;

static void pxe_reserve_one(uintptr_t start, size_t size) {
	if (!size || pxe_region_cnt >= MAX_PXE_REGIONS) {
		return;
	}
	if (region_reserve(start, size) == OK) {
		pxe_regions[pxe_region_cnt].start = start;
		pxe_regions[pxe_region_cnt].size = size;
		pxe_region_cnt++;
	}
}

static void pxe_reserve_bang(const struct pxe_bang *bang) {
	uint8_t cnt = bang->seg_desc_cnt;
	if (cnt > 7) cnt = 7;

	const struct pxe_segdesc *descs = (const struct pxe_segdesc *)bang->seg_descs;
	for (uint8_t i = 0; i < cnt; i++) {
		pxe_reserve_one((uintptr_t)descs[i].addr, descs[i].size);
	}
}

static void pxe_reserve_pxenv(const struct pxenv_plus *pxenv) {
	pxe_reserve_one((uintptr_t)pxenv->stack_seg << 4, pxenv->stack_size);
	pxe_reserve_one((uintptr_t)pxenv->bc_code_seg << 4, pxenv->bc_code_size);
	pxe_reserve_one((uintptr_t)pxenv->bc_data_seg << 4, pxenv->bc_data_size);
	pxe_reserve_one((uintptr_t)pxenv->undi_code_seg << 4, pxenv->undi_code_size);
	pxe_reserve_one((uintptr_t)pxenv->undi_data_seg << 4, pxenv->undi_data_size);
}

static void pxe_release_regions(void) {
	while (pxe_region_cnt > 0) {
		pxe_region_cnt--;
		region_release(pxe_regions[pxe_region_cnt].start, pxe_regions[pxe_region_cnt].size);
	}
}

static int pxe_api_call(const struct pxe_super_private *priv, uint16_t opcode, void *param) {
	uint16_t r = priv->use_pxenv
		? pxenv_call(priv->entry_fp, opcode, param)
		: pxecall(priv->entry_fp, opcode, param);

	return (r || *(uint16_t *)param) ? -EIO : OK;
}

static uint32_t segoff_to_u32(pxe_segoff_t fp) {
	return ((uint32_t)fp.seg << 16) | fp.off;
}

static bool pxe_checksum_ok(const void *ptr, uint8_t len) {
	if (len == 0) {
		return false;
	}

	const uint8_t *bytes = (const uint8_t *)ptr;
	uint8_t sum = 0;
	for (uint8_t i = 0; i < len; i++) {
		sum += bytes[i];
	}
	return sum == 0;
}

static bool pxe_bang_valid(const struct pxe_bang *ptr) {
	if (!ptr) {
		return false;
	}
	if (memcmp(ptr->signature, "!PXE", 4) != 0) {
		return false;
	}
	if (ptr->length < sizeof(struct pxe_bang)) {
		return false;
	}
	return pxe_checksum_ok(ptr, ptr->length);
}

static bool pxenv_valid(const struct pxenv_plus *ptr) {
	if (!ptr) {
		return false;
	}
	if (memcmp(ptr->signature, "PXENV+", 6) != 0) {
		return false;
	}
	if (ptr->length < sizeof(struct pxenv_plus)) {
		return false;
	}
	return pxe_checksum_ok(ptr, ptr->length);
}

static const struct pxe_bootph *pxe_fetch_cached_pkt(const struct pxe_super_private *priv, uint16_t packet_type) {
	struct pxenv_get_cached_info req;
	memset(&req, 0, sizeof(req));
	req.packet_type = packet_type;

	if (pxe_api_call(priv, PXENV_GET_CACHED_INFO, &req) != OK || req.status != PXENV_STATUS_SUCCESS) {
		return NULL;
	}

	const struct pxe_bootph *pkt = (const struct pxe_bootph *)FAR_PTR(req.buffer.seg, req.buffer.off);
	if (!pkt || req.buffer_size < sizeof(struct pxe_bootph)) {
		return NULL;
	}

	return pkt;
}

static int pxe_get_cached_info(struct pxe_super_private *priv) {
	bool got_any = false;

	const struct pxe_bootph *pkt = pxe_fetch_cached_pkt(priv, PXENV_PACKET_TYPE_DHCP_ACK);
	if (pkt) {
		got_any = true;
		priv->client_ip = pkt->yip;
		priv->server_ip = pkt->sip;
		priv->gateway_ip = pkt->gip;
	}

	/* In ProxyDHCP setups, CACHED_REPLY carries the boot/TFTP server IP.
	 * Copy fields immediately since some PXE ROMs reuse the same buffer. */
	pkt = pxe_fetch_cached_pkt(priv, PXENV_PACKET_TYPE_CACHED_REPLY);
	if (pkt) {
		got_any = true;
		if (!priv->client_ip && pkt->yip) {
			priv->client_ip = pkt->yip;
		}
		if (pkt->sip) {
			priv->server_ip = pkt->sip;
			priv->gateway_ip = pkt->gip;
		}
	}

	if (!got_any) {
		return -EIO;
	}

	priv->port = PXE_TFTP_DEFAULT_PORT;

	if (!priv->server_ip) {
		return -ENODEV;
	}

	return OK;
}

static int pxe_init(struct pxe_super_private *priv) {
	memset(priv, 0, sizeof(*priv));

	struct pxe_bang *bang = (struct pxe_bang *)FAR_PTR(pxe_info.pxe_bang.seg, pxe_info.pxe_bang.off);
	struct pxenv_plus *pxenv = (struct pxenv_plus *)FAR_PTR(pxe_info.pxenv_plus.seg, pxe_info.pxenv_plus.off);

	if (pxe_bang_valid(bang)) {
		priv->entry_fp = segoff_to_u32(bang->entry_point_sp);
		priv->use_pxenv = false;
		pxe_reserve_bang(bang);
	} else if (pxenv_valid(pxenv)) {
		if (pxenv->version >= 0x0201) {
			struct pxe_bang *alt = (struct pxe_bang *)FAR_PTR(pxenv->pxe_ptr.seg, pxenv->pxe_ptr.off);
			if (pxe_bang_valid(alt)) {
				priv->entry_fp = segoff_to_u32(alt->entry_point_sp);
				priv->use_pxenv = false;
				pxe_reserve_bang(alt);
				goto get_info;
			}
		}
		priv->entry_fp = segoff_to_u32(pxenv->rm_entry);
		priv->use_pxenv = true;
		pxe_reserve_pxenv(pxenv);
	} else {
		return -ENODEV;
	}

get_info:
	if (!priv->entry_fp) {
		pxe_release_regions();
		return -ENODEV;
	}

	/* Protect top of conventional memory (EBDA / PXE resident area) */
	uint32_t low_mem_end = (uint32_t)(*(volatile uint16_t *)0x0413) * 1024U;
	if (low_mem_end > 0 && low_mem_end < 0xA0000U) {
		region_reserve(low_mem_end, 0xA0000U - low_mem_end);
	}

	int res = pxe_get_cached_info(priv);
	if (res < 0) {
		pxe_release_regions();
	}
	return res;
}

static int pxe_tftp_close_raw(const struct pxe_super_private *s) {
	struct pxenv_tftp_close req = {0};
	return pxe_api_call(s, PXENV_TFTP_CLOSE, &req);
}

static int pxe_tftp_open_stream(struct pxe_file_private *fpriv, size_t *out_size) {
	struct pxe_super_private *s = fpriv->super;
	struct pxenv_tftp_open req = {0};

	req.server_ip = s->server_ip;
	req.gateway_ip = s->gateway_ip;
	strncpy((char *)req.filename, fpriv->filename, PXE_TFTP_FILENAME_LEN - 1);

	if (out_size) {
		struct pxenv_tftp_get_fsize fsz = {0};
		fsz.server_ip = s->server_ip;
		fsz.gateway_ip = s->gateway_ip;
		strncpy((char *)fsz.filename, fpriv->filename, PXE_TFTP_FILENAME_LEN - 1);
		if (!pxe_api_call(s, PXENV_TFTP_GET_FSIZE, &fsz)) {
			*out_size = (size_t)fsz.file_size;
		} else if (fsz.status == PXENV_STATUS_TFTP_FILE_NOT_FOUND) {
			return -ENOENT;
		} else {
			*out_size = 0;
		}
	}

	req.tftp_port = s->port;
	req.packet_size = PXE_TFTP_PKT_SIZE;
	if (pxe_api_call(s, PXENV_TFTP_OPEN, &req)) {
		return (req.status == PXENV_STATUS_TFTP_FILE_NOT_FOUND) ? -ENOENT : -EIO;
	}

	fpriv->pkt_size = (req.packet_size && req.packet_size <= PXE_TFTP_PKT_SIZE)
		? req.packet_size
		: PXE_TFTP_PKT_SIZE;
	fpriv->pkt_len = 0;
	fpriv->pkt_pos = 0;
	fpriv->pkt_num = 0;
	fpriv->file_pos = 0;
	fpriv->opened = true;
	fpriv->eof = false;

	return OK;
}

static FILE *pxe_open(fs_super_t *fs, const char *path) {
	if (!fs || !fs->private || !path) return ERR_PTR(-EINVAL);
	while (*path == '/') path++;
	if (!*path) return ERR_PTR(-EINVAL);
	if (strlen(path) >= PXE_TFTP_FILENAME_LEN) return ERR_PTR(-ENAMETOOLONG);

	FILE *f = malloc(sizeof(FILE) + sizeof(struct pxe_file_private) + PXE_TFTP_PKT_SIZE);
	if (!f) return ERR_PTR(-ENOMEM);

	struct pxe_file_private *fp = (void *)(f + 1);
	fp->super = fs->private;
	fp->pkt_buf = (uint8_t *)(fp + 1);
	strncpy(fp->filename, path, PXE_TFTP_FILENAME_LEN - 1);

	int res = pxe_tftp_open_stream(fp, &f->size);
	if (res < 0) {
		free(f);
		return ERR_PTR(res);
	}

	f->private = fp;
	return f;
}

static int pxe_list(fs_super_t *fs, const char *path) {
	(void)fs; (void)path;
	return -ENOTSUP;
}

static int pxe_read(FILE *f, char *buf, size_t size) {
	if (!f || !f->private || !buf) return -EINVAL;
	struct pxe_file_private *fp = f->private;
	if (!fp->opened) return -EBADF;

	size_t total = 0;
	while (total < size && !fp->eof) {
		if (fp->pkt_pos >= fp->pkt_len) {
			struct pxenv_tftp_read req = {
				.buffer_size = fp->pkt_size,
				.buffer = { .off = OFF(fp->pkt_buf), .seg = SEG(fp->pkt_buf) }
			};
			if (pxe_api_call(fp->super, PXENV_TFTP_READ, &req))
				return total ? (int)total : -EIO;

			fp->pkt_num = req.packet_number;
			fp->pkt_len = req.buffer_size;
			fp->pkt_pos = 0;
			if (req.buffer_size < fp->pkt_size) fp->eof = true;
			if (!req.buffer_size) break;
		}

		size_t chunk = fp->pkt_len - fp->pkt_pos;
		if (chunk > size - total) chunk = size - total;
		memcpy(buf + total, fp->pkt_buf + fp->pkt_pos, chunk);
		fp->pkt_pos += (uint16_t)chunk;
		fp->file_pos += (uint32_t)chunk;
		total += chunk;
	}
	return (int)total;
}

static int pxe_seek(FILE *file, int offset, int origin) {
	if (!file || !file->private) {
		return -EINVAL;
	}

	struct pxe_file_private *fpriv = (struct pxe_file_private *)file->private;
	if (!fpriv->opened) {
		return -EBADF;
	}

	int64_t target;
	switch (origin) {
	case SEEK_SET:
		target = (int64_t)offset;
		break;
	case SEEK_CUR:
		target = (int64_t)fpriv->file_pos + offset;
		break;
	case SEEK_END:
		if (file->size == 0) {
			return -ENOTSUP;
		}
		target = (int64_t)file->size + offset;
		break;
	default:
		return -EINVAL;
	}

	if (target < 0) {
		return -EINVAL;
	}
	if ((uint32_t)target == fpriv->file_pos) {
		return (int)fpriv->file_pos;
	}

	if ((uint32_t)target < fpriv->file_pos) {
		pxe_tftp_close_raw(fpriv->super);
		fpriv->opened = false;

		int res = pxe_tftp_open_stream(fpriv, NULL);
		if (res < 0) {
			return res;
		}
	}

	uint8_t discard[64];
	while (fpriv->file_pos < (uint32_t)target) {
		size_t step = (size_t)((uint32_t)target - fpriv->file_pos);
		if (step > sizeof(discard)) {
			step = sizeof(discard);
		}
		int r = pxe_read(file, (char *)discard, step);
		if (r <= 0) {
			return r < 0 ? r : (int)fpriv->file_pos;
		}
	}

	return (int)fpriv->file_pos;
}

static int pxe_close(FILE *f ) {
	if (!f || !f->private) return -EINVAL;

	struct pxe_file_private *fp = f->private;
	int res = fp->opened ? pxe_tftp_close_raw(fp->super) : OK;
	f->private = NULL;

	return res;
}

static void pxe_shutdown(void) {
	if (!pxe_active) {
		return;
	}

	struct pxenv_unload_stack req = {0};
	pxe_tftp_close_raw(pxe_active);
	pxe_api_call(pxe_active, PXENV_UNLOAD_STACK, &req);

	pxe_release_regions();
	pxe_active = NULL;
}

static fs_super_t *pxe_probe(struct block_device *dev) {
	if (strcmp(dev->name, "pxe")) return ERR_PTR(-ENODEV);

	fs_super_t *s = malloc(sizeof(*s) + sizeof(struct pxe_super_private));
	if (!s) return ERR_PTR(-ENOMEM);

	struct pxe_super_private *p = (void *)(s + 1);
	int res = pxe_init(p);
	if (res < 0) {
		free(s);
		return ERR_PTR(res);
	}

	pxe_active = p;
	atexit(pxe_shutdown);

	s->private = p;
	return s;
}

#if PXE_SUPPORT == __y
	REGISTER_FS_DRIVER(PXE, pxe_probe, pxe_open, pxe_list, pxe_read, pxe_seek, pxe_close);
#endif
