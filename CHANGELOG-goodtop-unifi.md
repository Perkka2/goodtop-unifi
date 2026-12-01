# goodtop-unifi: changes

This file lists the versions of the UniFi builds of this firmware. `CHANGELOG.md` is the change log of
RTLPlayground. RTLPlayground is the base firmware.

The rules are in "Versions" in [README.md](README.md). The versions up to 1.5.1 were given
afterwards, from the commits. The images built from those commits all report 1.0.0, with the
commit after it.

## 1.5.1 - 2026-12-01 (`a745a7c`)

- A return to the earlier configuration puts back the address, the name servers and the
  management VLAN of the startup configuration.
- The switch applies the address and the management VLAN last. The switch does not apply them when
  the hardware check fails.
- The first configuration after an adoption is on trial like every other one.
- A `unifi` line in the startup configuration does not apply the stored configuration before
  the rest of that file has run.
- The switch answers a firmware update request for the controller's own firmware in name only,
  also when it cannot fetch the file.

## 1.5.0 - 2026-11-30 (`b840485`)

- Firmware update from UniFi: the switch downloads and installs a custom upgrade with an
  `http://<address>` URL. The image must be complete, have the correct checksum and be built for this
  board and UniFi model.

## 1.4.0 - 2026-11-30 (`0fa89ba`)

- Static address, gateway and name servers from UniFi.
- Management network (management VLAN) from UniFi.
- The flash record of the five-port boards is 1024 bytes. The switch still reads the 512-byte record of
  earlier versions. An earlier version cannot use the new record.

## 1.3.0 - 2026-11-30 (`89e08c0`)

- Spanning tree: BPDU guard and edge port for a port, from UniFi.

## 1.2.2 - 2026-11-30 (`8700b29`)

- The UniFi agent uses no internal RAM for its variables. The stack has 6 more bytes.

## 1.2.1 - 2026-11-30 (`0823be3`)

- The request and the response use one buffer. The firmware uses 8 KB less external RAM.

## 1.2.0 - 2026-11-30 (`6decf29`)

- The PoE commands and the PoE page show a note while a UniFi controller manages the switch.

## 1.1.0 - 2026-11-30 (`53fe27b`)

- Port mirroring from UniFi, one session.
- A new configuration is on trial. If the controller does not answer in 150 seconds, the
  switch goes back to the earlier configuration.
- Broadcast and multicast counters for each port, and the overheating flag.
- The log names the line of a rejected configuration.

## 1.0.0 - 2026-11-28 (`ea5153f`)

- UniFi builds identify themselves as goodtop-unifi, with this version.
