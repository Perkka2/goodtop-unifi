# UniFi device emulation

An optional agent lets a UniFi Network controller adopt and manage an RTLPlayground switch as a
UniFi switch. It runs on the switch's 8051; no extra hardware or host is involved. The UniFi
identity is a build option and separate from the hardware `MACHINE`.

Tested on a Horaco HC-SWTGW215AS (`MACHINE=SWTG024AS_A_V2_0_1_5C_1SFP`) as USWED35
(USW-Flex-2.5G-5) with a UCG Ultra running UniFi Network 10.6.109.

Also tested on a GoodTop GT-AFGW-SWTG218ANS (`MACHINE=GOODTOP_GT_AFGW_SWTG218ANS`) as USWED37
(USW-Flex-2.5G-8-PoE) with a self-hosted UniFi Network 10.6.109. See [Port shapes](#port-shapes).

Other switches and controller versions are not tested.

## Build

```
make MACHINE=SWTG024AS_A_V2_0_1_5C_1SFP UNIFI=1 UNIFI_VERSION=2.1.8.971
```

| Option | Meaning |
|---|---|
| `UNIFI=1` | enables the agent (`-DUNIFI`) with the UniFi model of the board, see [Port shapes](#port-shapes) |
| `UNIFI_MODEL` | a UniFi model code other than the one of the board; also enables the agent |
| `UNIFI_VERSION` | firmware version reported (default 2.1.8.971) |
| `UNIFI_MODEL_DISPLAY` | display name (default "Switch Flex Mini 2.5G 5") |
| `FLASH_DUMP=1` | only the flash backup features below; implied by `UNIFI=1` and `UNIFI_MODEL` |

The agent lives in code BANK5 (flash 0x34000-0x3FFFF). Without `UNIFI=1` or `UNIFI_MODEL` the build is unchanged.

In the default shape, UniFi ports 1-5 are the front-panel ports 1-5 (`machine.phys_to_log_port`). Other ports, the SFP+
in particular, are not reported and keep their VLAN membership when the controller changes VLANs.

## Port shapes

The UniFi model code selects the port shape. The models and their shapes are listed in
`unifi/models.mk`; the shape itself is set in `unifi/uf_port.h`.

A board names its model in its PCB source, next to `MACHINE_CHIPSET`:

```
#define MACHINE_UNIFI_MODEL USWED37
```

`make UNIFI=1` uses that model. A board without the line needs `UNIFI_MODEL=...`. To use the agent
on another board, add the line to its PCB source with the model whose shape fits the board.

| Model code | UniFi model | Ports reported | Necessary board |
|---|---|---|---|
| `USWED35` | USW-Flex-2.5G-5 | 5 copper ports | 5 or more copper ports |
| `USWED36` | USW-Flex-2.5G-8 | 10 | 8 copper ports and 1 SFP+ port |
| `USWED37` | USW-Flex-2.5G-8-PoE | 10, ports 1 to 8 with PoE | 8 copper ports and 1 SFP+ port |

In the 10-port shapes:

- UniFi ports 1 to 8 are the front-panel ports 1 to 8.
- UniFi port 9 has no hardware. It always reports no link. The agent accepts its settings and
  does not apply them.
- UniFi port 10 is the SFP+ port. The agent applies its VLANs and its name. The agent reports its
  link state, speed and counters. The SFP+ port has no copper PHY, thus the disable setting has no
  effect.

The port masks, the stored record and the transmit buffer become larger with the port count.
The 5-port build does not change.

## PoE

`USWED37` reports ports 1 to 8 as PoE ports. The board must have a PoE driver (`poe/`).

- The agent reads the PoE state of each port from the driver for each inform message.
- The agent reports `poe_mode`, `poe_enable`, `poe_good`, `poe_class`, `poe_power`, `poe_voltage`
  and `poe_current`.
- The setting `switch.port.<P>.poe=shutdown` sets PoE to off on that port. UniFi Network
  10.6.109 sends this value for "Off". All other values set PoE to on.
- The agent sends a change to the PoE controller only when the setting changes.

Without a PoE driver, the ports report PoE as off and no power.

If a setting has no effect, run `unifi status`. The line "Unhandled keys" shows the port settings
that the agent did not use.

## Use

The agent starts by itself once the startup configuration has run. Until it is adopted it informs
the address in DHCP option 43 of its lease (sub-option 1, four bytes; requested with the vendor
class `ubnt`), or else the network's gateway, which is the controller on UniFi gateways (UCG, UDM, UXG). Console and
startup-configuration commands:

```
unifi                                  status (on the serial console and syslog)
unifi controller 192.168.1.10 [8080]   use this controller instead of the gateway
unifi controller auto                  back to DHCP option 43 or the gateway
unifi uplink 1                         always protect UniFi port 1 (default: the port the controller is reached through)
unifi off | on                         stop / resume informing; "unifi off" in the configuration keeps it off
unifi forget                           drop the adoption and reset the reported ports
unifi discovery on|off                 UDP discovery broadcasts (default off, see below)
unifi budget 120                       PoE shapes: watts reported as total_max_power (0 = not reported)
unifi locate on|off                    flash all LEDs, as the controller's Locate does
```

Adopt the device in the controller. `set-inform` over SSH is not supported.

The release configuration takes an address by DHCP. The static address configured before `ip dhcp`
is the fallback: without a lease after 60 s the switch uses it, and asks again every minute. DHCP
requests are sent from 0.0.0.0.

Holding the reset button for more than 10 seconds (where the board defines one) restores the default
configuration and also clears the UniFi adoption, keeping the GCM nonce epoch.

## What works

- Adoption under the default key, then AES-GCM with the controller's key.
- Port enable/disable (`switch.port.N.status`), native VLAN (PVID), tagged and excluded VLANs,
  port names. Any configuration error rejects the whole configuration; nothing is applied
  partially.
- The applied configuration and its cfgversion are stored in flash and applied at boot, as a
  UniFi device does; the controller does not re-provision a rebooted device.
- Forget/remove from the controller resets the reported ports to VLAN 1 untagged.
- Forced link (`switch.port.N.autoneg=disabled` with `.speed` 10, 100 or 1000 and `.duplex`),
  reported back as `autoneg` false.
- `switch.jumboframes`: the frame length limit of every reported port, 1536 or 16383 bytes.
- Spanning tree: `switch.stp.version` (rstp, stp, disabled), `switch.stp.priority` and
  `switch.port.N.stp.port_mode`. The controller only sends these because the inform carries
  `switch_caps.feature_caps` with the spanning tree bit; the other bits are listed in `uf_msg.h`.
- `switch.port.N.isolation`: an isolated port reaches itself, the CPU and every port that is not
  isolated. `switch.port.N.egress_rate_limit_kbps`: the egress bandwidth limit.
  `switch.port.N.stormctrl.*` with type `rate`: limits in packets per second, where the multicast
  limit goes to both the known and the unknown multicast meter. All three need their bit in
  `feature_caps`. Storm limits are stored in 16 bits (see `uf_cfg.h`): the record of the
  five-port shape was 512 bytes when they were added.
- `syslog.remote.*`, `ntpclient.1.server` (first server only) and `system.timezone` (POSIX TZ:
  the offset, and the EU or US daylight saving rule) set the firmware's syslog and NTP clients.
  Only a change reaches them, so the startup configuration's own settings stay until then.
- Controller commands, all only from GCM-authenticated responses: `reboot`, `set-locate` and
  `unset-locate` (all LED outputs toggled twice a second, reported as `locating`), `power-cycle`
  (PoE off for 3 s). A command arrives with the response to the next inform.
- Telemetry: link, speed and packet/error counters per port, the multicast and broadcast packets
  in both directions (`rx_multicast`, `rx_broadcast`, `tx_multicast`, `tx_broadcast`), and the chip
  temperature. `overheating` is true from `UF_OVERHEAT_C` (100 °C). `rx_dropped` and `tx_dropped`
  are always 0: which counter of the chip counts drops is not known.
- `switch.port.N.stp.bpdu_guard` and `switch.port.N.stp.edge` (auto, enabled, disabled) set the BPDU
  guard and the edge flags of the port in the firmware's spanning tree. The controller sends them
  for every port because the inform claims `switch_caps.stp_caps` 3 (BPDU guard and auto edge). A
  port that the guard had switched off runs again when the guard is taken away. Root guard is not
  claimed: the controller sent nothing for it. In the plan the settings share the byte of the
  forced link: the flash record of the five-port shape had no room for more at the time.
- Address of the switch: `netconf.1.ip` with `netconf.1.netmask`, `route.1.gateway` and
  `resolv.nameserver.1.ip` and `.2.ip` are a static address ("Static IP" in the IP settings of the
  device). `netconf.1.ip=0.0.0.0` is DHCP. The address goes to uIP and the name servers to the
  firmware's resolver; the DHCP client is stopped, and started again when the controller goes back
  to DHCP. A netmask that is not ones followed by zeros, an address that is the network or the
  broadcast address, or a gateway on another network is rejected (config error 13).
- `switch.managementvlan`: the management VLAN of the firmware (`vlan <n> mgmt`). The CPU port is
  a tagged member of every VLAN, so the VLAN only has to be one of the configuration and on the
  uplink. A DHCP lease is asked for again in the new VLAN. The controller sends the VLAN of the
  "network override" of the device, tagged on every port.
- Both are part of the plan: on trial like the rest, in the agent's flash record, and applied at
  start-up after the startup configuration, which is not changed. DHCP and VLAN 1 in a plan mean
  that the controller sets nothing, and the startup configuration decides. What the firmware had
  (address, netmask, gateway, name servers, the static fallback of the DHCP client, the management
  VLAN) is saved when the controller first sets its own, and put back when the plan returns to
  DHCP or VLAN 1, also by a rollback or `unifi forget`.
- They are applied last, after the read-back of the VLAN table: when that fails, the address and
  the management VLAN are as before.
- A `unifi` line in the startup configuration does not start the agent before the last line of
  that file has run, so no later `ip` or `vlan` line undoes the stored plan.
- The flash record is 1024 bytes for every port shape. A five-port build still reads the
  512-byte record of earlier builds, with its plan. The other direction does not work: an earlier
  five-port build takes the larger record for data that is not its own and never writes to
  flash, so it cannot be adopted. No command erases the two sectors; a downgrade of a five-port
  switch needs them erased with a programmer.
- Port mirroring: `switch.port.N.opmode=mirror` with `switch.port.N.mirror_port=M` makes port N the
  monitor port for everything port M receives and sends. One session, which is what the inform
  claims with `switch_caps.max_mirror_sessions`. The port is reported with `op_mode` `mirror`.
- Trial of a new configuration: a configuration that replaces an applied one is stored in flash
  only when an inform has got through with it. Without one in `UF_TRIAL_SECS` (150 s) the earlier
  configuration is applied again, and the switch reports the earlier cfgversion, so the controller
  sends the new one again. A configuration that went this way twice is refused until it changes or
  the switch restarts (`unifi status`: config error 12). A restart during the trial also comes up
  with the earlier configuration. The first configuration after an adoption is on trial too:
  what it goes back to is the switch without a configuration from the controller.
- A rejected configuration is logged with its error, the line number and the start of the line.
- Clients: the learned entries of the address table go into the `mac_table` of their port, as
  `mac` and `vlan`; the controller works out the uptime itself. A report carries at most
  `UF_MACS_MAX` (24) of them and the next one continues where it stopped. Network 10.6.109 keeps a
  client about 340 s after the last report naming it, and shows a port that is missing from a
  report as down, so only the clients rotate. Entries on the uplink port are left out.
- With `USWED37` and a PoE driver: PoE state, class, voltage, current and power per port.

## Firmware upgrades

The device reports `required_version` 99.0.0 (`UNIFI_REQUIRED_VERSION`); the controller only offers
firmware at least that new, so it does not push the firmware of the real device.

An upgrade request (`_type` `upgrade`, GCM-authenticated, adopted) is handled by its `url`:

- `http://a.b.c.d[:port]/path`: the agent fetches it (`uf_upg.c`). This is what the controller sends
  for a custom upgrade (`cmd/devmgr` with `upgrade-external`), with `version` `unknown`. The inform
  cycle pauses for the download; the request for the image is built in the shared buffer.
- Anything else (https, a host name), or a download that does not start like an image of this
  firmware or cannot be had at all: nothing is installed. When the request names a version, it is stored in flash and
  reported from then on, so the controller does not repeat the request. Forget and the factory
  reset return to the built-in `UNIFI_VERSION`.

The image goes to the staging area of the web update (0x80000, 512 KiB), one flash page at a time
from the network buffer, so no RAM holds it. The boot code installs a staged image that starts
with `00 40` and has the image checksum (CRC-16, 0xb001 over the 512 KiB). The agent checks more,
and before the boot code can see the image: the two leading bytes are checked and left unwritten
until the end, and written only when

- the server answered 200 with `Content-Length: 524288`,
- all 512 KiB arrived and their CRC-16 is 0xb001,
- the image contains the marker `0x7f "uf-image <model> <PCB name>\n"` of this build
  (`uf_upg_marker`). Every image with the agent carries its own marker, because the search
  compares against it. An image for another board, for another UniFi model or without the agent
  has a different one or none.

A restart at any time before that finds no image. After the two bytes are written and read back,
the stored version is cleared, so the new image reports its own, and the switch restarts.
`unifi: firmware download failed, reason N` in the log names the cause (`UF_UE_*` in `uf_upg.h`).
Host tests and the simulator only: `upgrade-external` from the test controller made the host build
of the agent download a real image from a local web server, and the staged copy was identical.

## Safety

- Configuration is only applied from responses whose GCM tag verified.
- The uplink guard refuses configurations that would disable the uplink or take the management
  VLAN off it. While the management VLAN stays the same, the uplink also has to carry it as
  before, tagged or untagged. A new management VLAN is accepted tagged or as the port's own VLAN.
- A configuration that passes the guard and still cuts off the controller is taken back after
  150 s, see "Trial of a new configuration" above.
- Other controller commands are logged and ignored; firmware upgrades are handled as described above.
- A firmware image is only installed from an authenticated request, and only when it is complete,
  has the checksum of an image and is built for this board and model. The download itself is
  plain HTTP: the checksum finds damage, not a forged image, so the web server and the network
  between it and the switch have to be trusted, as for the web update.
- Adoption state uses two flash sectors (0x180000, 0x181000) with CRC and sequence numbers; a
  sector holding data that is not the agent's is never erased.
- GCM nonces are a stored epoch (written before the first GCM message of each boot) plus a counter.

## Limitations

- UDP discovery is off by default: with it, the controller tries SSH adoption, which fails.
- 10/100 links report full duplex unless the link is forced.
- The load is the share of 5 ms ticks the main loop was awake; the memory figure is the external RAM
  the linker allocated, which does not change.
- LLDP neighbours are reported only when LLDP is on (`lldp on`). The agent reports one neighbour
  for each port, and a maximum of 8 neighbours.
- PoE is reported only with `USWED37` on a board with a PoE driver.
- Internal RAM is almost full. New code must keep its temporary values in XDATA, and must not
  use the 32-bit division helpers.
- GCM takes 1.6-1.9 s per message on the 8051 (bit-serial GHASH); the management plane waits,
  forwarding does not.
- The request and the response share one buffer, as large as the largest inform and at least
  8 KiB. Responses larger than it are rejected (largest seen: about 3 KiB; each claimed capability
  bit adds lines for every port).
- Flow control, aggregation and IGMP snooping from the controller are not applied. The controller
  does not let a port be put in an aggregate: the inform claims no `max_aggregate_sessions`. If it
  sends `opmode=aggregate` anyway, the configuration is accepted, the ports keep switching on their
  own and the log says so.
- The external RAM is 79 % used with the ten-port PoE shape (about 10.5 KiB free).
- `uf_cfg.c` is in BANK4 and `uf_upg.c` in BANK3; BANK5 has no room for them.
- A web update and a download from the controller at the same time write the same staging
  area. Neither is installed then: the boot code checks the checksum of what it finds.

## Flash backup without a programmer

`GET /flash.bin?NN` (logged in) returns 32 KiB block NN, address `NN * 0x8000`:

```
curl -c c -d pwd=1234 http://SWITCH/login
for i in $(seq 0 63); do curl -b c "http://SWITCH/flash.bin?$(printf %02x $i)"; done > flash.bin
```

A staged update image that fails its CRC is kept instead of erased, so data left in
0x80000-0xFFFFF after an OEM install can still be read.

## Tests

`make -C unifi/test` runs the host unit tests (ASan/UBSan). `unifi/test/hostrun.c` runs the agent on
a host against a real controller.
