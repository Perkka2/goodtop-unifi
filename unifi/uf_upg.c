/*
 * Firmware download into the staging area
 */
#include "uf_upg.h"
#include "uf_http.h"
#include "uf_hw.h"
#include "uf_ident.h"

#ifdef __SDCC
#pragma codeseg BANK3
#pragma constseg BANK3
#endif

UF_X struct uf_upg uf_upg;

/* The first byte is in no other place of the marker: the search below
 * depends on that */
UF_C const char uf_upg_marker[] = "\x7f" "uf-image " UNIFI_MODEL " " UNIFI_BOARD "\n";

/* CRC-16 with the polynomial 0xa001, four bits at a time */
static UF_C const uint16_t crc_tab[16] = {
	0x0000, 0xcc01, 0xd801, 0x1400, 0xf001, 0x3c00, 0x2800, 0xe401,
	0xa001, 0x6c00, 0x7800, 0xb401, 0x5000, 0x9c01, 0x8801, 0x4400
};

static UF_X const char * UF_X u_p;
static UF_X uint16_t u_v, u_n, u_i;
static UF_X uint8_t u_c, u_k;
static UF_X uint8_t u_dig[5];

static void put(UF_X uint8_t * UF_X buf, UF_C const char * UF_X s)
{
	while (*s)
		buf[u_n++] = (uint8_t)*s++;
}

static void put_dec(UF_X uint8_t * UF_X buf, UF_X uint16_t v)
{
	u_k = 0;
	do {
		u_dig[u_k++] = (uint8_t)('0' + v % 10);
		v /= 10;
	} while (v);
	while (u_k)
		buf[u_n++] = u_dig[--u_k];
}

/* Digits at u_p, at most max; 0xffff when there are none or too many */
static uint16_t number(UF_X uint16_t max)
{
	if (*u_p < '0' || *u_p > '9')
		return 0xffff;
	u_v = 0;
	while (*u_p >= '0' && *u_p <= '9') {
		if (u_v > 6552)
			return 0xffff;
		u_v = (u_v << 3) + (u_v << 1) + (uint8_t)(*u_p++ - '0');
		if (u_v > max)
			return 0xffff;
	}
	return u_v;
}

uint8_t uf_upg_begin(UF_X uint8_t * UF_X buf, UF_X const char * UF_X url) UF_BANKED
{
	uf_memset((UF_X uint8_t *)&uf_upg, 0, sizeof(uf_upg));
	uf_upg.err = UF_UE_URL;
	u_p = url;
	if (u_p[0] != 'h' || u_p[1] != 't' || u_p[2] != 't' || u_p[3] != 'p' || u_p[4] != ':' || u_p[5] != '/' || u_p[6] != '/')
		return 0;
	u_p += 7;
	for (u_i = 0; u_i < 4; u_i++) {
		if (number(255) == 0xffff)
			return 0;
		uf_upg.ip[u_i] = (uint8_t)u_v;
		if (u_i < 3 && *u_p++ != '.')
			return 0;
	}
	uf_upg.port = 80;
	if (*u_p == ':') {
		u_p++;
		if (number(65534) == 0xffff || !u_v)
			return 0;
		uf_upg.port = u_v;
	}
	if (*u_p != '/')
		return 0;
	/* The path moves to the front of the buffer it may be in: forward, to
	 * a place before its own, so no byte is read after it was overwritten */
	u_n = 0;
	put(buf, "GET ");
	for (u_i = 0; u_p[u_i]; u_i++) {
		u_c = (uint8_t)u_p[u_i];
		if (u_i >= UF_UPG_PATH_MAX || u_c <= ' ' || u_c >= 0x7f)
			return 0;
		buf[u_n++] = u_c;
	}
	put(buf, " HTTP/1.1\r\nHost: ");
	for (u_i = 0; u_i < 4; u_i++) {
		if (u_i)
			put(buf, ".");
		put_dec(buf, uf_upg.ip[u_i]);
	}
	put(buf, ":");
	put_dec(buf, uf_upg.port);
	put(buf, "\r\nConnection: close\r\n\r\n");
	uf_upg.req_len = u_n;
	uf_upg.err = UF_UE_NONE;
	return 1;
}

static UF_X const uint8_t * UF_X d_p;
static UF_X const uint8_t * UF_X s_p;
static UF_X uint16_t d_n;

/* Checksum and marker search over the d_n bytes at d_p */
static void scan(void)
{
	s_p = d_p;
	for (u_i = 0; u_i < d_n; u_i++) {
		u_c = *s_p++;
		u_v = uf_upg.crc ^ u_c;
		u_v = (u_v >> 4) ^ crc_tab[u_v & 15];
		uf_upg.crc = (u_v >> 4) ^ crc_tab[u_v & 15];
		if (!uf_upg_marker[uf_upg.mark])
			continue;	/* found */
		if (u_c == (uint8_t)uf_upg_marker[uf_upg.mark])
			uf_upg.mark++;
		else
			uf_upg.mark = u_c == (uint8_t)uf_upg_marker[0];
	}
}

/* Body bytes d_p/d_n of the image */
static void take(void)
{
	/* The two bytes the boot code looks for are checked, not written */
	while (d_n && uf_upg.got < 2) {
		if (*d_p != (uf_upg.got ? 0x40 : 0x00)) {
			uf_upg.err = UF_UE_NOT_OURS;
			return;
		}
		if (!uf_upg.got && !uh_fw_open()) {
			uf_upg.err = UF_UE_FLASH;
			return;
		}
		u_n = d_n;
		d_n = 1;
		scan();
		d_n = u_n - 1;
		d_p++;
		uf_upg.got++;
	}
	if (uf_upg.got >= 2)
		uf_upg.open = 1;
	if (!d_n)
		return;
	if (d_n > UF_UPG_SIZE - uf_upg.got) {
		uf_upg.err = UF_UE_NOT_OURS;
		return;
	}
	scan();
	if (!uh_fw_write(uf_upg.got, d_p, d_n)) {
		uf_upg.err = UF_UE_FLASH;
		return;
	}
	uf_upg.got += d_n;
}

uint8_t uf_upg_rx(UF_X const uint8_t * UF_X p, UF_X uint16_t n) UF_BANKED
{
	u_k = uf_resp_feed(p, n);
	if (uf_upg.err)
		return UF_RS_ERROR;
	if (u_k == UF_RS_ERROR) {
		uf_upg.err = UF_UE_HTTP;
		return UF_RS_ERROR;
	}
	if (u_k < UF_RS_BODY)
		return u_k;
	if (uf_resp.status != 200 || !uf_resp.has_clen)
		uf_upg.err = UF_UE_HTTP;
	else if (uf_resp.clen != UF_UPG_SIZE)
		uf_upg.err = UF_UE_NOT_OURS;
	if (!uf_upg.err && uf_resp.chunk_n) {
		d_p = uf_resp.chunk;
		d_n = uf_resp.chunk_n;
		take();
	}
	return uf_upg.err ? UF_RS_ERROR : u_k;
}

uint8_t uf_upg_finish(void) UF_BANKED
{
	if (uf_upg.err)
		return 0;
	if (!uf_upg.open || uf_upg.got != UF_UPG_SIZE)
		uf_upg.err = UF_UE_SHORT;
	else if (uf_upg.crc != UF_UPG_CRC)
		uf_upg.err = UF_UE_CRC;
	else if (uf_upg_marker[uf_upg.mark])
		uf_upg.err = UF_UE_BOARD;
	else if (!uh_fw_commit())
		uf_upg.err = UF_UE_FLASH;
	if (uf_upg.err)
		return 0;
	return 1;
}
