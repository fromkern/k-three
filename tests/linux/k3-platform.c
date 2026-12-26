// SPDX-License-Identifier: GPL-2.0-only
#include <linux/platform_device.h>
#include <linux/dma-mapping.h>
#include <linux/ioport.h>

/* upstream platform device helpers */

static struct platform_device device;
static struct resource resources[3];

int main(void)
{
	dma_limit_t limit = ULONG_MAX;

	resources[0].flags = k3_resource_low(IORESOURCE_MEM);
	resources[1].flags = k3_resource_low(IORESOURCE_IRQ | IORESOURCE_IRQ_HIGHLEVEL);
	resources[2].flags = k3_resource_low(IORESOURCE_MEM | IORESOURCE_MEM_NONPOSTED);
	k3_resource_set(&resources[2].flags, IORESOURCE_BUSY);
	resources[2].start = ULONG_MAX - 8;
	resources[2].end = ULONG_MAX;
	device.resource = resources;
	device.num_resources = 3;
	if (platform_get_resource(&device, IORESOURCE_MEM, 1) != resources + 2 ||
	    platform_get_resource(&device, IORESOURCE_IRQ, 0) != resources + 1 ||
	    platform_get_resource(&device, IORESOURCE_IRQ, 1) ||
	    platform_get_mem_or_io(&device, 1) != resources + 2 ||
	    resource_size(resources + 2) != 9 ||
	    k3_resource_select(&resources[1].flags, IORESOURCE_BITS) != IORESOURCE_IRQ_HIGHLEVEL)
		return 1;
	setup_pdev_dma_masks(&device);
	if (device.dev.dma_mask != &device.platform_dma_mask ||
	    device.platform_dma_mask != 4294967295UL ||
	    device.dev.coherent_dma_mask != 4294967295UL)
		return 2;
	device.dev.dma_mask = &limit;
	device.dev.coherent_dma_mask = ULONG_MAX;
	setup_pdev_dma_masks(&device);
	if (device.dev.dma_mask != &limit || *device.dev.dma_mask != ULONG_MAX ||
	    device.dev.coherent_dma_mask != ULONG_MAX)
		return 3;
	return 42;
}
