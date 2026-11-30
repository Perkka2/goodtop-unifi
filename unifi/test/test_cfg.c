#include "ut.h"
#include "../uf_json.h"
#include "../uf_cfg.h"

static uint8_t buf[16384];

static uint16_t load(const char *json)
{
	size_t n = strlen(json);
	memcpy(buf, json, n);
	buf[n] = 0xa5;	/* the scanner must not rely on a terminator */
	return (uint16_t)n;
}

static void json_basics(void)
{
	uint16_t n;

	n = load("{\"_type\":\"noop\",\"interval\":10}");
	CHECK(uf_json_scan(buf, n));
	CHECK_EQ(uf_jv[UF_JK_TYPE].type, UF_JT_STRING);
	CHECK_STR(buf + uf_jv[UF_JK_TYPE].off, "noop");
	CHECK_EQ(uf_json_uint(buf, UF_JK_INTERVAL, 0), 10);
	CHECK_EQ(uf_jv[UF_JK_SYSTEM_CFG].type, UF_JT_ABSENT);

	/* escapes, nested values and unknown keys */
	n = load(" { \"x\" : [1,{\"a\":\"}\"},[]], \"_type\" : \"set\\\"p\\u0041\\n\\u00e9\\/\" ,"
		 "\"server_time_in_utc\":1792158536051, \"cmd\":{\"a\":[\"]\"]} } ");
	CHECK(uf_json_scan(buf, n));
	CHECK_STR(buf + uf_jv[UF_JK_TYPE].off, "set\"pA\n?/");
	CHECK_EQ(uf_jv[UF_JK_TYPE].len, 9);
	CHECK_EQ(uf_json_uint(buf, UF_JK_SERVER_TIME, 3), 1792158536UL);
	CHECK_EQ(uf_jv[UF_JK_CMD].type, UF_JT_NESTED);

	n = load("{}");
	CHECK(uf_json_scan(buf, n));
	CHECK_EQ(uf_json_uint(buf, UF_JK_INTERVAL, 0), 0xffffffffUL);

	/* malformed input is rejected */
	static const char *bad[] = {
		"", "[]", "{", "{\"a\"}", "{\"a\":}", "{\"a\":1,}", "{\"a\":1} x", "{\"a\":\"x}",
		"{\"a\":\"\\q\"}", "{\"a\":\"\\u12\"}", "{\"a\":[}", "{\"a\":]}", "{\"a\":\"\x01\"}",
		"{\"a\":[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[1]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]}",
	};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		n = load(bad[i]);
		CHECK(!uf_json_scan(buf, n));
	}
	/* truncation at every length never reads past n and never accepts */
	n = load("{\"_type\":\"setparam\",\"cfgversion\":\"ab\",\"x\":[{\"y\":\"z\\n\"}],\"interval\":5}");
	for (uint16_t k = 0; k < n; k++) {
		static uint8_t t[256];
		memcpy(t, "{\"_type\":\"setparam\",\"cfgversion\":\"ab\",\"x\":[{\"y\":\"z\\n\"}],\"interval\":5}", n);
		CHECK(!uf_json_scan(t, k));
	}
	CHECK_EQ(uf_json_uint((uint8_t *)"{}", UF_JK_INTERVAL, 0), 0xffffffffUL);
}

static char *read_file(const char *path, size_t *n)
{
	FILE *f = fopen(path, "rb");
	static char d[16384];
	*n = f ? fread(d, 1, sizeof(d) - 1, f) : 0;
	if (f)
		fclose(f);
	d[*n] = 0;
	return d;
}

/* Real setparam from a UCG Ultra (Network 10.6.106), sanitised. The authkey
 * line was appended for the test; that push carried none. */
