/*
 * RTL8238C PSE driver.
 *
 * The PSE has no firmware in its own flash: the vendor switch firmware keeps
 * the image in its flash and downloads it over I2C at every boot.
 * tools/poe_extract lifts that image out of the stock image, and the second
 * image the stock image has for the other chip of this family. The build puts
 * the two into the data part of the flash, at POE_FW1_ADDR and POE_FW2_ADDR.
 *
 * The sequence follows the vendor firmware of the keepLiNK KP-9000-9XHPML-X
 * V1.2 (2M-PCB51-ML-V1.2, V100.9.25), which drives one RTL8238C at 0x20
 * (channels of ports 1-4) and 0x21 (ports 5-8) on I2C bus 0, and was run on
 * that board:
 *
 *   - Detect: register 0x1b, (value & 7) must be 1 or 2, else the vendor
 *     firmware leaves the chip alone.
 *   - Reset: 0x20 to 0x1a, wait, every channel off.
 *   - Arm: 03 00 00 00 to 0xec, wait, read 0xec; if bit 2 is clear,
 *     00 00 20 39 to 0x18, wait, 03 00 00 00 to 0xec again.
 *   - 0xe8 says which image the chip wants: the 8028-byte one (poe_extract's
 *     RTL8238C) when it reads 2, the 21164-byte one (poe_extract's RTL8238B)
 *     for any other value. That is the vendor firmware's own choice (seen in
 *     the KP-9000-9XHPML-X-AC V1.1 stock V100.9.9.1.7: a 32-bit compare with
 *     2, then length 0x1f5c or 0x52ac), and units of one model come with
 *     either chip: one reads 2, another reads 1 (register 0x1b 0x39).
 *   - The whole image to 0xf4 in one I2C write; the vendor firmware ignores
 *     the ACKs of the data bytes. Wait, read 0xec: bit 5 set = accepted.
 *   - Channel on/off: 2-bit mode field in register 0x12 (3 = on) and the
 *     enable bit in 0x14, both read-modify-write of the 4-byte blocks.
 *
 * The image has to arrive in a single transfer, longer than the 16 bytes the
 * RTL837x I2C master takes, so the bus is bit-banged on its two GPIOs, open
 * drain, with clock stretching, as the vendor firmware does for the arm and
 * image writes (it uses the I2C master only for the 4-byte register
 * accesses). Bus 0 (GPIO46 SCL, GPIO47 SDA) is the only bus supported.
 *
 * The images take no room in a code bank. They are in the data part of the
 * flash, below the default configuration, where a firmware update writes
 * them with the code. Each is the container the vendor firmware has (16-byte
 * header, payload, 4-byte checksum; see tools/poe_extract.c), and the driver
 * reads it in pieces while the I2C transfer is open: the bus has no timeout,
 * and the clock stays low between two bytes for as long as the read takes.
 * The driver sends an image only after it has checked the header and the
 * checksum. This path was run on hardware with the 21164-byte image. The
 * 8028-byte image was sent from a code bank, without the pauses of the flash
 * reads, when it was run on hardware; from the flash it was not run.
 *
 * Selected by MACHINE_POE_CHIP == RTL8238C in the Makefile.
 */
#pragma codeseg BANK4
#pragma constseg BANK4

#include <8051.h>
#include <stdint.h>
#include <stdbool.h>

#include "rtl837x_sfr.h"
#include "rtl837x_regs.h"
#include "rtl837x_pins.h"
#include "rtl837x_common.h"
#include "rtl837x_flash.h"
#include "machine.h"
#include "poe.h"

#define POE_PORTS	MACHINE_NUM_RJ45

// GPIO46 and GPIO47 are bits 14 and 15 of the GPIO 32-63 registers,
// bits 6 and 7 of sfr_data[2]
#define SCL_BIT		0x40
#define SDA_BIT		0x80

#define I2C_RETRIES	10

#define FW_CHUNK	64	// a multiple of 4, as the checksum takes words

extern __xdata uint8_t sfr_data[4];
extern __xdata struct flash_region_t flash_region;

