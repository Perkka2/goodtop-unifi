/* Host fakes for uf_hw.h, controlled by the tests */
#ifndef FAKE_HW_H
#define FAKE_HW_H
#include "ut.h"
#include "../uf_hw.h"
#include "../uf_cfg.h"

#define FK_FLASH_SIZE	0x200000

extern uint8_t fk_flash[FK_FLASH_SIZE];
extern long fk_write_budget;	/* bytes that may still be programmed, -1 = unlimited */
extern int fk_erase_fail;
extern int fk_erases, fk_writes;
extern uint32_t fk_uptime;
extern uint8_t fk_ip[4];
extern int fk_ip_ready;
extern uint8_t fk_uplink;
extern uint8_t fk_uplink_report;	/* 0 = same as fk_uplink */
extern uint8_t fk_apply_result;
extern int fk_apply_count;
extern struct uf_plan fk_applied;
extern int fk_tcp_ok, fk_tcp_opens;
extern uint8_t fk_tcp_ip[4];
extern uint16_t fk_tcp_port;
extern int fk_disc_requests;
extern char fk_log[8192];
extern int fk_reboots;
extern uint8_t fk_locate, fk_cycle_port;
/* fk_clients: the clients the switch has, -1 for the three fixed ones. fk_clients_max: the
 * number the agent asked for. fk_tele_worst: uh_telemetry() gives the longest values. */
extern int fk_clients, fk_clients_max, fk_tele_worst;
void fk_worst_tele(void);
extern int fk_lldp;		/* 1: the agent turned LLDP on */
/* Firmware staging area, in fk_flash like the rest */
#define FK_FW_START	0x80000
extern int fk_fw_ok;		/* 0: there is no staging area */
extern int fk_fw_opens, fk_fw_commits;

void fk_reset_flash(void);
#endif