static void golden(void)
{
	size_t n;
	char *s = read_file("setparam_golden.json", &n);

	CHECK(n > 2800);
	memcpy(buf, s, n);
	CHECK(uf_json_scan(buf, (uint16_t)n));
	CHECK_STR(buf + uf_jv[UF_JK_TYPE].off, "setparam");
	CHECK_STR(buf + uf_jv[UF_JK_CFGVERSION].off, "7066c2ce192f33b9");
	CHECK_EQ(uf_jv[UF_JK_MGMT_CFG].type, UF_JT_STRING);
	CHECK_EQ(uf_jv[UF_JK_SYSTEM_CFG].type, UF_JT_STRING);
	CHECK_EQ(uf_json_uint(buf, UF_JK_SERVER_TIME, 3), 1792158536UL);

	uf_mgmt_parse((const char *)buf + uf_jv[UF_JK_MGMT_CFG].off);
	CHECK(!uf_mgmt.bad);
	CHECK(uf_mgmt.has_authkey);
	CHECK_EQ(uf_mgmt.authkey[0], 0x00);
	CHECK_EQ(uf_mgmt.authkey[15], 0xff);
	CHECK_EQ(uf_mgmt.use_gcm, 1);
	CHECK(uf_mgmt.has_cfgversion);
	CHECK_STR(uf_mgmt.cfgversion, "7066c2ce192f33b9");
	CHECK(!uf_mgmt.has_inform);

	CHECK_EQ(uf_sys_parse((const char *)buf + uf_jv[UF_JK_SYSTEM_CFG].off), UF_CE_NONE);
	CHECK_EQ(uf_sys.mgmt_vlan, 1);
	CHECK_EQ(uf_sys.nvlans, 2);
	CHECK_EQ(uf_sys.n_unknown, 0);
	CHECK_EQ(uf_plan_build(), UF_CE_NONE);
	CHECK_EQ(uf_plan.nv, 2);
	CHECK_EQ(uf_plan.vid[0], 1);
	CHECK_EQ(uf_plan.vid[1], 2);
	/* VLAN 1 (default untagged): port 1 and 4 by default, 3 and 5 tagged, 2 excluded */
	CHECK_EQ(uf_plan.member[0], 0x1d | HI);
	CHECK_EQ(uf_plan.tagged[0], 0x14);
	/* VLAN 2 (default tagged): port 1 tagged, 2/3/5 untagged, 4 excluded */
	CHECK_EQ(uf_plan.member[1], 0x17 | HI);
	CHECK_EQ(uf_plan.tagged[1], 0x01 | HI);
	CHECK_EQ(uf_plan.pvid[0], 1);
	CHECK_EQ(uf_plan.pvid[1], 2);
	CHECK_EQ(uf_plan.pvid[2], 2);
	CHECK_EQ(uf_plan.pvid[3], 1);
	CHECK_EQ(uf_plan.pvid[4], 2);
	CHECK_EQ(uf_plan.has_name, 0x1f);
	CHECK_STR(uf_plan.name[4], "Port 5");
	CHECK_EQ(uf_plan.enable, UF_PALL);
	/* uplink guard: ports 1 and 4 carry VLAN 1 untagged with PVID 1 */
	uf_live.nv = 0xff;
	CHECK_EQ(uf_plan_protect(1), UF_CE_NONE);
	CHECK_EQ(uf_plan_protect(4), UF_CE_NONE);
	CHECK_EQ(uf_plan_protect(2), UF_CE_PROTECT_VLAN);
	CHECK_EQ(uf_plan_protect(3), UF_CE_PROTECT_VLAN);
	CHECK_EQ(uf_plan_protect(0), UF_CE_UPLINK_UNKNOWN);
	CHECK_EQ(uf_plan_protect(UF_NPORTS + 1), UF_CE_UPLINK_UNKNOWN);
}

static uint8_t sys(const char *s)
{
	uint8_t e = uf_sys_parse(s);
	return e ? e : uf_plan_build();
}

