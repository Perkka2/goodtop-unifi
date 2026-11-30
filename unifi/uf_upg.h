/*
 * Firmware upgrade: downloads an image of this firmware over plain HTTP into
 * the staging area, where the boot code finds it at the next restart.
 *
 * The image is never held in RAM. Each piece that arrives goes from the
 * network buffer to flash. Its first two bytes, which are what the boot code
 * looks for, are written last and only when the image is complete, has the
 * checksum of an image and carries the marker of this board and model.
 * Until then a restart finds no image.
 */
#ifndef _UF_UPG_H_
#define _UF_UPG_H_

#include "uf_port.h"

#define UF_UPG_SIZE	0x80000UL	/* an image is 512 KiB, never less */
#define UF_UPG_CRC	0xb001		/* CRC-16 of a whole image */
#define UF_UPG_PATH_MAX	200

#define UF_UE_NONE	0
#define UF_UE_URL	1	/* not http://a.b.c.d[:port]/path */
#define UF_UE_NOT_OURS	2	/* not 512 KiB that start with 00 40: no image of this firmware */
#define UF_UE_FLASH	3	/* no staging area, or a write failed */
#define UF_UE_SHORT	4	/* the connection ended before the image did */
#define UF_UE_CRC	5
#define UF_UE_BOARD	6	/* an image for another board or UniFi model */
#define UF_UE_HTTP	7	/* the server did not answer 200 with a length */
#define UF_UE_CONNECT	8

struct uf_upg {
	uint8_t err;
	uint8_t ip[4];
	uint16_t port;
	uint16_t req_len;	/* length of the request uf_upg_begin() wrote */
	uint8_t open;		/* the header was accepted and the staging area is ours */
	uint32_t got;		/* image bytes taken */
	uint16_t crc;
	uint8_t mark;		/* bytes of the marker matched; all of them once found */
};
extern UF_X struct uf_upg uf_upg;

/* What every image for this board and model contains, NUL terminated */
extern UF_C const char uf_upg_marker[];

/*
 * Takes "http://a.b.c.d[:port]/path" and writes the GET request for it to
 * buf. The URL may be in buf itself, from its fifth byte on. Returns 1 when
 * the URL can be fetched; uf_upg.ip, .port and .req_len are set then.
 */
uint8_t uf_upg_begin(UF_X uint8_t * UF_X buf, UF_X const char * UF_X url) UF_BANKED;
/* Received bytes of the answer, through uf_resp (started without a buffer).
 * Returns the UF_RS_* state; UF_RS_ERROR with uf_upg.err when it is given up */
uint8_t uf_upg_rx(UF_X const uint8_t * UF_X p, UF_X uint16_t n) UF_BANKED;
/* After the answer ended: checks the image and makes it visible to the boot
 * code. Returns 1 when the next restart installs it */
uint8_t uf_upg_finish(void) UF_BANKED;

#endif
