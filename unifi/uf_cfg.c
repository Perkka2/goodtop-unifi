/*
 * mgmt_cfg / system_cfg parsing and switch plan for the UniFi agent.
 *
 * Observed system_cfg (UCG Ultra, Network 10.6.106):
 *   switch.managementvlan=1
 *   switch.vlan.<V>.id=<vid>  .mode=untagged|tagged  .status=enabled
 *   switch.vlan.<V>.port.<P>.mode=untagged|tagged|exclude
 *   switch.port.<P>.name=..  .opmode=switch  .pvid=<vid>  .status=disabled
 *   switch.port.<P>.opmode=mirror  .mirror_port=<source port>
 *   switch.port.<P>.opmode=aggregate  .lag=<group>   (on every member)
 *   switch.port.<P>.poe=auto|shutdown  (PoE models; Network 10.6.109)
 *   switch.port.<P>.autoneg=disabled  .speed=10|100|1000  .duplex=enabled|disabled
 *   switch.jumboframes=enabled|disabled
 *   switch.stp.version=rstp|stp|disabled  .priority=<n*4096>
 *   switch.port.<P>.stp.port_mode=enabled|disabled
 *     (both only when the inform has UF_CAP_STP in switch_caps.feature_caps)
 *   switch.port.<P>.stp.bpdu_guard=enabled|disabled
 *   switch.port.<P>.stp.edge=auto|enabled|disabled
 *     (both only when the inform has them in switch_caps.stp_caps)
 *   switch.port.<P>.isolation=enabled                      (UF_CAP_ISOLATION)
 *   switch.port.<P>.egress_rate_limit_kbps=<64..9999999>   (UF_CAP_EGRESS)
 *   switch.port.<P>.stormctrl.status=enabled  .type=rate|level
 *     .bcast=<pps>  .mcast=<pps>  .ucast=<pps>             (UF_CAP_STORM)
 *   syslog.remote.ip=<a.b.c.d>  .port=<n>  .status=enabled
 *   ntpclient.1.server=<name>  .status=enabled
 *   system.timezone=<POSIX TZ, e.g. CET-1CEST,M3.5.0,M10.5.0/3>
 *   netconf.1.ip=<a.b.c.d>  .netmask=<a.b.c.d>   (0.0.0.0 and no netmask: DHCP)
 *   route.1.gateway=<a.b.c.d>
 *   resolv.nameserver.1.ip=<a.b.c.d>  resolv.nameserver.2.ip=<a.b.c.d>
 *     (a static address is set per device; the name servers have
 *      .status=disabled in place of .ip when there are none)
 * (status is only sent for a disabled port; Network 10.6.109)
 * A VLAN's mode is the membership of every port without a port override.
 */
#include "uf_cfg.h"

#ifdef __SDCC
/* BANK5, where the rest of the agent is, is full */
#pragma codeseg BANK4
#pragma constseg BANK4
#endif

UF_X struct uf_mgmt uf_mgmt;
UF_X struct uf_sys uf_sys;
UF_X struct uf_plan uf_plan;
UF_X struct uf_plan uf_live;

/* Current line: key is [ks, ke), value is [vs, ve); cur walks the key */
static UF_X const char * UF_X ks;
static UF_X const char * UF_X ke;
static UF_X const char * UF_X vs;
static UF_X const char * UF_X ve;
static UF_X const char * UF_X cur;

/* Splits the line starting at s; returns the start of the next line, or 0 at the end */
static UF_X const char *next_line(UF_X const char * UF_X s)
{
	UF_X const char * UF_X p = s;

	ks = s;
	ke = vs = 0;
	while (*p && *p != '\n') {
		if (!ke && *p == '=') {
			ke = p;
			vs = p + 1;
		}
		p++;
	}
	ve = p;
	if (ve > s && ve[-1] == '\r')
		ve--;
	if (!ke)
		ke = ve;
	cur = ks;
	return *p ? p + 1 : 0;
}

static uint8_t eat(UF_C const char * UF_X pfx)
{
	UF_X const char * UF_X p = cur;

	while (*pfx) {
		if (p >= ke || *p != *pfx)
			return 0;
		p++;
		pfx++;
	}
	cur = p;
	return 1;
}

static uint8_t key_rest_is(UF_C const char * UF_X s)
{
	return eat(s) && cur == ke;
}

