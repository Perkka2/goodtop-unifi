# UniFi models the agent can report, with the port shape of each
# (unifi/uf_port.h). A board names its model with MACHINE_UNIFI_MODEL in its
# PCB source; see doc/unifi.md.
#
#   USWED35  USW-Flex-2.5G-5      5 copper ports
#   USWED36  USW-Flex-2.5G-8      8 copper ports and 1 SFP+ port
#   USWED37  USW-Flex-2.5G-8-PoE  the same, ports 1 to 8 with PoE
UF_MODELS := USWED35 USWED36 USWED37
UF_MODEL_FLAGS_USWED35 :=
UF_MODEL_FLAGS_USWED36 := -DUF_SHAPE_FLEX8
UF_MODEL_FLAGS_USWED37 := -DUF_SHAPE_FLEX8 -DUF_SHAPE_POE
