# goodtop-unifi: changes

This file lists the versions of the UniFi builds of this firmware. `CHANGELOG.md` is the change log of
RTLPlayground. RTLPlayground is the base firmware.

The rules are in "Versions" in [README.md](README.md). The versions up to 1.5.1 were given
afterwards, from the commits. The images built from those commits all report 1.0.0, with the
commit after it.

## 1.13.0 - 2026-12-27

- One inform now contains the clients that fit in the free space of the inform buffer. Before,
  one inform contained a maximum of 24 clients. The maximum is now 96. An inform in which all the
  other values have their longest form still has space for 24 clients or more.
- The agent builds the inform two times when there are clients: one time without the clients to
  measure the free space, and one time with the clients.
- The agent uses 653 bytes more external RAM, for the longer client list. On the
  GT-AFGW-SWTG218ANS, 39,937 of 49,151 bytes are now in use.
- The agent makes a maximum of four lookups in the address table for each client that it can
  send. Thus the maximum is now 384 lookups for each inform. Before, the maximum was 96.
  The entries on the uplink port use lookups but are not sent.
- This version was not run on a switch. The time of the lookups on a switch is not known.

## 1.12.0 - 2026-12-27

- An adopted switch now starts LLDP: at adoption and at each start. Before, LLDP was on only
  with the line `lldp on` in the configuration. The controller has no LLDP setting. It uses the
  LLDP neighbours to find the uplink of the switch.
- In tests with simulated switches on UniFi Network 10.6.109, the controller moved clients
  between the switch and the device above it at each inform when the switch reported no
  neighbours and had two or more clients on a port. With neighbours, the clients stayed on the
  switch.
- `lldp off` stops LLDP until the next start of an adopted switch.
- This version was not run on a switch.

## 1.11.2 - 2026-12-26

- The Ports page of the controller no longer fails when two or more ports of the switch are
  selected. The agent sent `speed_caps` as a list of speeds. The controller reads `speed_caps` as
  a bit mask, thus the agent now sends a number: `1048687` for the copper ports, `1049068` for
  port 9 of the 8-port shapes and `1048928` for the SFP+ port.
- The bit values are from the web code of UniFi Network 10.6.109: 1 and 2 are 10 Mbit/s half and
  full duplex, 4 and 8 are 100 Mbit/s half and full duplex, 32 is 1 Gbit/s, 64 is 2.5 Gbit/s,
  128 is 5 Gbit/s, 256 is 10 Gbit/s and 1048576 is auto-negotiation.
- The correction was tested with a simulated switch on UniFi Network 10.6.109. With the list,
  the page gave an error for each selection of a second port. With the number, the page gave no
  error. This version was not run on a switch and not tested on UniFi Network 11.

## 1.11.1 - 2026-12-17

- The firmware contains RTLPlayground up to `6c88706`. These changes came from RTLPlayground:
  - Three new boards: the Mercusys MS108GS-M2, the Sodola SGT0108S and the MokerLink 2G05110GS.
    The boards of the Mercusys and of the Sodola have no UniFi model. The MokerLink uses a board
    that the firmware had before.
  - Corrections to the French text of the web interface.
  - The file `AGENTS.md`, with the rules of RTLPlayground for work with AI agents.
- The firmware with these changes was built for the GT-AFGW-SWTG218ANS. The host tests and the
  check of all boards were correct. This version was not run on a switch.

## 1.11.0 - 2026-12-17

- PoE devices keep their power during a restart of the switch without a power cycle also on a
  switch with an RTL8238B. Version 1.10.0 did this only for an RTL8238C.
- On a XikeStor SKS3200-8E1-P with an RTL8238B and version 1.10.0, register `0xec` was `0x02`
  after a power cycle and `0x24` after a restart without a power cycle. These are the values of
  the RTL8238C.
- The firmware was built for the GT-AFGW-SWTG218ANS and for the XikeStor SKS3200-8E1-P. This
  version was not run on a switch.

## 1.10.0 - 2026-12-14

- PoE devices keep their power during a restart of the switch without a power cycle, on a switch
  with an RTL8238C. A firmware update is such a restart. The firmware reads bit 5 of register
  `0xec` of the PoE controller before the reset. If the PoE controller has its image, the firmware
  does not reset it and does not send the image.