static void system_cfg_cases(void)
{
	/* access port: only native VLAN 10 on port 3 */
	CHECK_EQ(sys("switch.vlan.1.id=1\nswitch.vlan.1.mode=untagged\n"
		     "switch.vlan.2.id=10\nswitch.vlan.2.mode=exclude\n"
		     "switch.port.3.pvid=10\nswitch.vlan.1.port.3.mode=exclude\nswitch.vlan.2.port.3.mode=untagged\n"), 0);
	CHECK_EQ(uf_plan.member[0], 0x1b | HI);
	CHECK_EQ(uf_plan.tagged[0], 0);
	CHECK_EQ(uf_plan.member[1], 0x04);
	CHECK_EQ(uf_plan.tagged[1], 0);
	CHECK_EQ(uf_plan.pvid[2], 10);
	/* native A + tagged B + C on port 3, CRLF line ends, VLAN index != VLAN id */
	CHECK_EQ(sys("switch.vlan.5.id=1\r\nswitch.vlan.5.mode=untagged\r\n"
		     "switch.vlan.7.id=20\r\nswitch.vlan.7.mode=exclude\r\nswitch.vlan.7.port.3.mode=tagged\r\n"
		     "switch.vlan.9.id=30\r\nswitch.vlan.9.mode=exclude\r\nswitch.vlan.9.port.3.mode=tagged\r\n"), 0);
	CHECK_EQ(uf_plan.nv, 3);
	CHECK_EQ(uf_plan.vid[1], 20);
	CHECK_EQ(uf_plan.member[1], 0x04);
	CHECK_EQ(uf_plan.tagged[1], 0x04);
	CHECK_EQ(uf_plan.vid[2], 30);
	CHECK_EQ(uf_plan.tagged[2], 0x04);
	CHECK_EQ(uf_plan.member[0], UF_PALL);
	/* disabled VLAN is left out */
	CHECK_EQ(sys("switch.vlan.1.id=1\nswitch.vlan.1.mode=untagged\n"
		     "switch.vlan.2.id=2\nswitch.vlan.2.mode=tagged\nswitch.vlan.2.status=disabled\n"), 0);
	CHECK_EQ(uf_plan.nv, 1);
	/* ports outside the shape are ignored, unknown port keys are recorded */
	CHECK_EQ(sys("switch.vlan.1.id=1\nswitch.vlan.1.mode=untagged\nswitch.vlan.1.port.17.mode=tagged\n"
		     "switch.port.17.pvid=5\nswitch.port.2.dot1x=enabled\nswitch.port.2.foo=1\n"
		     "switch.something_new=1\nunrelated.key=1\n# comment\n\n"), 0);
	CHECK_EQ(uf_plan.member[0], UF_PALL);
	CHECK_EQ(uf_sys.n_unknown, 2);
	CHECK_STR(uf_sys.unknown[0], "switch.port.2.dot1x");
#if UF_POE_PORTS
	/* PoE off on port 2 as the controller sends it, a powering mode on port 3,
	 * "off" on port 4, nothing said about the rest */
	CHECK_EQ(sys("switch.vlan.1.id=1\nswitch.vlan.1.mode=untagged\nswitch.port.2.poe=shutdown\nswitch.port.3.poe=auto\nswitch.port.4.poe=off\n"), 0);
	CHECK_EQ(uf_plan.poe_off, 0x0a);
	CHECK_EQ(uf_sys.n_unknown, 0);
#else
	CHECK_EQ(sys("switch.vlan.1.id=1\nswitch.vlan.1.mode=untagged\nswitch.port.2.poe=off\n"), 0);
	CHECK_EQ(uf_sys.n_unknown, 1);
#endif
	/* port disable as sent by Network 10.6.109 */
	CHECK_EQ(sys("switch.vlan.1.id=1\nswitch.vlan.1.mode=untagged\nswitch.port.2.status=disabled\n"), 0);
	CHECK_EQ(uf_plan.enable, 0x1d | HI);
	CHECK_EQ(uf_sys.n_unknown, 0);
	CHECK_EQ(uf_plan_protect(1), UF_CE_NONE);
	CHECK_EQ(uf_plan_protect(2), UF_CE_PROTECT_DISABLE);
	CHECK_EQ(sys("switch.port.2.status=enabled\n"), 0);
	CHECK_EQ(uf_plan.enable, UF_PALL);
	CHECK_EQ(sys("switch.port.2.status=off\n"), UF_CE_VALUE);
	/* errors reject the whole configuration */
	CHECK_EQ(sys("switch.vlan.1.id=0\n"), UF_CE_VALUE);
	CHECK_EQ(sys("switch.vlan.1.id=4095\n"), UF_CE_VALUE);
	CHECK_EQ(sys("switch.vlan.1.mode=hybrid\n"), UF_CE_VALUE);
	CHECK_EQ(sys("switch.vlan.1.mode=tagged\n"), UF_CE_VLAN_NO_ID);
	CHECK_EQ(sys("switch.vlan.1.id=5\nswitch.vlan.2.id=5\n"), UF_CE_DUP_VID);
	CHECK_EQ(sys("switch.vlan.x.id=5\n"), UF_CE_SYNTAX);
	CHECK_EQ(sys("switch.port.1.pvid=abc\n"), UF_CE_VALUE);
	CHECK_EQ(sys("switch.port.1.opmode=routed\n"), UF_CE_OPMODE);
	CHECK_EQ(uf_sys.err_line, 1);
	CHECK_STR(uf_sys.err_text, "switch.port.1.opmode=routed");
	/* a mirror port needs its source port, and there is one session */
	CHECK_EQ(sys("switch.port.1.opmode=mirror\n"), UF_CE_MIRROR);
	CHECK_EQ(sys("switch.port.1.opmode=mirror\nswitch.port.1.mirror_port=2\n"
		     "switch.port.3.opmode=mirror\nswitch.port.3.mirror_port=2\n"), UF_CE_MIRROR);
	CHECK_EQ(sys("switch.port.1.opmode=mirror\nswitch.port.1.mirror_port=1\n"), UF_CE_VALUE);
	CHECK_EQ(sys("switch.port.1.opmode=mirror\nswitch.port.1.mirror_port=0\n"), UF_CE_VALUE);
	CHECK_EQ(sys("switch.port.1.opmode=mirror\nswitch.port.1.mirror_port=99\n"), UF_CE_VALUE);
	CHECK_EQ(sys("switch.port.3.mirror_port=4\nswitch.port.3.opmode=mirror\n"), 0);
	CHECK_EQ(uf_plan.mirror_dst, 3);
	CHECK_EQ(uf_plan.mirror_src, 4);
	/* a source port alone is not a mirror; an aggregate is accepted and counted */
	CHECK_EQ(sys("switch.port.3.mirror_port=4\nswitch.port.3.opmode=switch\n"
		     "switch.port.1.opmode=aggregate\nswitch.port.1.lag=1\nswitch.port.2.opmode=aggregate\nswitch.port.2.lag=1\n"), 0);
	CHECK_EQ(uf_plan.mirror_dst, 0);
	CHECK_EQ(uf_sys.n_aggregate, 2);
	CHECK_EQ(uf_sys.n_unknown, 0);
	/* a management network: the VLAN has to be one of the plan's */
	CHECK_EQ(sys("switch.managementvlan=20\n"), UF_CE_MGMT_VLAN);
	CHECK_EQ(sys("switch.managementvlan=20\nswitch.vlan.1.id=1\nswitch.vlan.1.mode=untagged\n"
		     "switch.vlan.2.id=20\nswitch.vlan.2.mode=tagged\nswitch.vlan.2.port.3.mode=exclude\n"
		     "switch.vlan.2.port.4.mode=untagged\nswitch.port.4.pvid=20\nswitch.vlan.1.port.4.mode=exclude\n"
		     "switch.vlan.2.port.5.mode=untagged\n"), 0);
	CHECK_EQ(uf_plan.mgmt_vlan, 20);
	CHECK_EQ(uf_plan_protect(1), UF_CE_NONE);		/* tagged on the uplink */
	CHECK_EQ(uf_plan_protect(4), UF_CE_NONE);		/* untagged and the port's own VLAN */
	CHECK_EQ(uf_plan_protect(3), UF_CE_PROTECT_VLAN);	/* not a member */
	CHECK_EQ(uf_plan_protect(5), UF_CE_PROTECT_VLAN);	/* untagged, but the port is in VLAN 1 */
	/* while the management VLAN stays the same, so does the tagging of the uplink */
	uf_live = uf_plan;
	CHECK_EQ(sys("switch.managementvlan=20\nswitch.vlan.1.id=1\nswitch.vlan.1.mode=untagged\n"
		     "switch.vlan.2.id=20\nswitch.vlan.2.mode=tagged\n"
		     "switch.vlan.2.port.1.mode=untagged\nswitch.port.1.pvid=20\nswitch.vlan.1.port.1.mode=exclude\n"), 0);
	CHECK_EQ(uf_plan_protect(1), UF_CE_PROTECT_VLAN);	/* was tagged */
	CHECK_EQ(uf_plan_protect(2), UF_CE_NONE);
	/* back to VLAN 1: management moves, either way of carrying it is accepted */
	CHECK_EQ(sys("switch.vlan.1.id=1\nswitch.vlan.1.mode=untagged\nswitch.vlan.2.id=20\nswitch.vlan.2.mode=tagged\n"), 0);
	CHECK_EQ(uf_plan_protect(1), UF_CE_NONE);
	uf_live.nv = 0xff;
	CHECK_EQ(sys("switch.vlan.1.port.2.mode\n"), UF_CE_SYNTAX);
	{
		static char big[8192];
		int o = 0;
		for (int i = 1; i <= UF_MAX_VLANS + 1; i++)
			o += snprintf(big + o, sizeof(big) - o, "switch.vlan.%d.id=%d\nswitch.vlan.%d.mode=exclude\n", i, i, i);
		CHECK_EQ(sys(big), UF_CE_TOO_MANY_VLANS);
		CHECK(uf_sys.err_line > 0);
	}
	/* port name sanitising and truncation */
	CHECK_EQ(sys("switch.port.2.name=Desk \"PC\" \\ very long name that goes past the limit\n"), 0);
	CHECK_EQ(strlen(uf_plan.name[1]), UF_NAME_LEN - 1);
	CHECK(!strchr(uf_plan.name[1], '"') && !strchr(uf_plan.name[1], '\\'));
	CHECK_EQ(uf_plan.has_name, 0x02);
	/* forced link: autoneg off and a speed; the order of the lines is free */
	CHECK_EQ(sys("switch.port.3.speed=1000\nswitch.port.3.autoneg=disabled\nswitch.port.3.duplex=enabled\n"
		     "switch.port.4.autoneg=disabled\nswitch.port.4.duplex=disabled\nswitch.port.4.speed=100\n"
		     "switch.port.5.speed=10\nswitch.port.5.duplex=enabled\n"
		     "switch.port.2.autoneg=disabled\nswitch.port.2.speed=2500\n"), 0);
	CHECK_EQ(uf_plan.link[2], UF_LK_1000 | UF_LK_FULL);
	CHECK_EQ(uf_plan.link[3], UF_LK_100);
	CHECK_EQ(uf_plan.link[4], UF_LK_AUTO);	/* speed without autoneg=disabled */
	CHECK_EQ(uf_plan.link[1], UF_LK_AUTO);	/* 2.5G cannot be forced */
	/* spanning tree settings of a port share the byte of the forced link */
	CHECK_EQ(sys("switch.port.1.stp.bpdu_guard=enabled\nswitch.port.1.stp.edge=auto\n"
		     "switch.port.2.stp.edge=enabled\nswitch.port.2.stp.bpdu_guard=disabled\n"
		     "switch.port.3.stp.edge=disabled\n"
		     "switch.port.4.autoneg=disabled\nswitch.port.4.speed=100\nswitch.port.4.duplex=enabled\nswitch.port.4.stp.edge=auto\n"), 0);
	CHECK_EQ(uf_plan.link[0], UF_PS_SET | UF_PS_BPDU_GUARD | UF_PS_AUTOEDGE);
	CHECK_EQ(uf_plan.link[1], UF_PS_SET | UF_PS_EDGE);
	CHECK_EQ(uf_plan.link[2], UF_PS_SET);
	CHECK_EQ(uf_plan.link[3], UF_LK_100 | UF_LK_FULL | UF_PS_SET | UF_PS_AUTOEDGE);
	CHECK_EQ(uf_plan.link[4], 0);		/* not sent: left as it is */
	CHECK_EQ(uf_sys.n_unknown, 0);
	CHECK_EQ(uf_sys.n_unknown, 0);
	/* isolation, egress limit and storm control, as Network 10.6.109 sends them */
	CHECK_EQ(sys("switch.port.3.isolation=enabled\nswitch.port.5.isolation=enabled\n"
		     "switch.port.3.egress_rate_limit_kbps=10000\nswitch.port.4.egress_rate_limit_kbps=2500000\n"
		     "switch.port.3.stormctrl.status=enabled\nswitch.port.3.stormctrl.type=rate\n"
		     "switch.port.3.stormctrl.ucast=300\nswitch.port.3.stormctrl.mcast=0\nswitch.port.3.stormctrl.bcast=100\n"
		     "switch.port.4.stormctrl.status=enabled\nswitch.port.4.stormctrl.type=rate\n"
		     "switch.port.4.stormctrl.bcast=32767\nswitch.port.4.stormctrl.mcast=32768\nswitch.port.4.stormctrl.ucast=14880000\n"
		     "switch.port.5.stormctrl.status=enabled\nswitch.port.5.stormctrl.type=level\nswitch.port.5.stormctrl.bcast=50\n"
		     "switch.port.2.stormctrl.type=rate\nswitch.port.2.stormctrl.bcast=50\n"), 0);
	CHECK_EQ(uf_plan.isolated, 0x14);
	CHECK(!memcmp(uf_plan.egress[2], "\x00\x27\x10", 3));
	CHECK(!memcmp(uf_plan.egress[3], "\x26\x25\xa0", 3));
	CHECK(!memcmp(uf_plan.egress[0], "\x00\x00\x00", 3));
	CHECK_EQ(uf_plan.storm[2][UF_ST_BCAST], 100);
	CHECK_EQ(uf_plan.storm[2][UF_ST_MCAST], 1);		/* 0 packets: the lowest limit */
	CHECK_EQ(uf_plan.storm[2][UF_ST_UCAST], 300);
	CHECK_EQ(uf_plan.storm[3][UF_ST_BCAST], 0x7fff);
	CHECK_EQ(uf_plan.storm[3][UF_ST_MCAST], UF_ST_BIG | 512);	/* 32768 / 64 */
	CHECK_EQ(uf_plan.storm[3][UF_ST_UCAST], UF_ST_BIG | 0x7fff);	/* past what fits */
	CHECK_EQ(uf_plan.storm[4][UF_ST_BCAST], 0);		/* a percentage: not supported */
	CHECK_EQ(uf_plan.storm[1][UF_ST_BCAST], 0);		/* not enabled */
	CHECK_EQ(uf_sys.n_unknown, 0);
	CHECK_EQ(sys("switch.port.3.egress_rate_limit_kbps=fast\n"), UF_CE_VALUE);
	/* defaults when the controller says nothing */
	CHECK_EQ(sys("switch.port.3.name=x\n"), 0);
	CHECK_EQ(uf_plan.isolated, 0);
	CHECK_EQ(uf_plan.m.jumbo, 0);
	CHECK_EQ(uf_plan.m.stp, UF_STP_UNSET);
	CHECK_EQ(uf_plan.m.syslog_on, 0);
	CHECK_EQ(uf_plan.m.ntp[0], 0);
	CHECK_EQ(uf_plan.m.has_tz, 0);
	/* global settings, as Network 10.6.109 sends them */
	CHECK_EQ(sys("system.timezone=CET-1CEST,M3.5.0,M10.5.0/3\n"
		     "switch.jumboframes=enabled\nswitch.mtu=9216\n"
		     "switch.stp.version=stp\nswitch.stp.priority=4096\nswitch.stp.status=enabled\n"
		     "syslog.status=enabled\nsyslog.level=7\nsyslog.remote.ip=192.168.9.50\nsyslog.remote.port=5514\n"
		     "syslog.remote.status=enabled\n"
		     "ntpclient.status=enabled\nntpclient.1.status=enabled\nntpclient.1.server=0.ubnt.pool.ntp.org\n"
		     "ntpclient.2.status=enabled\nntpclient.2.server=1.ubnt.pool.ntp.org\n"), 0);
	CHECK_EQ(uf_plan.m.jumbo, 1);
	CHECK_EQ(uf_plan.m.stp, UF_STP_STP);
	CHECK_EQ(uf_plan.stp_off, 0);
	CHECK_EQ(uf_plan.m.stp_prio, 0x10);
	CHECK_EQ(uf_plan.m.syslog_on, 1);
	CHECK(!memcmp(uf_plan.m.syslog_ip, "\xc0\xa8\x09\x32", 4));
	CHECK_EQ(uf_plan.m.syslog_port, 5514);
	CHECK_STR(uf_plan.m.ntp, "0.ubnt.pool.ntp.org");
	CHECK_EQ(uf_plan.m.has_tz, 1);
	CHECK_EQ(uf_plan.m.tz_min, 60);
	CHECK_EQ(uf_plan.m.tz_dst, 1);
	/* spanning tree off, time zones west of Greenwich and with minutes, no usable server */
	CHECK_EQ(sys("switch.stp.version=disabled\nswitch.stp.status=disabled\nswitch.stp.priority=1000\n"
		     "switch.port.1.stp.port_mode=enabled\nswitch.port.3.stp.port_mode=disabled\n"
		     "system.timezone=EST5EDT,M3.2.0,M11.1.0\n"
		     "syslog.remote.status=enabled\nsyslog.remote.ip=192.168.9\n"
		     "ntpclient.1.server=bad name\n"), 0);
	CHECK_EQ(uf_plan.m.stp, UF_STP_OFF);
	CHECK_EQ(uf_plan.stp_off, 0x04);
	CHECK_EQ(uf_sys.n_unknown, 0);
	CHECK_EQ(uf_plan.m.stp_prio, 0x80);	/* not a multiple of 4096: default kept */
	CHECK_EQ(uf_plan.m.tz_min, -300);
	CHECK_EQ(uf_plan.m.tz_dst, 2);
	CHECK_EQ(uf_plan.m.syslog_on, 0);	/* no usable address */
	CHECK_EQ(uf_plan.m.ntp[0], 0);
	CHECK_EQ(sys("system.timezone=<+0530>-5:30\nntpclient.1.server=10.0.0.1\nntpclient.1.status=disabled\n"), 0);
	CHECK_EQ(uf_plan.m.tz_min, 330);
	CHECK_EQ(uf_plan.m.tz_dst, 0);
	CHECK_EQ(uf_plan.m.ntp[0], 0);		/* server switched off */
	CHECK_EQ(sys("system.timezone=UTC0\nntpclient.1.server=a-very-long-server-name-that-does-not-fit.example.org\n"), 0);
	CHECK_EQ(uf_plan.m.has_tz, 1);
	CHECK_EQ(uf_plan.m.tz_min, 0);
	CHECK_EQ(uf_plan.m.ntp[0], 0);
}