static __xdata uint8_t gpio_dir[4];
static __xdata uint8_t i2c_low;
static __xdata uint8_t i2c_ea;
static __xdata uint8_t i2c_busy;
static __xdata uint8_t pse_buf[4];
// Parameters of the register access functions; kept in xdata because the
// 8051 overlay segment has no room for more function parameters.
static __xdata uint8_t pse_dev_a;
static __xdata uint8_t pse_reg_a;
static __xdata uint8_t pse_dev_p;	// pse_port() result
static __xdata uint8_t pse_ch_p;
// The images in the flash. fw_sel names the one that fw_read() and
// fw_check() work on: 0 the first (8028 bytes), 1 the second (21164 bytes).
static __xdata uint8_t fw_buf[FW_CHUNK];
static __xdata uint8_t fw_sel;
static __xdata uint16_t fw_len;		// length of the container fw_sel names
static __xdata uint16_t fw_off;
static __xdata uint8_t fw_n;		// bytes in fw_buf
static __xdata uint8_t fw_sum[4];
static __xdata uint16_t fw1_len;	// lengths that fw_check() found
static __xdata uint16_t fw2_len;
static __xdata uint8_t fw1_ok;		// 1: the image in the flash is complete
static __xdata uint8_t fw2_ok;
static __xdata uint8_t pse_img2;	// 1: the chip wants the second image
// Result of the last bring-up, for poe_chip_show()
static __xdata uint8_t st_step;		// 0: none, 1: type read, 2: 0xe8 read, 3: image accepted
static __xdata uint8_t st_type;
static __xdata uint8_t st_e8;
static __xdata uint8_t st_ec;		// 0xec as the driver found it, before the reset
static __xdata uint8_t st_ec_ok;	// 1: the chip answered that read
static __xdata uint8_t pse_force;	// 1: `poe load`, send the image also to a chip that has one


/* --- I2C on GPIO46/47, open drain: the latches stay 0, the direction bits pull low --- */

static void i2c_wait(void)
{
	__xdata volatile uint8_t i;

	for (i = 0; i < 4; i++)
		;
}

// Drive the lines in i2c_low low and release the others
static void i2c_lines(void)
{
	sfr_data[0] = gpio_dir[0];
	sfr_data[1] = gpio_dir[1];
	sfr_data[2] = (gpio_dir[2] & ~(SCL_BIT | SDA_BIT)) | i2c_low;
	sfr_data[3] = gpio_dir[3];
	reg_write_m(RTL837X_REG_GPIO_32_63_DIRECTION);
	i2c_wait();
}

static void scl_low(void)
{
	i2c_low |= SCL_BIT;
	i2c_lines();
}

static void scl_high(void)
{
	__xdata uint16_t t = 1000;

	i2c_low &= ~SCL_BIT;
	i2c_lines();
	while (!gpio_pin_test(GPIO46_I2C_SCL0) && --t)	// clock stretching
		;
}

static void sda_set(uint8_t v)
{
	if (v)
		i2c_low &= ~SDA_BIT;
	else
		i2c_low |= SDA_BIT;
	i2c_lines();
}

// START, also used as repeated START. Interrupts stay off until the STOP, as
// in the vendor firmware's bit-banged transfers.
static void i2c_start(void)
{
	if (!i2c_busy) {
		i2c_ea = EA;
		EA = 0;
		i2c_busy = 1;
	}
	sda_set(1);
	scl_high();
	sda_set(0);
	scl_low();
}

static void i2c_stop(void)
{
	sda_set(0);
	scl_high();
	sda_set(1);
	i2c_busy = 0;
	EA = i2c_ea;
}

// Returns true if the slave acknowledged the byte
static bool i2c_write_byte(uint8_t b)
{
	__xdata uint8_t i;
	__xdata bool ack;

	for (i = 0; i < 8; i++) {
		sda_set(b & 0x80);
		b <<= 1;
		scl_high();
		scl_low();
	}
	sda_set(1);
	scl_high();
	ack = !gpio_pin_test(GPIO47_I2C_SDA0);
	scl_low();
	return ack;
}

static uint8_t i2c_read_byte(bool ack)
{
	__xdata uint8_t i;
	__xdata uint8_t b = 0;

	sda_set(1);
	for (i = 0; i < 8; i++) {
		scl_high();
		b <<= 1;
		if (gpio_pin_test(GPIO47_I2C_SDA0))
			b |= 1;
		scl_low();
	}
	sda_set(!ack);
	scl_high();
	scl_low();
	sda_set(1);
	return b;
}

