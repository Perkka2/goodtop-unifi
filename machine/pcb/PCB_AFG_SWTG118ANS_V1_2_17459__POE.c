#define MACHINE_CHIPSET RTL8373
#define MACHINE_POE_CHIP RTL8238C
#define MACHINE_UNIFI_MODEL USWED37
// The Makefile reads the three names above from this file; the included PCB
// source supplies the definitions, MACHINE_CUSTOM_INIT among them.
#include "PCB_AFG_SWTG118ANS_V1_2_17459.c"

// One PSE controller on the main board, at 0x20 (ports 1-4) and 0x21
// (ports 5-8) on I2C bus 0, as on PCB_AFGW_SWTG218ANS_V2_0_2_23308. The driver
// sends the chip the image it asks for. A XikeStor SKS3200-8E1-P with this
// board answered 0x01 in register 0xe8 and supplied power with the image of
// 21164 bytes. The channel order is the default one; it was not examined for
// each port.
__code const struct poe_cfg poe_cfg = {
	.i2c_bus = I2CBUS(GPIO47_I2C_SDA0, GPIO46_I2C_SCL0),
	.i2c_dev_addr_base = 0x20,
};
