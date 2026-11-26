/*
 * Portability shims for the UniFi agent.
 *
 * The protocol, crypto and parser modules build both with SDCC for the
 * RTL837x 8051 and with a host compiler for the unit tests. On SDCC every
 * parameter and local lives in XDATA: small-model SDCC would otherwise put
 * them in internal RAM, which the base firmware already uses up.
 */
#ifndef _UF_PORT_H_
#define _UF_PORT_H_

#include <stdint.h>
#include <stdbool.h>

#ifdef __SDCC
#define UF_X		__xdata
#define UF_C		__code
#define UF_BANKED	__banked
#else
#define UF_X
#define UF_C
#define UF_BANKED
#endif

/*
 * Port shape reported to the controller. UniFi port numbers are 1..UF_NPORTS;
 * the default is the five copper ports of the USW-Flex-2.5G-5.
 *
 * UF_SHAPE_FLEX8 is the USW-Flex-2.5G-8 (USWED36/USWED37): ports 1-8 are
 * 2.5G copper, port 9 is a 10G RJ45 and port 10 the 10G SFP+. On an 8 + 1 SFP+
 * board port 9 has no hardware behind it and is reported down for good, and
 * front-panel port 9 (the SFP+) is UniFi port 10. UF_SHAPE_POE marks ports
 * 1-8 as PoE ports; the PoE hardware itself is not controlled.
 */
#ifdef UF_SHAPE_FLEX8
#define UF_NPORTS	10
#define UF_PORT_DUMMY	9
#define UF_PORT_SFP	10
#ifdef UF_SHAPE_POE
#define UF_POE_PORTS	8
#endif
#endif

#ifndef UF_NPORTS
#define UF_NPORTS	5
#endif
#ifndef UF_PORT_DUMMY
#define UF_PORT_DUMMY	0	/* UniFi port without hardware, 0 = none */
#endif
#ifndef UF_PORT_SFP
#define UF_PORT_SFP	0	/* UniFi port that is an SFP+ cage, 0 = none reported */
#endif
#ifndef UF_POE_PORTS
#define UF_POE_PORTS	0	/* UniFi ports 1..UF_POE_PORTS are reported as PoE */
#endif

/* Port mask: bit (p - 1) is UniFi port p */
#if UF_NPORTS <= 8
typedef uint8_t uf_pmask_t;
#elif UF_NPORTS <= 16
typedef uint16_t uf_pmask_t;
#else
#error "UF_NPORTS above 16 is not supported"
#endif
#define UF_PBIT(i)	((uf_pmask_t)((uint16_t)1 << (i)))
#define UF_PALL		((uf_pmask_t)(((uint16_t)1 << UF_NPORTS) - 1))

void uf_memcpy(UF_X uint8_t * UF_X dst, UF_X const uint8_t * UF_X src, UF_X uint16_t len) UF_BANKED;
void uf_memset(UF_X uint8_t * UF_X dst, UF_X uint8_t v, UF_X uint16_t len) UF_BANKED;
uint8_t uf_memeq_ct(UF_X const uint8_t * UF_X a, UF_X const uint8_t * UF_X b, UF_X uint8_t len) UF_BANKED;

#endif