// GPIO46/47 as GPIO, latches 0, both released. Run before every access: the
// pins may have been left in another state (e.g. the I2C master function).
static bool i2c_setup(void)
{
	if (((poe_cfg.i2c_bus >> RTL837X_REG_I2C_SCL_SHIFT) & RTL837X_REG_I2C_SCL_MASK)
	    || ((poe_cfg.i2c_bus >> RTL837X_REG_I2C_SDA_SHIFT) & RTL837X_REG_I2C_SDA_MASK)) {
		print_string("PoE: only I2C bus 0 (GPIO46/47) is supported\n");
		return false;
	}
	reg_read_m(RTL837X_PIN_MUX_1);
	sfr_mask_data(0, 0x80, 0x00);	// bits 7-8: SCL bus 0 function off
	sfr_mask_data(1, 0x07, 0x00);	// bits 9-10: SDA bus 0 function off
	reg_write_m(RTL837X_PIN_MUX_1);

	reg_bit_clear(RTL837X_REG_GPIO_32_63_OUTPUT, 14);
	reg_bit_clear(RTL837X_REG_GPIO_32_63_OUTPUT, 15);
	reg_bit_clear(RTL837X_REG_GPIO_32_63_DIRECTION, 14);
	reg_bit_clear(RTL837X_REG_GPIO_32_63_DIRECTION, 15);
	reg_read_m(RTL837X_REG_GPIO_32_63_DIRECTION);
	gpio_dir[0] = sfr_data[0];
	gpio_dir[1] = sfr_data[1];
	gpio_dir[2] = sfr_data[2];
	gpio_dir[3] = sfr_data[3];
	i2c_low = 0;
	i2c_lines();
	return true;
}


/* --- Register access, 7-bit address, one register byte --- */

// START, device pse_dev_a and register pse_reg_a, with the vendor firmware's retries
static bool pse_begin(void)
{
	__xdata uint8_t i;

	for (i = 0; i < I2C_RETRIES; i++) {
		i2c_start();
		if (i2c_write_byte(pse_dev_a << 1) && i2c_write_byte(pse_reg_a))
			return true;
		i2c_stop();
	}
	return false;
}

#define pse_set(a, b, c, d) \
	do { pse_buf[0] = (a); pse_buf[1] = (b); pse_buf[2] = (c); pse_buf[3] = (d); } while (0)

// Select device and register for the next pse_write()/pse_read()
#define pse_at(dev, reg) do { pse_dev_a = (dev); pse_reg_a = (reg); } while (0)

// Write the first n bytes of pse_buf, in that order
static bool pse_write(uint8_t n)
{
	__xdata uint8_t i;
	__xdata uint8_t cnt = n;

	if (!pse_begin())
		return false;
	for (i = 0; i < cnt; i++)
		i2c_write_byte(pse_buf[i]);
	i2c_stop();
	return true;
}

// Read 4 bytes into pse_buf, pse_buf[0] = register pse_reg_a
static bool pse_read(void)
{
	__xdata uint8_t i;

	pse_set(0xff, 0xff, 0xff, 0xff);
	if (!pse_begin())
		return false;
	i2c_start();
	if (!i2c_write_byte((pse_dev_a << 1) | 1)) {
		i2c_stop();
		return false;
	}
	for (i = 0; i < 4; i++)
		pse_buf[i] = i2c_read_byte(i < 3);
	i2c_stop();
	return true;
}


/* --- Ports --- */

// Controller address and channel of a front port (0-based) into pse_dev_p, pse_ch_p
static void pse_port(uint8_t port)
{
	__xdata uint8_t m = poe_cfg.port_map[port];

	if (!(m & 0x80))
		m = POE_PORT(port >> 2, port & 3);
	pse_dev_p = poe_cfg.i2c_dev_addr_base + ((m >> 2) & 0x1f);
	pse_ch_p = m & 3;
}

