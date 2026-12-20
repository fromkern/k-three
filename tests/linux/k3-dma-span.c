// SPDX-License-Identifier: GPL-2.0-only
#include <linux/device.h>
#include <linux/dma-direct.h>

static struct device device;
static struct bus_dma_region regions[3];

int main(void)
{
	dma_addr_t mask = ULONG_MAX;
	dma_map_result_t r;
	struct dma_iova_state state = { .__size = ULONG_MAX, .use_swiotlb = true };

	device.dma_mask = &mask;
	if (sizeof(dma_addr_t) != 1 || dma_iova_size(&state) != ULONG_MAX)
		return -1;
	r = k3_dma_translate(NULL, ULONG_MAX, 1);
	if (dma_mapping_error(&device, r) || r.addr != ULONG_MAX ||
	    !dma_capable(&device, r.addr, 1, true) || dma_capable(&device, r.addr, 2, true))
		return -2;
	r = k3_dma_translate(NULL, ULONG_MAX, 2);
	if (dma_mapping_error(&device, r) != -ENOMEM)
		return -3;
	regions[0].cpu_start = 729;
	regions[0].dma_start = ULONG_MAX - 728;
	regions[0].size = 729;
	regions[1].cpu_start = ULONG_MAX - 728;
	regions[1].dma_start = 0;
	regions[1].size = 729;
	r = k3_dma_translate(regions, 1457, 1);
	if (r.failed || r.addr != ULONG_MAX)
		return -4;
	r = k3_dma_translate(regions, ULONG_MAX - 728, 729);
	if (r.failed || r.addr != 0)
		return -5;
	if (!k3_dma_translate(regions, 1457, 2).failed ||
	    !k3_dma_translate(regions, 728, 1).failed ||
	    !k3_dma_translate(regions, 729, 0).failed)
		return -6;
	device.bus_dma_limit = 1457;
	if (!dma_capable(&device, 729, 729, true) ||
	    dma_capable(&device, 729, 730, true))
		return -7;
	mask = 1000;
	if (dma_capable(&device, 1000, 2, false))
		return -8;
	regions[0].dma_start++;
	if (!k3_dma_translate(regions, 729, 1).failed)
		return -9;
	return 42;
}