static uint8_t val_is(UF_C const char * UF_X s)
{
	UF_X const char * UF_X p = vs;

	while (*s) {
		if (p >= ve || *p != *s)
			return 0;
		p++;
		s++;
	}
	return p == ve;
}

/* Decimal from p up to end, at most 65534; 0xffff when empty or bad */
static UF_X uint16_t d_v;

static uint16_t dec(UF_X const char * UF_X p, UF_X const char * UF_X end)
{
	if (p >= end || end - p > 5)
		return 0xffff;
	d_v = 0;
	while (p < end) {
		if (*p < '0' || *p > '9' || d_v > 6553 || (d_v == 6553 && *p > '4'))
			return 0xffff;
		d_v = (d_v << 3) + (d_v << 1) + (uint8_t)(*p++ - '0');
	}
	return d_v;
}

/* Index in the key: digits from cur to the next '.', cur left after the '.' */
static uint16_t key_index(void)
{
	UF_X const char * UF_X p = cur;
	UF_X uint16_t v;

	while (p < ke && *p != '.')
		p++;
	if (p >= ke)
		return 0xffff;
	v = dec(cur, p);
	cur = p + 1;
	return v;
}

static uint8_t hexnib(UF_X char c)
{
	if (c >= '0' && c <= '9')
		return (uint8_t)(c - '0');
	if (c >= 'a' && c <= 'f')
		return (uint8_t)(c - 'a' + 10);
	if (c >= 'A' && c <= 'F')
		return (uint8_t)(c - 'A' + 10);
	return 0xff;
}

/* "http://a.b.c.d[:port]/..." into uf_mgmt.inform_ip/port */
static void parse_inform_url(void)
{
	UF_X const char * UF_X p = vs;
	UF_X const char * UF_X q;
	UF_X uint8_t i;
	UF_X uint16_t v;

	if (ve - p < 8 || p[0] != 'h' || p[1] != 't' || p[2] != 't' || p[3] != 'p' || p[4] != ':' || p[5] != '/' || p[6] != '/')
		return;
	p += 7;
	for (i = 0; i < 4; i++) {
		q = p;
		while (q < ve && *q >= '0' && *q <= '9')
			q++;
		v = dec(p, q);
		if (v > 255)
			return;
		uf_mgmt.inform_ip[i] = (uint8_t)v;
		if (i < 3) {
			if (q >= ve || *q != '.')
				return;
			q++;
		}
		p = q;
	}
	uf_mgmt.inform_port = 80;
	if (p < ve && *p == ':') {
		q = ++p;
		while (q < ve && *q >= '0' && *q <= '9')
			q++;
		v = dec(p, q);
		if (!v || v == 0xffff)
			return;
		uf_mgmt.inform_port = v;
		p = q;
	}
	if (p < ve && *p != '/')
		return;
	uf_mgmt.has_inform = 1;
}

void uf_mgmt_parse(UF_X const char * UF_X s) UF_BANKED
{
	UF_X uint8_t i, hi, lo;
	UF_X uint16_t n;

	uf_memset((UF_X uint8_t *)&uf_mgmt, 0, sizeof(uf_mgmt));
	while (s) {
		s = next_line(s);
		if (!vs)
			continue;
		if (key_rest_is("authkey")) {
			if (ve - vs != 32) {
				uf_mgmt.bad = 1;
				continue;
			}
			for (i = 0; i < 16; i++) {
				hi = hexnib(vs[i << 1]);
				lo = hexnib(vs[(i << 1) + 1]);
				if (hi > 15 || lo > 15) {
					uf_mgmt.bad = 1;
					break;
				}
				uf_mgmt.authkey[i] = (uint8_t)((hi << 4) | lo);
			}
			if (i == 16)
				uf_mgmt.has_authkey = 1;
		} else if (key_rest_is("use_aes_gcm")) {
			uf_mgmt.use_gcm = val_is("true");
		} else if (key_rest_is("cfgversion")) {
			n = ve - vs;
			if (!n || n >= UF_CFGVER_LEN) {
				uf_mgmt.bad = 1;
				continue;
			}
			for (i = 0; i < n; i++)
				uf_mgmt.cfgversion[i] = vs[i];
			uf_mgmt.cfgversion[n] = 0;
			uf_mgmt.has_cfgversion = 1;
		} else if (key_rest_is("inform_url")) {
			parse_inform_url();
		}
	}
}