// Mode field (reg 0x12) and enable bit (reg 0x14) of one port, as the vendor
// firmware's per-port setter does
static void pse_port_cfg(uint8_t port, uint8_t on)
{
	__xdata uint8_t o = on;

	// A read without an answer leaves ff ff ff ff in pse_buf; writing that
	// back would switch the other three channels of the controller on
	pse_port(port);
	pse_at(pse_dev_p, PSE_REG_STATUS);
	if (!pse_read())
		return;
	pse_buf[2] &= ~(0x03 << (pse_ch_p << 1));
	if (o)
		pse_buf[2] |= 0x03 << (pse_ch_p << 1);
	pse_write(4);

	pse_at(pse_dev_p, PSE_REG_ENABLE);
	if (!pse_read())
		return;
	pse_buf[0] &= ~(0x01 << pse_ch_p);
	if (o)
		pse_buf[0] |= 0x01 << pse_ch_p;
	pse_write(4);
}

void poe_port_set(uint8_t port_num, uint8_t port_on) __banked
{
	__xdata uint8_t p = port_num;
	__xdata uint8_t o = port_on;

	if (p >= POE_PORTS || !i2c_setup())
		return;
	pse_port_cfg(p, o);
}

void poe_global_set(uint8_t on) __banked
{
	__xdata uint8_t o = on;
	__xdata uint8_t p;

	if (!i2c_setup())
		return;
	for (p = 0; p < POE_PORTS; p++)
		pse_port_cfg(p, o);
}

void poe_get_port(void) __banked
{
	__xdata uint16_t raw, v512;
	__xdata uint8_t cls;

	poe_st_admin = 0;
	poe_st_on = 0;
	poe_st_class = 0xff;
	poe_st_volt = 0;
	poe_st_ma = 0;
	if (poe_port_num >= POE_PORTS || !i2c_setup())
		return;
	pse_port(poe_port_num);

	pse_at(pse_dev_p, PSE_REG_STATUS);
	if (!pse_read())
		return;
	poe_st_admin = ((pse_buf[2] >> (pse_ch_p << 1)) & 0x03) == 0x03;
	poe_st_on = (pse_buf[0] >> (4 + pse_ch_p)) & 1;

	// Class nibble: 1-8 = class 1-8, 0xc = class 0 (#265; class 4 seen on hardware)
	pse_at(pse_dev_p, PSE_REG_CLASS);
	pse_read();
	cls = pse_buf[pse_ch_p] >> 4;
	if (poe_st_on)
		poe_st_class = cls == 0x0c ? 0 : (cls >= 1 && cls <= 8 ? cls : 0xff);

	// Current in units of 125/4096 mA, voltage in 1/512 V
	pse_at(pse_dev_p, PSE_REG_MEAS + (pse_ch_p << 2));
	pse_read();
	raw = ((uint16_t)pse_buf[1] << 8) | pse_buf[0];
	poe_st_ma = (uint16_t)(((uint32_t)raw * 125UL) >> 12);
	v512 = (((uint16_t)pse_buf[3] << 8) | pse_buf[2]) & 0x7fff;
	poe_st_volt = v512 >> 9;
}


/* --- Image download --- */

// The piece at fw_off of the image fw_sel names into fw_buf, its length into fw_n
static void fw_read(void)
{
	__xdata uint16_t left = fw_len - fw_off;

	fw_n = left > FW_CHUNK ? FW_CHUNK : (uint8_t)left;
	flash_region.addr = fw_sel ? POE_FW2_ADDR : POE_FW1_ADDR;
	flash_region.addr += fw_off;
	flash_region.len = fw_n;
	flash_read_bulk(fw_buf);
}

// Add fw_buf to fw_sum, a little-endian 32-bit sum of little-endian words
static void fw_add(void)
{
	__xdata uint8_t i, k, c;
	__xdata uint16_t t;

	for (i = 0; i < fw_n; i++) {
		c = fw_buf[i];
		for (k = i & 3; k < 4 && c; k++) {
			t = (uint16_t)fw_sum[k] + c;
			fw_sum[k] = (uint8_t)t;
			c = t >> 8;
		}
	}
}