/* The address of the switch: netconf, route and resolv as Network 10.6.109 sends them */
static void address_cases(void)
{
	/* DHCP */
	CHECK_EQ(sys("netconf.1.ip=0.0.0.0\nnetconf.1.up=enabled\ndhcpc.status=enabled\ndhcpc.1.status=enabled\n"
		     "route.status=enabled\nresolv.nameserver.1.status=disabled\nresolv.nameserver.2.status=disabled\n"), 0);
	CHECK_EQ(uf_plan.net.fixed, 0);
	/* static, two name servers */
	CHECK_EQ(sys("netconf.status=enabled\nnetconf.1.status=enabled\nnetconf.1.devname=eth0\n"
		     "netconf.1.ip=192.168.9.77\nnetconf.1.netmask=255.255.255.0\nnetconf.1.up=enabled\n"
		     "route.status=enabled\nroute.1.status=enabled\nroute.1.devname=eth0\nroute.1.ip=0.0.0.0\n"
		     "route.1.gateway=192.168.9.1\nresolv.status=enabled\nresolv.host.1.name=lab-switch\n"
		     "resolv.nameserver.1.ip=192.168.9.1\nresolv.nameserver.2.ip=1.1.1.1\n"), 0);
	CHECK_EQ(uf_plan.net.fixed, 1);
	CHECK(!memcmp(uf_plan.net.ip, "\xc0\xa8\x09\x4d", 4));
	CHECK(!memcmp(uf_plan.net.mask, "\xff\xff\xff\x00", 4));
	CHECK(!memcmp(uf_plan.net.gw, "\xc0\xa8\x09\x01", 4));
	CHECK(!memcmp(uf_plan.net.dns[0], "\xc0\xa8\x09\x01", 4));
	CHECK(!memcmp(uf_plan.net.dns[1], "\x01\x01\x01\x01", 4));
	/* static without a gateway and with one name server */
	CHECK_EQ(sys("netconf.1.ip=10.1.2.3\nnetconf.1.netmask=255.255.0.0\n"
		     "resolv.nameserver.1.ip=10.1.0.1\nresolv.nameserver.2.status=disabled\n"), 0);
	CHECK_EQ(uf_plan.net.fixed, 1);
	CHECK(!memcmp(uf_plan.net.gw, "\0\0\0\0", 4));
	CHECK(!memcmp(uf_plan.net.dns[1], "\0\0\0\0", 4));
	/* a second interface or route is not ours */
	CHECK_EQ(sys("netconf.2.ip=10.9.9.9\nnetconf.2.netmask=255.0.0.0\nroute.2.gateway=10.9.9.1\n"), 0);
	CHECK_EQ(uf_plan.net.fixed, 0);
	/* an address that cannot work is rejected, with the line */
	CHECK_EQ(sys("netconf.1.ip=192.168.9\n"), UF_CE_NET);
	CHECK_STR(uf_sys.err_text, "netconf.1.ip=192.168.9");
	CHECK_EQ(sys("netconf.1.ip=192.168.9.77\n"), UF_CE_NET);			/* no netmask */
	CHECK_EQ(sys("netconf.1.ip=192.168.9.77\nnetconf.1.netmask=255.0.255.0\n"), UF_CE_NET);
	CHECK_EQ(sys("netconf.1.ip=192.168.9.77\nnetconf.1.netmask=0.0.0.0\n"), UF_CE_NET);
	CHECK_EQ(sys("netconf.1.ip=192.168.9.255\nnetconf.1.netmask=255.255.255.0\n"), UF_CE_NET);	/* broadcast */
	CHECK_EQ(sys("netconf.1.ip=192.168.9.0\nnetconf.1.netmask=255.255.255.0\n"), UF_CE_NET);	/* network */
	CHECK_EQ(sys("netconf.1.ip=224.0.0.5\nnetconf.1.netmask=255.255.255.0\n"), UF_CE_NET);
	CHECK_EQ(sys("netconf.1.ip=192.168.9.77\nnetconf.1.netmask=255.255.255.0\n"
		     "route.1.gateway=192.168.10.1\n"), UF_CE_NET);		/* gateway on another network */
}