- After a power cycle, the firmware sends the image as before. `poe load` always resets the PoE
  controller and sends the image. An RTL8238B always gets its image at the start.
- The last line of `poe show` gives the value of `0xec` at the start, and `image 8028 bytes kept`
  when the firmware did not send the image.
- On the GT-AFGW-SWTG218ANS, the value was `0x02` after a power cycle and `0x24` after a firmware
  update. Two access points on the PoE ports kept their power during a firmware update from the
  web interface. The interruption of the network was 70 seconds. This test used an image with a
  build setting for this function. In the released code, the function has no setting and looks at
  the type of the PoE controller. That code was not run on a switch. A restart from the web
  interface or from UniFi was not tested.
- In this test, the controller did not answer the first status message after the start. It answered
  the subsequent messages. The cause is not known.
- The firmware 1.9.0, with RTLPlayground up to `2f31e2c`, was run on the GT-AFGW-SWTG218ANS in
  this test. The switch kept its configuration and its adoption. The agent wrote its stored data
  and read it after the restart.

## 1.9.0 - 2026-12-12

- The firmware can be built with PoE and as `USWED37` for the board PCB-AFG-SWTG118ANS-V1.2-17459.
  There are two builds: `XIKESTOR_SKS3200_8E1_P` for the XikeStor SKS3200-8E1-P and
  `HORACO_ZX_AFGW_SWTG218ANS_150` for the Horaco ZX-AFGW-SWTG218ANS-150. The support for the board
  is from RTLPlayground. The PoE definition is the same as for the GT-AFGW-SWTG218ANS.
- These builds were not run on a switch. On a XikeStor SKS3200-8E1-P, the image for the
  GT-AFGW-SWTG218ANS, version 1.8.1, supplied PoE power. The PoE controller of that unit answered
  `0x01` in register `0xe8` and accepted the image of 21164 bytes.
- The firmware contains RTLPlayground up to `2f31e2c`. These changes came from RTLPlayground:
  - Five new boards. One of them is the PCB-AFG-SWTG118ANS-V1.2-17459.
  - A correction to the receive lanes of the first SerDes on the RTL8372N and the RTL8373N.
  - The setup of the internal PHYs is in one location.
  - In the web interface, a command of more than one line marks the configuration as not saved,
    and the VLAN list is filled from one refresh at a time.

## 1.8.4 - 2026-12-05

- Two parts of the UniFi agent are in other code banks: `uf_store.c` is in code bank 3 and `uf_msg.c`
  is in code bank 4. Code bank 5 has 10.7 KB of free space. It had 0.5 KB. Thus there is space for
  new functions of the agent. The agent does the same work as before.
- With the GT-AFGW-SWTG218ANS build, the free space is 7.0 KB, 8.5 KB, 6.9 KB, 6.9 KB and 10.7 KB
  in code banks 1 to 5.
- The host tests were correct, and the firmware was built for boards with PoE and without PoE.
- This version was run on the GT-AFGW-SWTG218ANS, installed with the web interface. The switch kept
  its configuration and its adoption. The agent read its stored data and the controller answered the
  status messages. The PoE ports supplied power. The agent did not write to its store in this test.

## 1.8.3 - 2026-12-05

- The image for the RTL8238C PoE controller is in the data area of the flash memory, at `0x067000`.
  It was in code bank 4. The image for the RTL8238B stays at `0x069000`. The firmware reads the two
  images in the same way and examines the checksum of each image before it sends the image.
  This gives 8 KB of free space in code bank 4.
- The area for the files of the web interface is 156 KB. It was 164 KB. The files use 64 KB.
- The last line of `poe show` gives the state of the two images in the flash memory.
- If the image that the PoE controller wants is not in the flash memory, the PoE ports have no power.
  The log gives `no first image in the flash` or `no second image in the flash`.
- The firmware was built for the four boards with PoE. In the image for the GT-AFGW-SWTG218ANS, the
  two PoE images were at the correct addresses and had the known SHA-256.
- On an RTL8238C, the image now comes from the flash memory in pieces, with short stops between the
  pieces. This was run on the GT-AFGW-SWTG218ANS with the firmware 1.8.4. The RTL8238C accepted the
  image, and the PoE ports supplied power. `poe show` gave `image 8028 bytes loaded, first image in
  flash ok, second image in flash ok`.