// Is the image fw_sel names in the flash, and complete? Sets fw_len.
static bool fw_check(void)
{
	__xdata uint8_t i;
	__xdata uint16_t max = fw_sel ? PSE_FW2_MAX : PSE_FW1_MAX;

	fw_len = 16;
	fw_off = 0;
	fw_read();
	if (fw_buf[0] || fw_buf[1] || fw_buf[2] != 0x39 || fw_buf[3] != 0x82
	    || fw_buf[4] != (fw_sel ? PSE_FW2_ID : PSE_FW1_ID) || fw_buf[5]
	    || fw_buf[14] || fw_buf[15])
		return false;
	// Header, four sections and the checksum. A section is shorter than
	// 32 KiB in every image seen; the test keeps the sum in 16 bits.
	fw_len = 20;
	for (i = 6; i < 14; i += 2) {
		if (fw_buf[i + 1] & 0x80)
			return false;
		fw_len += ((uint16_t)fw_buf[i + 1] << 8) | fw_buf[i];
		if (fw_len > max)
			return false;
	}
	if (fw_len & 3)
		return false;

	fw_sum[0] = 0;
	fw_sum[1] = 0;
	fw_sum[2] = 0;
	fw_sum[3] = 0;
	for (fw_off = 0; fw_off < fw_len; fw_off += FW_CHUNK) {
		fw_read();
		fw_add();
	}
	if (fw_sum[0] || fw_sum[1] || fw_sum[2] || fw_sum[3])
		return false;
	return true;
}

// The image fw_sel and fw_len name to register 0xf4 in one transfer. Data
// bytes without an ACK don't stop it, as in the vendor firmware.
static bool pse_write_image(void)
{
	__xdata uint8_t k;

	pse_at(poe_cfg.i2c_dev_addr_base, PSE_REG_DOWNLOAD);
	if (!pse_begin())
		return false;
	for (fw_off = 0; fw_off < fw_len; fw_off += FW_CHUNK) {
		fw_read();
		for (k = 0; k < fw_n; k++)
			i2c_write_byte(fw_buf[k]);
	}
	i2c_stop();
	return true;
}