static UF_X uint16_t s_line;	/* system_cfg line being parsed */
static UF_X uint8_t p_j, p_n;
static UF_X uf_pmask_t p_mem, p_tag;
static UF_X struct uf_svlan * UF_X p_sv;

static void sys_fail(UF_X uint8_t e)
{
	UF_X uint8_t i;

	if (uf_sys.err)
		return;
	uf_sys.err = e;
	uf_sys.err_line = s_line;
	for (i = 0; ks + i < ve && i < UF_ERR_TEXT_LEN - 1; i++)
		uf_sys.err_text[i] = (ks[i] >= 0x20 && ks[i] < 0x7f) ? ks[i] : '_';
	uf_sys.err_text[i] = 0;
}

static UF_X struct uf_svlan *vlan_slot(UF_X uint16_t idx)
{
	UF_X uint8_t i;
	UF_X struct uf_svlan * UF_X v;

	for (i = 0; i < uf_sys.nvlans; i++)
		if (uf_sys.v[i].idx == idx)
			return &uf_sys.v[i];
	if (uf_sys.nvlans >= UF_MAX_VLANS)
		return 0;
	v = &uf_sys.v[uf_sys.nvlans++];
	uf_memset((UF_X uint8_t *)v, 0, sizeof(*v));
	v->idx = idx;
	return v;
}

static uint8_t vlan_mode(void)
{
	if (val_is("untagged"))
		return UF_VM_UNTAGGED;
	if (val_is("tagged"))
		return UF_VM_TAGGED;
	if (val_is("exclude"))
		return UF_VM_EXCLUDE;
	return UF_VM_UNSET;
}

static void note_unknown(void)
{
	UF_X uint8_t i = 0;
	UF_X char * UF_X d;

	if (uf_sys.n_unknown >= UF_UNKNOWN_KEYS)
		return;
	d = uf_sys.unknown[uf_sys.n_unknown++];
	while (ks + i < ke && i < UF_UNKNOWN_LEN - 1) {
		d[i] = ks[i];
		i++;
	}
	d[i] = 0;
}

static void sys_vlan_line(void)
{
	UF_X uint16_t idx, port, v;
	UF_X struct uf_svlan * UF_X sv;
	UF_X uint8_t m;

	idx = key_index();
	if (idx == 0xffff)
		{ sys_fail(UF_CE_SYNTAX); return; }
	sv = vlan_slot(idx);
	if (!sv)
		{ sys_fail(UF_CE_TOO_MANY_VLANS); return; }
	if (key_rest_is("id")) {
		v = dec(vs, ve);
		if (!v || v > 4094)
			{ sys_fail(UF_CE_VALUE); return; }
		sv->vid = v;
	} else if (key_rest_is("mode")) {
		m = vlan_mode();
		if (m == UF_VM_UNSET)
			{ sys_fail(UF_CE_VALUE); return; }
		sv->mode = m;
	} else if (key_rest_is("status")) {
		if (val_is("disabled"))
			sv->disabled = 1;
		else if (!val_is("enabled"))
			{ sys_fail(UF_CE_VALUE); return; }
	} else if (eat("port.")) {
		port = key_index();
		if (port == 0xffff || !key_rest_is("mode"))
			{ sys_fail(UF_CE_SYNTAX); return; }
		m = vlan_mode();
		if (m == UF_VM_UNSET)
			{ sys_fail(UF_CE_VALUE); return; }
		if (port >= 1 && port <= UF_NPORTS)
			sv->port_mode[port - 1] = m;
	}
}

/* Decimal value of the line, at most 24 bits, into three bytes; 0 when bad */
static UF_X uint32_t d_acc;

static uint8_t val_u24(UF_X uint8_t * UF_X out)
{
	UF_X const char * UF_X p = vs;

	d_acc = 0;
	if (p >= ve || ve - p > 8)
		return 0;
	while (p < ve) {
		if (*p < '0' || *p > '9')
			return 0;
		d_acc = (d_acc << 3) + (d_acc << 1) + (uint8_t)(*p++ - '0');
	}
	if (d_acc > 0xffffffUL)
		return 0;
	out[0] = (uint8_t)(d_acc >> 16);
	out[1] = (uint8_t)(d_acc >> 8);
	out[2] = (uint8_t)d_acc;
	return 1;
}