## 1.8.2 - 2026-12-04

- The firmware contains RTLPlayground up to `a4c5732`. These corrections came from RTLPlayground:
  - A spanning tree edge port forwards data immediately when its link comes up.
  - Corrections to the TCP retransmission timer and to the division of a TCP data segment into
    two halves.
  - The uptime is correct when the SFP+ ports are empty.
  - The log has no repeated link messages for the CPU port.
- The firmware with these changes was built for the GT-AFGW-SWTG218ANS and for the keepLiNK
  KP-9000-9XHML-X. The host tests were correct. These changes were run on the GT-AFGW-SWTG218ANS
  with the firmware 1.8.4.

## 1.8.1 - 2026-12-04

- In the web interface, a port that supplies PoE power has a small lightning symbol in the accent
  colour. The symbol was a red dot. The `PoE ... W` label in the traffic table has the same colour.
  Red is the colour for errors, thus the red dot looked like a fault.

## 1.8.0 - 2026-12-03

- An adopted switch that lost its controller looks for it. After 4 status messages without an
  authenticated answer, the switch sends the discovery packets and tries these addresses: the
  address that tried SSH on the switch, DHCP option 43, the name `unifi`, the address of a
  `unifi controller` line and the default gateway. The switch stores an address only when the
  answer has the key of the adoption.
- `unifi status` has the line `Controller lost`.
- On the GT-AFGW-SWTG218ANS, the switch got an address without a controller. After 3 minutes, it
  started the search and connected to the controller again. In one test, it found the controller
  through the name `unifi`. In a test image without that step, the controller tried SSH on the
  switch, and the switch connected to that address. With the released image, this took 10 seconds
  from the start of the search. DHCP option 43 and the gateway were not used in the tests.
- The memory figures in the README are measured again. Code bank 5, with most of the agent, has
  0.5 KB free.

## 1.7.1 - 2026-12-03

- `unifi controller <address>` in the console now also moves an adopted switch to that address. The
  switch keeps its adoption and stores the address. Before, an adopted switch stayed disconnected
  when the controller got a new address. A line in the startup configuration operates as before.
- This version was run on the GT-AFGW-SWTG218ANS, installed with the web interface. These functions
  were correct on the switch: the start with the changes from RTLPlayground, PoE, the move to the
  new address of the controller, the data of the SFP+ module in the controller, and the refusal of
  a setting that disables the protected port.
- The return to the earlier configuration was tested on the switch for the first time. UniFi
  disabled the port of the controller. After 150 seconds, the switch enabled the port again. The
  controller sent the setting again, and the switch went back again. Then the switch refused that
  configuration (config error 12).

## 1.7.0 - 2026-12-03

- The agent reports the module in the SFP+ port to UniFi: vendor, part number, serial number and
  the standard, for example `1000BASE-SX`. UniFi shows them on the "SFP" tab of its Ports page.
  UniFi shows this tab only when an SFP+ port has a link.
- This was tested with the simulated switch and the test controller. On the GT-AFGW-SWTG218ANS, the
  firmware 1.6.0 read a D-Link DEM-311GT correctly. The agent of 1.7.0 was not run on the switch.
- The buffer for the status message is 256 bytes larger.
- The firmware contains RTLPlayground up to `fbcd8ae`. RTLPlayground changed how a board gives its
  SFP ports and its external PHYs. The firmware with these changes was built for all boards that
  name a model. It was not run on a switch.

## 1.6.0 - 2026-12-01

- PoE controllers that want the second image of the stock firmware (RTL8238B) get that image. Before,
  the PoE ports of such a unit had no power. The build takes the two images from the file of the stock
  firmware. The second image is in the data area of the flash memory at `0x069000`.
- The last line of `poe show` gives the answer of the PoE controller, the image that it got and the
  state of the second image in the flash memory.
- On the GT-AFGW-SWTG218ANS (RTL8238C), the selection gives the image of 8028 bytes as before, and the
  firmware finds the second image in the flash memory. No RTL8238B was available to receive the second image.
- The firmware can be built for the keepLiNK KP-9000-9XHPML-X (2M-PCB51-ML-V1.1 and
  2M-PCB51-ML-V1.2) with PoE and as USWED37. These builds were not run on a switch.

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