static bool poe_chip_init(void)
{
	__xdata uint8_t base = poe_cfg.i2c_dev_addr_base;
	__xdata uint8_t port;
	__xdata uint8_t tries;

	st_step = 0;
	if (!i2c_setup())
		return false;

	// Detect
	pse_at(base, PSE_REG_TYPE);
	if (!pse_read()) {
		print_string("no answer, ");
		return false;
	}
	st_type = pse_buf[0];
	st_step = 1;
	print_string("type 0x");
	print_byte(pse_buf[0]);
	print_string(", ");
	if ((pse_buf[0] & 0x07) != 1 && (pse_buf[0] & 0x07) != 2)
		return false;

	// Look at the two images now: between the arm and the download the
	// driver does nothing that the vendor firmware does not do
	fw_sel = 0;
	fw1_ok = fw_check();
	fw1_len = fw_len;
	fw_sel = 1;
	fw2_ok = fw_check();
	fw2_len = fw_len;

	// The state the chip is in. After a restart of the switch without a
	// power cycle (the `reset` command, a firmware update) the chip was not
	// reset: it still has its image and still supplies power.
	pse_at(base, PSE_REG_ARM);
	st_ec_ok = pse_read();
	st_ec = pse_buf[0];
	// Bit 5 of 0xec: the chip has accepted an image. Leave such a chip
	// alone, then the powered devices stay on. Only for a chip that wants
	// the first image (RTL8238C): on the RTL8238C, bit 5 was 0 after a
	// power cycle and 1 after a firmware update. This was not examined on
	// an RTL8238B. `poe load` sends the image in any case.
	if (!pse_force && st_ec_ok && st_ec != 0xff && (st_ec & 0x20)) {
		pse_at(base, PSE_REG_CHIPSET);
		if (pse_read() && pse_buf[0] == 2 && !pse_buf[1] && !pse_buf[2] && !pse_buf[3]) {
			st_e8 = 2;
			pse_img2 = 0;
			st_step = 4;
			print_string("0xec=0x");
			print_byte(st_ec);
			print_string(", the controller has its image, kept, ");
			// All ports on, as after a download. A port that is on is not
			// written, thus its device does not see a change.
			for (port = 0; port < POE_PORTS; port++) {
				pse_port(port);
				pse_at(pse_dev_p, PSE_REG_STATUS);
				if (pse_read() && ((pse_buf[2] >> (pse_ch_p << 1)) & 0x03) != 0x03)
					pse_port_cfg(port, 1);
			}
			return true;
		}
	}

	// Reset, then every port off
	pse_set(0x20, 0, 0, 0);
	pse_at(base, PSE_REG_RESET);
	pse_write(1);
	delay(20);				// vendor: 100 ms units
	for (port = 0; port < POE_PORTS; port++)
		pse_port_cfg(port, 0);

	// Arm the download
	pse_set(0x03, 0x00, 0x00, 0x00);
	pse_at(base, PSE_REG_ARM);
	pse_write(4);
	delay(1);
	pse_read();
	if (!(pse_buf[0] & 0x04)) {
		pse_set(0x00, 0x00, 0x20, 0x39);
		pse_at(base, PSE_REG_ARM2);
		pse_write(4);
		delay(2);
		pse_set(0x03, 0x00, 0x00, 0x00);
		pse_at(base, PSE_REG_ARM);
		pse_write(4);
	}

	// The chip says which image it wants: 2 the 8028-byte one, any other
	// value the 21164-byte one, as the vendor firmware decides. A read
	// without an answer must not select an image.
	pse_at(base, PSE_REG_CHIPSET);
	if (!pse_read()) {
		print_string("no answer at 0xe8, ");
		return false;
	}
	print_string("0xe8=0x");
	print_byte(pse_buf[0]);
	st_e8 = pse_buf[0];
	st_step = 2;
	pse_img2 = pse_buf[0] != 2 || pse_buf[1] || pse_buf[2] || pse_buf[3];
	if (!(pse_img2 ? fw2_ok : fw1_ok)) {
		print_string(pse_img2 ? ", no second image in the flash, " : ", no first image in the flash, ");
		return false;
	}
	fw_sel = pse_img2;
	fw_len = pse_img2 ? fw2_len : fw1_len;
	print_string(", image ");
	itoa_short(fw_len);
	print_string(" bytes, ");
	if (!fw1_ok)
		print_string("first image missing, ");
	if (!fw2_ok)
		print_string("second image missing, ");

	if (!pse_write_image())
		return false;
	// Bit 5 of 0xec: image accepted. The chip may still be busy and not
	// answer at all, which must not count as accepted.
	for (tries = 0; tries < 50; tries++) {
		delay(2);
		pse_at(base, PSE_REG_ARM);
		if (pse_read() && (pse_buf[0] & 0x20))
			break;
	}
	if (tries == 50) {
		print_string("status 0x");
		print_byte(pse_buf[0]);
		print_string(", ");
		return false;
	}
	delay(2);
	st_step = 3;

	// All ports on, as the vendor firmware's default configuration
	for (port = 0; port < POE_PORTS; port++)
		pse_port_cfg(port, 1);
	return true;
}

static void poe_start(void);

void poe_chip_show(void) __banked
{
	print_string("Chip: ");
	if (!st_step) {
		print_string("no answer\n");
		return;
	}
	print_string("type 0x");
	print_byte(st_type);
	if (st_step >= 2) {
		print_string(", 0xe8=0x");
		print_byte(st_e8);
		print_string(", image ");
		itoa_short(pse_img2 ? fw2_len : fw1_len);
		print_string(st_step == 3 ? " bytes loaded" : st_step == 4 ? " bytes kept" : " bytes not loaded");
	} else {
		print_string(", no image loaded");
	}
	if (st_ec_ok) {
		print_string(", 0xec at start 0x");
		print_byte(st_ec);
	}
	print_string(fw1_ok ? ", first image in flash ok" : ", first image in flash missing");
	print_string(fw2_ok ? ", second image in flash ok\n" : ", second image in flash missing\n");
}

// `poe load`: reset the chip and send the image, also when the chip has one
void poe_bringup(void) __banked
{
	pse_force = 1;
	poe_start();
}

static void poe_start(void)
{
	print_string("\nPoE: loading RTL8238C firmware: ");

	if (poe_chip_init())
		print_string("ok, all ports on\n");
	else
		print_string("failed\n");
}

void poe_init(void) __banked
{
	pse_force = 0;
	poe_start();
}
