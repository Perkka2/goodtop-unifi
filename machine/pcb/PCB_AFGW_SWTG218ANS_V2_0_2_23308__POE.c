#define MACHINE_CHIPSET RTL8373
#define MACHINE_POE_CHIP RTL8238C
#define MACHINE_UNIFI_MODEL USWED37
// The Makefile reads the three names above from this file; the included PCB
// source supplies the definitions, MACHINE_CUSTOM_INIT among them.
#include "PCB_AFGW_SWTG218ANS_V2_0_2_23308.c"

// One RTL8238C (U10) at 0x20 (ports 1-4) and 0x21 (ports 5-8) on I2C bus 0
__code const struct poe_cfg poe_cfg = {
	.i2c_bus = I2CBUS(GPIO47_I2C_SDA0, GPIO46_I2C_SCL0),
	.i2c_dev_addr_base = 0x20,
};