/* A storm limit as UF_ST_* stores it; no packets at all becomes one a second */
static uint16_t val_storm(void)
{
	UF_X uint8_t b[3];

	if (!val_u24(b))
		return 0;
	if (!d_acc)
		return 1;
	if (d_acc <= 0x7fff)
		return (uint16_t)d_acc;
	d_acc >>= 6;
	if (d_acc > 0x7fff)
		d_acc = 0x7fff;
	return UF_ST_BIG | (uint16_t)d_acc;
}

static void sys_port_line(void)
{
	UF_X uint16_t port, v;
	UF_X uint8_t i;
	UF_X char c;
	UF_X struct uf_sport * UF_X sp;

	port = key_index();
	if (port == 0xffff)
		{ sys_fail(UF_CE_SYNTAX); return; }
	if (port < 1 || port > UF_NPORTS)
		return;		/* not one of ours; nothing to apply */
	sp = &uf_sys.p[port - 1];
	if (key_rest_is("pvid")) {
		v = dec(vs, ve);
		if (!v || v > 4094)
			{ sys_fail(UF_CE_VALUE); return; }
		sp->pvid = v;
	} else if (key_rest_is("status")) {
		if (val_is("disabled"))
			sp->disabled = 1;
		else if (!val_is("enabled"))
			{ sys_fail(UF_CE_VALUE); return; }
	} else if (key_rest_is("opmode")) {
		if (val_is("switch"))
			sp->opmode = UF_OP_SWITCH;
		else if (val_is("mirror"))
			sp->opmode = UF_OP_MIRROR;
		else if (val_is("aggregate"))
			sp->opmode = UF_OP_AGGREGATE;
		else
			{ sys_fail(UF_CE_OPMODE); return; }
	} else if (key_rest_is("mirror_port")) {
		v = dec(vs, ve);
		if (!v || v > UF_NPORTS || v == port)
			{ sys_fail(UF_CE_VALUE); return; }
		sp->mirror_src = (uint8_t)v;
	} else if (key_rest_is("lag")) {
		/* the group number: the aggregate is not applied, see uf_plan_build() */
#if UF_POE_PORTS
	} else if (key_rest_is("poe")) {
		/* Network 10.6.109 sends auto, and shutdown for "Off"; any other
		 * value is taken as a powering mode */
		sp->poe_off = val_is("shutdown") || val_is("off");
#endif
	} else if (key_rest_is("autoneg")) {
		sp->autoneg_off = val_is("disabled");
	} else if (key_rest_is("speed")) {
		sp->speed = dec(vs, ve);
	} else if (key_rest_is("duplex")) {
		sp->half = val_is("disabled");
	} else if (key_rest_is("stp.port_mode")) {
		sp->stp_off = val_is("disabled");
	} else if (key_rest_is("stp.bpdu_guard")) {
		sp->stp_bits |= UF_PS_SET;
		if (val_is("enabled"))
			sp->stp_bits |= UF_PS_BPDU_GUARD;
	} else if (key_rest_is("stp.edge")) {
		sp->stp_bits |= UF_PS_SET;
		if (val_is("enabled"))
			sp->stp_bits |= UF_PS_EDGE;
		else if (val_is("auto"))
			sp->stp_bits |= UF_PS_AUTOEDGE;
	} else if (key_rest_is("isolation")) {
		sp->isolated = val_is("enabled");
	} else if (key_rest_is("egress_rate_limit_kbps")) {
		if (!val_u24(sp->egress))
			{ sys_fail(UF_CE_VALUE); return; }
	} else if (eat("stormctrl.")) {
		if (key_rest_is("status"))
			sp->storm_on = val_is("enabled");
		else if (key_rest_is("type"))
			sp->storm_rate = val_is("rate");
		else if (key_rest_is("bcast"))
			sp->storm[UF_ST_BCAST] = val_storm();
		else if (key_rest_is("mcast"))
			sp->storm[UF_ST_MCAST] = val_storm();
		else if (key_rest_is("ucast"))
			sp->storm[UF_ST_UCAST] = val_storm();
	} else if (key_rest_is("name")) {
		for (i = 0; vs + i < ve && i < UF_NAME_LEN - 1; i++) {
			c = vs[i];
			sp->name[i] = (c >= 0x20 && c < 0x7f && c != '"' && c != '\\') ? c : '_';
		}
		sp->name[i] = 0;
		sp->has_name = 1;
	} else {
		note_unknown();
	}
}