static void mgmt_cases(void)
{
	uf_mgmt_parse("authkey=0011\nuse_aes_gcm=false");
	CHECK(uf_mgmt.bad && !uf_mgmt.has_authkey && !uf_mgmt.use_gcm);
	uf_mgmt_parse("authkey=0011223344556677889900aabbccddeg\n");
	CHECK(uf_mgmt.bad && !uf_mgmt.has_authkey);
	uf_mgmt_parse("authkey=A0B1C2D3E4F5A6B7C8D9EAFBACBDCEDF\r\ncfgversion=abc\r\nuse_aes_gcm=true\r\n");
	CHECK(!uf_mgmt.bad && uf_mgmt.has_authkey && uf_mgmt.authkey[0] == 0xa0 && uf_mgmt.authkey[15] == 0xdf);
	CHECK_STR(uf_mgmt.cfgversion, "abc");
	CHECK_EQ(uf_mgmt.use_gcm, 1);
	uf_mgmt_parse("cfgversion=0123456789012345678901234567890123\n");
	CHECK(uf_mgmt.bad && !uf_mgmt.has_cfgversion);
	uf_mgmt_parse("inform_url=http://192.0.2.1:8080/inform\n");
	CHECK(uf_mgmt.has_inform && uf_mgmt.inform_ip[0] == 192 && uf_mgmt.inform_ip[3] == 1 && uf_mgmt.inform_port == 8080);
	uf_mgmt_parse("inform_url=http://192.0.2.1:65534/inform\n");
	CHECK(uf_mgmt.has_inform && uf_mgmt.inform_port == 65534);
	uf_mgmt_parse("inform_url=http://192.0.2.1:65536/inform\n");
	CHECK(!uf_mgmt.has_inform);
	CHECK_EQ(sys("switch.vlan.1.id=99999\n"), UF_CE_VALUE);
	uf_mgmt_parse("inform_url=http://unifi:8080/inform\n");
	CHECK(!uf_mgmt.has_inform);
	uf_mgmt_parse("inform_url=http://10.0.0.300:8080/inform\n");
	CHECK(!uf_mgmt.has_inform);
	uf_mgmt_parse("");
	CHECK(!uf_mgmt.has_authkey && !uf_mgmt.bad);
}

void test_cfg(void)
{
	json_basics();
	golden();
	system_cfg_cases();
	address_cases();
	mgmt_cases();
}
