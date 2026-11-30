/*
 * Controller configuration: mgmt_cfg and system_cfg parsing, the staged switch
 * model, the plan derived from it, and the management-path guard.
 *
 * UniFi port numbers 1..UF_NPORTS are used throughout; bit (p - 1) of a port mask is
 * UniFi port p. Hardware numbering is only known to the apply layer.
 */
#ifndef _UF_CFG_H_
#define _UF_CFG_H_

#include "uf_port.h"

#define UF_MAX_VLANS	32
#define UF_NAME_LEN	32
#define UF_CFGVER_LEN	33
#define UF_FWVER_LEN	20	/* reported firmware version, e.g. "2.1.8.971" */
#define UF_UNKNOWN_KEYS	4
#define UF_UNKNOWN_LEN	24
#define UF_ERR_TEXT_LEN	48	/* start of the line that was rejected */

#define UF_VM_UNSET	0
#define UF_VM_UNTAGGED	1
#define UF_VM_TAGGED	2
#define UF_VM_EXCLUDE	3

/* Forced link of a port: 0 = autonegotiate, else a speed and UF_LK_FULL */
#define UF_LK_AUTO	0
#define UF_LK_10	1
#define UF_LK_100	2
#define UF_LK_1000	3
#define UF_LK_FULL	0x80
#define UF_LK_MASK	0x83

/*
 * Spanning tree settings of a port. They share the byte of the forced link
 * in the plan: the flash record of the five-port shape has no room for
 * another byte per port. UF_PS_SET tells that the controller sent them;
 * it does so only when the inform claims them in switch_caps.stp_caps.
 */
#define UF_PS_BPDU_GUARD 0x04	/* a BPDU switches the port off */
#define UF_PS_EDGE	0x08	/* edge port */
#define UF_PS_AUTOEDGE	0x10	/* edge port unless a BPDU arrives */
#define UF_PS_SET	0x20
#define UF_PS_MASK	0x3c

/* Spanning tree as the controller wants it; UNSET when it sent nothing */
#define UF_STP_UNSET	0
#define UF_STP_OFF	1
#define UF_STP_STP	2
#define UF_STP_RSTP	3

#define UF_NTP_LEN	40	/* time server name, NUL terminated */

/* Operation mode of a port */
#define UF_OP_SWITCH	0
#define UF_OP_MIRROR	1	/* monitor port: gets a copy of the traffic of mirror_port */
#define UF_OP_AGGREGATE	2	/* member of a link aggregate; accepted, not applied */

/*
 * Storm control limits, packets per second, for broadcast, multicast and
 * unknown unicast. Kept in 16 bits so the plan still fits its flash record:
 * 0 is off, up to 0x7fff is the rate, and above that bit 15 is set and the
 * low bits are the rate / 64.
 */
#define UF_ST_BCAST	0
#define UF_ST_MCAST	1
#define UF_ST_UCAST	2
#define UF_ST_N		3
#define UF_ST_BIG	0x8000

/* Errors: the whole configuration is rejected and nothing is applied */
#define UF_CE_NONE		0
#define UF_CE_SYNTAX		1	/* switch.* line without '=' or bad key shape */
#define UF_CE_VALUE		2	/* number or keyword out of range */
#define UF_CE_TOO_MANY_VLANS	3
#define UF_CE_VLAN_NO_ID	4
#define UF_CE_DUP_VID		5
#define UF_CE_MGMT_VLAN		6	/* the management VLAN is not one of the VLANs */
#define UF_CE_OPMODE		7	/* port opmode that is not switch, mirror or aggregate */
#define UF_CE_PROTECT_DISABLE	8	/* would disable the uplink */
#define UF_CE_PROTECT_VLAN	9	/* would take the management VLAN off the uplink */
#define UF_CE_UPLINK_UNKNOWN	10
#define UF_CE_MIRROR		11	/* mirror port without a source port, or a second one */
#define UF_CE_ROLLED_BACK	12	/* this configuration cut off the controller before */
#define UF_CE_NET		13	/* address, netmask or gateway that cannot work */

struct uf_mgmt {
	uint8_t has_authkey;
	uint8_t authkey[16];
	uint8_t use_gcm;
	uint8_t has_cfgversion;
	char cfgversion[UF_CFGVER_LEN];
	uint8_t has_inform;
	uint8_t inform_ip[4];
	uint16_t inform_port;
	uint8_t bad;
};

struct uf_svlan {
	uint16_t idx;
	uint16_t vid;
	uint8_t mode;
	uint8_t disabled;
	uint8_t port_mode[UF_NPORTS];
};