/* Dotted IPv4 address in the value; returns 1 when well formed */
static uint8_t val_ip(UF_X uint8_t * UF_X ip)
{
	UF_X const char * UF_X p = vs;
	UF_X const char * UF_X q;
	UF_X uint8_t i;
	UF_X uint16_t v;

	for (i = 0; i < 4; i++) {
		q = p;
		while (q < ve && *q >= '0' && *q <= '9')
			q++;
		v = dec(p, q);
		if (v > 255)
			return 0;
		ip[i] = (uint8_t)v;
		if (i < 3) {
			if (q >= ve || *q != '.')
				return 0;
			q++;
		}
		p = q;
	}
	return p == ve;
}

/*
 * POSIX TZ: a name, the hours (and minutes) to add to local time to get UTC,
 * and optionally a daylight saving name and rule. Only the EU and US rules
 * are known; any other daylight saving rule is taken as none.
 */
static void sys_timezone(void)
{
	UF_X const char * UF_X p = vs;
	UF_X uint8_t neg = 0, h = 0, m = 0, n;
	UF_X int16_t v;

	if (p < ve && *p == '<') {
		while (p < ve && *p != '>')
			p++;
		p++;
	} else {
		while (p < ve && ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')))
			p++;
	}
	if (p >= ve)
		return;
	if (*p == '-' || *p == '+')
		neg = *p++ == '-';
	for (n = 0; p < ve && *p >= '0' && *p <= '9' && n < 2; n++)
		h = (uint8_t)(h * 10 + (*p++ - '0'));
	if (!n || h > 14)
		return;
	if (p + 2 < ve && *p == ':' && p[1] >= '0' && p[1] <= '5' && p[2] >= '0' && p[2] <= '9') {
		m = (uint8_t)((p[1] - '0') * 10 + (p[2] - '0'));
		p += 3;
	}
	v = (int16_t)h * 60 + m;
	/* POSIX counts west of Greenwich as positive */
	uf_sys.m.tz_min = neg ? v : -v;
	uf_sys.m.tz_dst = 0;
	for (; p + 6 < ve; p++) {
		if (p[0] == ',' && p[1] == 'M' && p[2] == '3' && p[3] == '.' && p[5] == '.' && p[6] == '0') {
			if (p[4] == '5')
				uf_sys.m.tz_dst = 1;
			else if (p[4] == '2')
				uf_sys.m.tz_dst = 2;
			break;
		}
	}
	uf_sys.m.has_tz = 1;
}

/* Lines outside "switch.": remote syslog, the time server, the time zone and
 * the address of the switch */
static void sys_other_line(void)
{
	UF_X uint16_t v;
	UF_X uint8_t i;
	UF_X char c;

	if (!vs)
		return;
	if (eat("syslog.remote.")) {
		if (key_rest_is("ip")) {
			uf_sys.syslog_has_ip = val_ip(uf_sys.m.syslog_ip);
		} else if (key_rest_is("port")) {
			v = dec(vs, ve);
			if (v && v != 0xffff)
				uf_sys.m.syslog_port = v;
		} else if (key_rest_is("status")) {
			uf_sys.m.syslog_on = val_is("enabled");
		}
	} else if (eat("ntpclient.")) {
		if (key_rest_is("status") || key_rest_is("1.status")) {
			if (!val_is("enabled"))
				uf_sys.ntp_off = 1;
		} else if (key_rest_is("1.server")) {
			if (ve - vs >= UF_NTP_LEN)
				return;
			for (i = 0; vs + i < ve; i++) {
				c = vs[i];
				if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-')) {
					uf_sys.m.ntp[0] = 0;
					return;
				}
				uf_sys.m.ntp[i] = c;
			}
			uf_sys.m.ntp[i] = 0;
		}
	} else if (key_rest_is("system.timezone")) {
		sys_timezone();
	} else if (eat("netconf.1.")) {
		if (key_rest_is("ip")) {
			if (!val_ip(uf_sys.net.ip))
				sys_fail(UF_CE_NET);
		} else if (key_rest_is("netmask")) {
			if (!val_ip(uf_sys.net.mask))
				sys_fail(UF_CE_NET);
		}
	} else if (key_rest_is("route.1.gateway")) {
		if (!val_ip(uf_sys.net.gw))
			sys_fail(UF_CE_NET);
	} else if (eat("resolv.nameserver.")) {
		v = key_index();
		if ((v == 1 || v == 2) && key_rest_is("ip") && !val_ip(uf_sys.net.dns[v - 1]))
			sys_fail(UF_CE_NET);
	}
}

