# UniFi agent: feature candidates

Features the UniFi agent does not have yet, with what is known about each one. Nothing here is
implemented or scheduled. [unifi.md](unifi.md) describes what the agent does today.

## How to read the tables

**Controller** says what UniFi Network 10.6.109 does for the feature:

- *Seen*: the keys are in configurations captured from the controller.
- *Needs a capability bit*: the controller sends the keys only when the inform claims the bit in
  `switch_caps.feature_caps` (see `uf_msg.h`).
- *Not checked*: nobody has looked at what the controller sends or shows.

**Firmware** says whether RTLPlayground can already do it (a console command exists) or whether
the function itself has to be written first.

**Test** says where the feature can be tested:

- *Simulator*: the host build of the agent against the Docker test controller. This shows what the
  controller sends and displays. It is safe and needs no hardware.
- *Free port*: on the switch, on ports 3 to 7, with a computer connected. Ports 1, 2 and 8 carry
  the access points and the uplink and are not used for tests.
- *Risky*: a mistake makes the switch unreachable. Have the SPI programmer and a flash backup
  ready.
- *Needs equipment*: something that is not on the bench today.

## Added since this list was made

These were built on 30 Nov 2026. They pass the host tests and were run in the simulator against the
test controller. On a GT-AFGW-SWTG218ANS the counters, the overheat flag, the PoE note and a mirror port
set from UniFi were checked. Mirrored traffic and the roll back were not.

| Feature | What was built |
|---|---|
| Port mirroring | `opmode=mirror` and `mirror_port` are applied with the firmware's mirror function. One session. The inform now claims `max_mirror_sessions` 1; without that the controller refuses to make a mirror port. |
| Roll back a configuration that cuts off the controller | A new configuration is on trial until an inform gets through. After 150 s without one the earlier configuration is applied again. Flash gets the new configuration only when it is confirmed. |
| More port counters | `rx_multicast`, `rx_broadcast`, `tx_multicast` and `tx_broadcast`, from chip counters 3, 4, 6 and 7. The drop counters stay 0: the chip counter for drops is not identified. |
| Overheat flag | `overheating` is true when the chip is at 100 °C or more. |
| Local PoE changes | The console commands and the PoE page show a note while a controller manages the switch. The controls are not locked. |
| Rejected configurations | The log names the line that was rejected. |
| BPDU guard and edge port | `stp.bpdu_guard` and `stp.edge` of a port are applied to the firmware's spanning tree. The inform claims `stp_caps` 3. Host tests and simulator only. |

Link aggregation: the controller answers `TooManyAggregate` when a port is put in an aggregate,
because the inform claims no `max_aggregate_sessions`. So the setting cannot get the switch stuck.
The agent accepts `opmode=aggregate` if it arrives anyway and does not apply it.

## Reasonable to add

The firmware already has the function. The work is in the agent.

| Feature | Controller | Firmware | Test | Notes |
|---|---|---|---|---|
| Flow control | Seen: `switch.port.N.flowctrl`, from the global switch settings | No. The firmware reads if pause was negotiated and cannot set it. The PHY always advertises pause. | | Needs new firmware work first. |
| Management VLAN | Seen: `switch.managementvlan`, and the agent already reads the key | Has a management VLAN | Simulator first. Risky on the switch | Listed as "Not available" in the README. The network of the management VLAN is set per device in UniFi. |
| Static address, gateway and DNS from the controller | Seen: `netconf.N.ip`, `netconf.N.netmask`, `route.N.gateway`, `resolv.nameserver.N.ip` | `ip`, `gw`, `netmask`, `dns` | Simulator first. Risky on the switch | Today the address comes from DHCP or the startup configuration only. |
| Link aggregation | Seen: `switch.port.N.opmode=aggregate` and `switch.port.N.lag=<group>` on every member, when the inform claims `max_aggregate_sessions` and the LACP bit (`0x2000`) | `lag`, `laghash`, `lacp` | Simulator for the keys. Needs equipment for traffic: a second device that does LACP on two ports | UniFi shows an aggregate as one port; the port report has to match. |
| SFP+ module data | Field names found in the web interface code: `sfp_vendor`, `sfp_part`, `sfp_serial`, `sfp_rev`, `sfp_compliance`, `sfp_temperature`, `sfp_voltage`, `sfp_current`, `sfp_txpower`, `sfp_rxpower`. Not yet sent to the controller | `sfp` reads the module | Simulator for the display. Needs equipment: an SFP+ module | The SFP+ port itself is not tested with a module either. |
| Drop counters | `rx_dropped` and `tx_dropped` are sent as 0 | The chip counter is not identified. In the counter layout of other Realtek switch chips, counter 8 is the discards on the way out and counter 9 the discards on the way in; on the switch counter 8 was 20 on the uplink port and 0 on an access point port. Not confirmed. | Free port, with traffic that the switch must drop | |
| Second time server, syslog level | Seen: `ntpclient.N.server`, `syslog.level` | To check | Simulator | Minor. Only the first server is used today. |