struct uf_sport {
	uint16_t pvid;
	uint8_t disabled;
	uint8_t has_name;
	uint8_t poe_off;
	uint8_t autoneg_off;
	uint8_t stp_off;
	uint8_t isolated;
	uint8_t storm_on;	/* stormctrl.status=enabled */
	uint8_t storm_rate;	/* stormctrl.type=rate; the percentage type is not supported */
	uint16_t storm[UF_ST_N];
	uint8_t egress[3];	/* kbit/s, big endian, 0 = no limit */
	uint8_t half;
	uint16_t speed;
	uint8_t stp_bits;	/* UF_PS_* */
	uint8_t opmode;		/* UF_OP_* */
	uint8_t mirror_src;	/* mirror_port: the UniFi port whose traffic is copied */
	char name[UF_NAME_LEN];
};

/* Settings outside the VLAN and port tables, as parsed and as planned */
struct uf_misc {
	uint8_t jumbo;		/* jumbo frames allowed */
	uint8_t stp;		/* UF_STP_* */
	uint8_t stp_prio;	/* bridge priority / 256 */
	uint8_t syslog_on;
	uint8_t syslog_ip[4];
	uint16_t syslog_port;
	char ntp[UF_NTP_LEN];	/* time server, "" = none */
	uint8_t has_tz;
	uint8_t tz_dst;		/* 0 none, 1 EU rule, 2 US rule */
	int16_t tz_min;		/* minutes east of UTC */
};

/*
 * Address of the switch as the controller sets it: netconf.1, route.1 and
 * resolv.nameserver.1 and 2. fixed = 0 is DHCP, and the rest is zero then.
 * A gateway or name server of 0.0.0.0 is none.
 */
struct uf_net {
	uint8_t fixed;
	uint8_t ip[4];
	uint8_t mask[4];
	uint8_t gw[4];
	uint8_t dns[2][4];
};

struct uf_sys {
	uint16_t mgmt_vlan;
	uint8_t nvlans;
	struct uf_svlan v[UF_MAX_VLANS];
	struct uf_sport p[UF_NPORTS];
	struct uf_misc m;
	uint8_t ntp_off;
	uint8_t syslog_has_ip;
	uint8_t n_aggregate;	/* ports the controller put in an aggregate */
	struct uf_net net;	/* fixed is set by uf_plan_build() */
	uint8_t err;
	uint16_t err_line;
	char err_text[UF_ERR_TEXT_LEN];	/* the line err_line, cut to fit */
	uint8_t n_unknown;
	char unknown[UF_UNKNOWN_KEYS][UF_UNKNOWN_LEN];
	uint16_t n_switch;
};

struct uf_plan {
	uint16_t mgmt_vlan;
	uint8_t nv;
	uint16_t vid[UF_MAX_VLANS];
	uf_pmask_t member[UF_MAX_VLANS];
	uf_pmask_t tagged[UF_MAX_VLANS];
	uint16_t pvid[UF_NPORTS];
	uf_pmask_t enable;
	uf_pmask_t has_name;
	char name[UF_NPORTS][UF_NAME_LEN];
#if UF_POE_PORTS
	uf_pmask_t poe_off;	/* PoE switched off by the controller */
#endif
	uint8_t link[UF_NPORTS];	/* UF_LK_* and UF_PS_* */
	uf_pmask_t stp_off;		/* ports kept out of the spanning tree */
	struct uf_misc m;
	uf_pmask_t isolated;		/* ports that only reach ports outside this set */
	uint8_t egress[UF_NPORTS][3];	/* kbit/s, big endian, 0 = no limit */
	uint16_t storm[UF_NPORTS][UF_ST_N];
	/* Port mirroring, one session: UniFi port mirror_dst gets a copy of what
	 * UniFi port mirror_src receives and sends. 0 = no mirroring. */
	uint8_t mirror_dst;
	uint8_t mirror_src;
	struct uf_net net;
};

extern UF_X struct uf_mgmt uf_mgmt;
extern UF_X struct uf_sys uf_sys;
extern UF_X struct uf_plan uf_plan;	/* staged: built from the latest system_cfg */
extern UF_X struct uf_plan uf_live;	/* applied to the switch; nv == 0xff until the first apply */

/* Parses NUL-terminated newline key=value text */
void uf_mgmt_parse(UF_X const char * UF_X s) UF_BANKED;
uint8_t uf_sys_parse(UF_X const char * UF_X s) UF_BANKED;
/* Resolves uf_sys into uf_plan */
uint8_t uf_plan_build(void) UF_BANKED;
/* Factory state for the reported ports: VLAN 1 untagged everywhere, PVID 1, enabled */
void uf_plan_default(void) UF_BANKED;
/* Checks uf_plan keeps UniFi port uplink (1..UF_NPORTS, 0 = unknown) reachable:
 * enabled, and carrying the management VLAN the way uf_live does */
uint8_t uf_plan_protect(UF_X uint8_t uplink) UF_BANKED;

#endif