/*
 * A static address has to be one a host can have: a unicast address that is
 * neither the network nor the broadcast address of its netmask, a netmask
 * of ones followed by zeros, and a gateway on the same network.
 */
static UF_X uint8_t n_i, n_b, n_host, n_all, n_gw;

static uint8_t net_ok(void)
{
	n_b = uf_sys.net.ip[0];
	if (!n_b || n_b == 127 || n_b >= 224)
		return 0;
	if (uf_sys.net.mask[0] != 0xff || uf_sys.net.mask[3] == 0xff)
		return 0;
	n_host = n_all = 0;
	n_gw = uf_sys.net.gw[0] | uf_sys.net.gw[1] | uf_sys.net.gw[2] | uf_sys.net.gw[3];
	for (n_i = 0; n_i < 4; n_i++) {
		n_b = (uint8_t)~uf_sys.net.mask[n_i];	/* the host bits of this byte */
		if (n_b & (uint8_t)(n_b + 1))
			return 0;	/* a zero before a one */
		if (n_i && n_b != 0xff && uf_sys.net.mask[n_i - 1] != 0xff)
			return 0;	/* ones after the first zero */
		if (uf_sys.net.ip[n_i] & n_b)
			n_host = 1;
		if ((uf_sys.net.ip[n_i] & n_b) != n_b)
			n_all = 1;
		if (n_gw && ((uf_sys.net.ip[n_i] ^ uf_sys.net.gw[n_i]) & uf_sys.net.mask[n_i]))
			return 0;
	}
	if (!n_host)
		return 0;
	return n_all;
}

static void sys_stp_line(void)
{
	UF_X uint16_t v;

	if (key_rest_is("version")) {
		if (val_is("rstp"))
			uf_sys.m.stp = UF_STP_RSTP;
		else if (val_is("stp"))
			uf_sys.m.stp = UF_STP_STP;
		else if (val_is("disabled"))
			uf_sys.m.stp = UF_STP_OFF;
	} else if (key_rest_is("priority")) {
		v = dec(vs, ve);
		if (v <= 61440 && !(v & 0x0fff))
			uf_sys.m.stp_prio = (uint8_t)(v >> 8);
	}
}

uint8_t uf_sys_parse(UF_X const char * UF_X s) UF_BANKED
{
	UF_X uint16_t v;

	s_line = 0;
	uf_memset((UF_X uint8_t *)&uf_sys, 0, sizeof(uf_sys));
	uf_sys.mgmt_vlan = 1;
	uf_sys.m.syslog_port = 514;
	uf_sys.m.stp_prio = 0x80;
	while (s) {
		s = next_line(s);
		s_line++;
		if (!eat("switch.")) {
			sys_other_line();
			continue;
		}
		uf_sys.n_switch++;
		if (!vs) {
			sys_fail(UF_CE_SYNTAX);
			continue;
		}
		if (key_rest_is("managementvlan")) {
			v = dec(vs, ve);
			if (!v || v > 4094)
				sys_fail(UF_CE_VALUE);
			else
				uf_sys.mgmt_vlan = v;
		} else if (key_rest_is("jumboframes")) {
			uf_sys.m.jumbo = val_is("enabled");
		} else if (eat("stp.")) {
			sys_stp_line();
		} else if (eat("vlan.")) {
			sys_vlan_line();
		} else if (eat("port.")) {
			sys_port_line();
		}
	}
	return uf_sys.err;
}

