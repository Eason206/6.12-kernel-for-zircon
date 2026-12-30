// SPDX-License-Identifier: GPL-2.0
/* Hand the N16U scanout from LK to simpledrm. The tag uses little-endian
 * fields (MiCode tag_videolfb), unlike the surrounding DT cells.
 */
#include <linux/ioport.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_reserved_mem.h>
#include <linux/platform_data/simplefb.h>
#include <linux/platform_device.h>
#include <linux/unaligned.h>

#define ZIRCON_PANEL "n16u_42_02_0a_dsc_vdo_lcm_drv"
#define ZIRCON_W 1220
#define ZIRCON_H 2712
#define ZIRCON_PITCH (ALIGN(ZIRCON_W, 32) * 4)

static const struct simplefb_platform_data lkfb = {
	.width = ZIRCON_W,
	.height = ZIRCON_H,
	.stride = ZIRCON_PITCH,
	.format = "a8r8g8b8",
};

static int __init zircon_lkfb_init(void)
{
	struct device_node *node;
	struct reserved_mem *memory;
	struct platform_device *fb;
	const u8 *tag;
	struct resource res;
	u64 base;
	u32 len;
	int bytes;

	if (!of_machine_is_compatible("mediatek,MT6886") || !of_chosen)
		return 0;
	tag = of_get_property(of_chosen, "atag,videolfb", &bytes);
	if (!tag || bytes < 20 + (int)sizeof(ZIRCON_PANEL) ||
	    get_unaligned_le32(tag + 8) != 1 ||
	    memcmp(tag + 20, ZIRCON_PANEL, sizeof(ZIRCON_PANEL)))
		return 0;

	base = get_unaligned_le64(tag);
	len = get_unaligned_le32(tag + 16);
	if (!base || !PAGE_ALIGNED(base) || len < ZIRCON_H * ZIRCON_PITCH ||
	    base > U64_MAX - len)
		return -EINVAL;

	struct device_node *reserved __free(device_node) =
		of_find_node_by_path("/reserved-memory");
	if (!reserved)
		return -ENODEV;
	for_each_available_child_of_node(reserved, node) {
		if (!of_device_is_compatible(node, "mediatek,framebuffer"))
			continue;
		memory = of_reserved_mem_lookup(node);
		if (memory && memory->base == base && memory->size == len &&
		    of_property_read_bool(node, "no-map") &&
		    !of_address_to_resource(node, 0, &res) &&
		    res.start == base && resource_size(&res) == len)
			break;
	}
	if (!node) {
		pr_warn("zircon-lkfb: no matching no-map framebuffer reservation\n");
		return -EINVAL;
	}
	of_node_put(node);
	/* Export only one frame. Do not touch DSI, DSC, backlight or regulators. */
	res = (struct resource)DEFINE_RES_MEM(base, ZIRCON_H * ZIRCON_PITCH);
	fb = platform_device_register_resndata(NULL, "simple-framebuffer",
			PLATFORM_DEVID_AUTO, &res, 1, &lkfb, sizeof(lkfb));
	if (IS_ERR(fb))
		return PTR_ERR(fb);
	pr_info("zircon-lkfb: N16U %ux%u, pitch %u\n", lkfb.width, lkfb.height,
		lkfb.stride);
	return 0;
}
device_initcall(zircon_lkfb_init);