## Checked on 30 Nov 2026

These were open questions. Each was checked in the simulator against the test controller
(Network 10.6.109), and the firmware code was read. Nothing was tested on the switch.

| Feature | Controller: result | Firmware: result | Verdict |
|---|---|---|---|
| Firmware upgrade from UniFi | Works. `cmd/devmgr` with `upgrade-external` and a URL reaches the device as `{"_type":"upgrade","version":"unknown","url":"..."}`. The controller needs no firmware of its own for the model | The web upload writes the image to 0x80000 and checks a CRC16; the boot code copies it into place. There is no check that the image is for this board. The agent's HTTP client can only POST `/inform` and keeps at most 8 KB of a reply | Possible. Needs a streaming GET in the agent that feeds the upload writer, and a board check in the image. Risky to test on the switch. |
| Cable test | Not available. The API accepts `cable-test`, with and without a port, but no command reaches the device | `port <n> cabletest` exists. Four pairs, state and fault distance. The link drops for 1 to 6 s. Results are printed as text only | Not possible from UniFi for this model. Could be added to the switch's own web page. |
| IGMP snooping | Not sent. Turning `igmp_snooping` off and on for a network sends no configuration, with the IGMP bits (`0x100`, `0x4000000`) claimed, as `USWED37` and as a US-8-150W | Global on and off only. Not per VLAN (the code uses VLAN 1), no querier | Not possible from UniFi as it is. Stays a console setting. |
| Loop detection and keepalive | `switch.port.N.keepalive=enabled` or `disabled` with capability bit `0x100000` | No loop detection and no keepalive frames. Only the RLDP register names exist | Not now. The function has to be written first. Spanning tree, with BPDU guard in the console, covers the same fault. |
| Port security | With capability bit `0x200`: `switch.port.N.port-security=enabled` and `switch.port.N.port-security.mac.M=<address>` | A learn limit per port exists as a register and is set to unlimited. No command sets it, the actions other than "flood" are not documented in the code, and static entries cannot be added for user ports | Not now. Needs register work on the chip first. |
| LLDP-MED | With capability bit `0x10`: `switch.port.N.lldpmed.opmode` and `.topology_notify`. A voice network on the port pushed nothing | No MED TLVs are sent. The frame has room: about 19 more bytes per port for capabilities and network policy | Low value. Without a voice VLAN from the controller only the capability TLV would be new. |
| Events and alerts | Not resolved. The controller has switch events (PoE overload, PoE power denied, loop detected, spanning tree blocking, overheat). A reported `"overheating":true` is stored on the device but gave no log entry within a minute. Other state fields seen in the controller code: `is_stp_blocked`, `network_loop_detected`, `rogue_dhcps` | Agent only | Partly possible. Report `overheating` from the chip temperature. How the log entries are triggered is still open. |
| Local PoE changes shown in UniFi | No. The controller shows its own setting as the PoE mode, whatever the device reports. Only the delivered power and the powered state come from the device | Agent only | A local "off" shows in UniFi as "PoE on, nothing powered". The clean fix is to make the PoE switches in the console and on the web page read-only while the switch is adopted. |

Port mirroring and link aggregation were first reported here as "nothing is pushed". That was
wrong. The agent of that day rejected a configuration it could not apply, and the simulator only
saved accepted ones. With every received configuration saved, both show their keys. A simulated
US-8-150W, which is not `MCU_BASED`, gets the same keys. In these runs the simulator claimed
`max_mirror_sessions` and `max_aggregate_sessions`, which the firmware did not; without them the
controller refuses both settings.

## Where the answers come from

Ubiquiti does not document the device protocol. These sources were used or looked at:

- **The controller's web interface code** (`webapps/ROOT/app-unifi/react/js/swai.*.js` in the
  controller). It is minified but keeps field and constant names. It gave the counter and SFP field
  names above and the full table of `switch_caps.feature_caps` bits:

  | Bit | Name | Bit | Name |
  |---|---|---|---|
  | `0x1` | L3 routing | `0x200` | Port security |
  | `0x2` | 802.1X | `0x2000` | LACP |
  | `0x4` | Port isolation | `0x10000` | Port FEC |
  | `0x8` | Storm control | `0x100000` | Keepalive loop protection |
  | `0x10` | LLDP-MED | `0x400000` | Etherlighting |
  | `0x20` | Egress rate limit | `0x800000` | ProAV QoS |
  | `0x40` | Spanning tree | `0x1000000` | MC-LAG |
  | `0x80` | DHCP snooping | `0x4000000` | Advanced IGMP snooping |
  | `0x100` | IGMP snooping | `0x8000000` | Stacking |

  It also names `switch_caps.stp_caps` bits: `1` BPDU guard, `2` auto edge, `4` root guard,
  `8` uplink. The firmware has BPDU guard and root guard in the console, so these are new
  candidates. They are not tested.
- **The controller's device database** (`data/uidb.json`). The entry for `USWED37` has the device
  capabilities `SWITCH`, `MCU_BASED` and `HAS_CLIENTS`. Thirteen models are `MCU_BASED`, among them
  the Flex Mini and all three Flex 2.5G models.
- **A simulated switch of another model.** The simulator was also built as a US-8-150W
  (`USC8P150`) and adopted by the test controller. Mirroring and aggregation give the same keys as
  for `USWED37`, so `MCU_BASED` does not limit them. On both models nothing is sent for the IGMP
  snooping setting of a network or for a voice network on a port; the reason is not known.
- **The web interface code has no cable test** for any switch in this version.
- **Public write-ups** describe the transport and the adoption, not the switch configuration:
  [jk-5/unifi-inform-protocol](https://github.com/jk-5/unifi-inform-protocol),
  [fxkr/unifi-protocol-reverse-engineering](https://github.com/fxkr/unifi-protocol-reverse-engineering),
  the [unofficial UniFi guide](https://jrjparks.github.io/unofficial-unifi-guide/protocols/inform.html)
  and [jda/nanofi](https://github.com/jda/nanofi). No public project that emulates a UniFi switch
  was found, other than HoraFlex.

## Not reasonable now

The firmware does not have the function, or the hardware does not.

| Feature | Controller | Why not |
|---|---|---|
| 802.1X | Capability bit `0x02`, `switch.dot1x.status` | Needs a RADIUS client and an authenticator. No support in the firmware, and the internal RAM is full. |
| DHCP snooping and DHCP guard | Capability bit `0x80`, `switch.dhcp_snoop.status`, `switch.dhcp_guard.N.*` | Needs packet filters that the firmware does not set up. |
| QoS | Capability bit `0x800000`, `switch.qos.status` | No QoS function in the firmware. |
| Device login from the site settings | `users.N.name`, `users.N.password` | The password arrives as a SHA-512 crypt hash, and the switch has no SSH. The web password stays separate. |
| Etherlight, PTP, stacking, routing | `switch.etherlight.*`, `switch.ptp.*`, `switch.stacking.*`, `switch.routing_enabled` | The hardware has none of these. |
| Fixed 2.5 Gbit/s link | No setting | UniFi does not offer it for this model. |

## Tests still to do for existing features

These are functions that exist and are not fully tested on hardware.

| Function | State | Test |
|---|---|---|
| Restart from UniFi | Simulator only | On the switch. The access points lose power for the restart, so do it when a short outage is acceptable. |
| Controller address from DHCP option 43 | Simulator only | Needs equipment: a DHCP server where option 43 can be set, on a separate network. |
| Spanning tree: STP, off, priority, off for one port | Simulator only | Free ports. Do not change the spanning tree mode of the live network without warning. |
| Port isolation, egress rate limit, storm control | The setting is applied. No traffic was measured | Free ports with two computers. |
| Fixed speed and duplex | The setting is applied. No device was connected | Free port with a computer. |
| SFP+ port | Not tested | Needs equipment: an SFP+ module and a link partner. |

## Work that makes other boards possible

- Done: a board names its UniFi model with `MACHINE_UNIFI_MODEL` in its PCB source, and
  `make UNIFI=1` uses it. The models and their port shapes are in `unifi/models.mk`.
- Free internal RAM. It is full with the agent enabled, and each new feature has to use `__xdata`.