uint8_t uf_plan_build(void) UF_BANKED
{
	UF_X uint8_t i, j, m;
	UF_X uf_pmask_t bit;

	uf_memset((UF_X uint8_t *)&uf_plan, 0, sizeof(uf_plan));
	if (uf_sys.err)
		return uf_sys.err;
	uf_plan.mgmt_vlan = uf_sys.mgmt_vlan;

	for (i = 0; i < uf_sys.nvlans; i++) {
		p_sv = &uf_sys.v[i];
		if (p_sv->disabled)
			continue;
		if (!p_sv->vid)
			return UF_CE_VLAN_NO_ID;
		for (j = 0; j < uf_plan.nv; j++)
			if (uf_plan.vid[j] == p_sv->vid)
				return UF_CE_DUP_VID;
		p_n = uf_plan.nv;
		uf_plan.vid[p_n] = p_sv->vid;
		p_mem = p_tag = 0;
		for (p_j = 0; p_j < UF_NPORTS; p_j++) {
			m = p_sv->port_mode[p_j] ? p_sv->port_mode[p_j] : p_sv->mode;
			bit = UF_PBIT(p_j);
			if (m == UF_VM_UNTAGGED) {
				p_mem |= bit;
			} else if (m == UF_VM_TAGGED) {
				p_mem |= bit;
				p_tag |= bit;
			}
		}
		uf_plan.member[p_n] = p_mem;
		uf_plan.tagged[p_n] = p_tag;
		uf_plan.nv++;
	}

	/* Management moves to another VLAN only when that VLAN is set up. With
	 * no VLANs at all the plan is VLAN 1 on every port. */
	if (uf_plan.mgmt_vlan != 1) {
		for (j = 0; j < uf_plan.nv; j++)
			if (uf_plan.vid[j] == uf_plan.mgmt_vlan)
				break;
		if (j == uf_plan.nv)
			return UF_CE_MGMT_VLAN;
	}
	if (uf_sys.net.ip[0] | uf_sys.net.ip[1] | uf_sys.net.ip[2] | uf_sys.net.ip[3]) {
		if (!net_ok())
			return UF_CE_NET;
		uf_memcpy((UF_X uint8_t *)&uf_plan.net, (UF_X uint8_t *)&uf_sys.net, sizeof(uf_plan.net));
		uf_plan.net.fixed = 1;
	}

	/* A port without pvid uses the default network, VLAN 1 */
	for (p_j = 0; p_j < UF_NPORTS; p_j++) {
		uf_plan.pvid[p_j] = uf_sys.p[p_j].pvid ? uf_sys.p[p_j].pvid : 1;
		if (uf_sys.p[p_j].has_name) {
			uf_plan.has_name |= UF_PBIT(p_j);
			uf_memcpy((UF_X uint8_t *)uf_plan.name[p_j], (UF_X uint8_t *)uf_sys.p[p_j].name, UF_NAME_LEN);
		}
	}
	uf_plan.enable = UF_PALL;
	for (p_j = 0; p_j < UF_NPORTS; p_j++)
		if (uf_sys.p[p_j].disabled)
			uf_plan.enable &= (uf_pmask_t)~UF_PBIT(p_j);
#if UF_POE_PORTS
	for (p_j = 0; p_j < UF_POE_PORTS; p_j++)
		if (uf_sys.p[p_j].poe_off)
			uf_plan.poe_off |= UF_PBIT(p_j);
#endif
	/* A forced link needs autoneg off and a speed below 2.5G; else automatic */
	for (p_j = 0; p_j < UF_NPORTS; p_j++) {
		if (!uf_sys.p[p_j].autoneg_off)
			continue;
		if (uf_sys.p[p_j].speed == 10)
			m = UF_LK_10;
		else if (uf_sys.p[p_j].speed == 100)
			m = UF_LK_100;
		else if (uf_sys.p[p_j].speed == 1000)
			m = UF_LK_1000;
		else
			continue;
		uf_plan.link[p_j] = uf_sys.p[p_j].half ? m : (m | UF_LK_FULL);
	}
	for (p_j = 0; p_j < UF_NPORTS; p_j++) {
		uf_plan.link[p_j] |= uf_sys.p[p_j].stp_bits;
		if (uf_sys.p[p_j].stp_off)
			uf_plan.stp_off |= UF_PBIT(p_j);
		if (uf_sys.p[p_j].isolated)
			uf_plan.isolated |= UF_PBIT(p_j);
		uf_memcpy(uf_plan.egress[p_j], uf_sys.p[p_j].egress, 3);
		if (uf_sys.p[p_j].storm_on && uf_sys.p[p_j].storm_rate)
			uf_memcpy((UF_X uint8_t *)uf_plan.storm[p_j], (UF_X uint8_t *)uf_sys.p[p_j].storm, sizeof(uf_plan.storm[0]));
	}
	/* One mirror session. Aggregates are counted and not applied: the ports
	 * keep switching on their own, which is what the controller is told. */
	for (p_j = 0; p_j < UF_NPORTS; p_j++) {
		if (uf_sys.p[p_j].opmode == UF_OP_AGGREGATE) {
			uf_sys.n_aggregate++;
		} else if (uf_sys.p[p_j].opmode == UF_OP_MIRROR) {
			if (uf_plan.mirror_dst || !uf_sys.p[p_j].mirror_src)
				return UF_CE_MIRROR;
			uf_plan.mirror_dst = p_j + 1;
			uf_plan.mirror_src = uf_sys.p[p_j].mirror_src;
		}
	}
	uf_memcpy((UF_X uint8_t *)&uf_plan.m, (UF_X uint8_t *)&uf_sys.m, sizeof(uf_plan.m));
	if (uf_sys.ntp_off)
		uf_plan.m.ntp[0] = 0;
	if (!uf_sys.syslog_has_ip)
		uf_plan.m.syslog_on = 0;
	return UF_CE_NONE;
}

