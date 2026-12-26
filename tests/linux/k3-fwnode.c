// SPDX-License-Identifier: GPL-2.0-only
#include <linux/device.h>
#include <linux/property.h>
#include <linux/err.h>
#define __K3_PHY_MODES_ONLY
#include <linux/phy.h>
#undef __K3_PHY_MODES_ONLY

/* upstream property array reader */

int main(void)
{
	struct property_entry props[2] = {};
	unsigned char bytes[8] = { 0, 16, 32, 48, 64, 80, 96, 255 };
	unsigned char out[8] = {};

	props[0].name = "port";
	props[0].pointer = bytes;
	props[0].length = 8;
	for (int width = 1; width <= 8; width *= 2) {
		if (property_entry_read_int_array(props, "port", width, NULL, 0) != 8 / width ||
		    property_entry_read_int_array(props, "port", width, out, 8 / width) ||
		    out[1] != 16 || out[7] != 255)
			return 1;
		out[7] = 0;
	}
	if (property_entry_read_int_array(props, "port", 3, out, 1) != -ENXIO ||
	    property_entry_read_int_array(props, "port", 0, NULL, 1) != -ENXIO ||
	    property_entry_read_int_array(props, "port", 8, out, 2) != -EOVERFLOW ||
	    property_entry_read_int_array(props, "port", 8, out, ULONG_MAX) != -EOVERFLOW ||
	    property_entry_read_int_array(props, "bad", 4, out, 1) != -EINVAL)
		return 2;
	props[0].is_inline = true;
	props[0].value.u32_data[0].octets[1] = 212;
	if (property_entry_read_int_array(props, "port", 4, out, 1) || out[1] != 212)
		return 3;
	if (strcmp(phy_modes(PHY_INTERFACE_MODE_RGMII_ID), "rgmii-id"))
		return 4;
	return 42;
}