void uf_plan_default(void) UF_BANKED
{
	uf_memset((UF_X uint8_t *)&uf_plan, 0, sizeof(uf_plan));
	uf_plan.mgmt_vlan = 1;
	uf_plan.nv = 1;
	uf_plan.vid[0] = 1;
	uf_plan.member[0] = UF_PALL;
	for (p_j = 0; p_j < UF_NPORTS; p_j++)
		uf_plan.pvid[p_j] = 1;
	uf_plan.enable = UF_PALL;
	uf_plan.m.syslog_port = 514;
	uf_plan.m.stp_prio = 0x80;
}

/* How UniFi port bit pr_bit carries the management VLAN of a plan:
 * 0 not at all, 1 untagged as the port's own VLAN, 2 tagged */
#define PR_NONE		0
#define PR_UNTAGGED	1
#define PR_TAGGED	2

static UF_X uint8_t pr_i, pr_up, pr_want, pr_have;
static UF_X uf_pmask_t pr_bit;

static uint8_t carries(UF_X const struct uf_plan * UF_X pl)
{
	for (pr_i = 0; pr_i < pl->nv; pr_i++) {
		if (pl->vid[pr_i] != pl->mgmt_vlan)
			continue;
		if (!(pl->member[pr_i] & pr_bit))
			return PR_NONE;
		if (pl->tagged[pr_i] & pr_bit)
			return PR_TAGGED;
		return pl->pvid[pr_up] == pl->mgmt_vlan ? PR_UNTAGGED : PR_NONE;
	}
	return PR_NONE;
}

uint8_t uf_plan_protect(UF_X uint8_t uplink) UF_BANKED
{
	if (uplink < 1 || uplink > UF_NPORTS)
		return UF_CE_UPLINK_UNKNOWN;
	pr_up = uplink - 1;
	pr_bit = UF_PBIT(pr_up);
	if (!(uf_plan.enable & pr_bit))
		return UF_CE_PROTECT_DISABLE;
	/* The controller is reached through the uplink in the management VLAN,
	 * so the port has to carry that VLAN. While the management VLAN stays
	 * the same it also has to stay tagged or untagged, as it is: the other
	 * end of the cable does not change with our configuration. A switch
	 * without a configuration has VLAN 1 untagged. */
	pr_want = carries(&uf_plan);
	if (pr_want == PR_NONE)
		return UF_CE_PROTECT_VLAN;
	if (uf_live.nv == 0xff) {
		if (uf_plan.mgmt_vlan == 1 && pr_want != PR_UNTAGGED)
			return UF_CE_PROTECT_VLAN;
	} else if (uf_live.mgmt_vlan == uf_plan.mgmt_vlan) {
		pr_have = carries(&uf_live);
		if (pr_have != PR_NONE && pr_have != pr_want)
			return UF_CE_PROTECT_VLAN;
	}
	return UF_CE_NONE;
}
