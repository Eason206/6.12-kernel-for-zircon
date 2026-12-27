// SPDX-License-Identifier: GPL-2.0-or-later
/* QEMU-only test. Compile the patched Berlin parser in this translation unit
 * so that test hooks do not become part of the production driver's ABI.
 */
#define goodix_berlin_probe zircon_fixture_probe
#define goodix_berlin_groups zircon_fixture_groups
#define goodix_berlin_pm_ops zircon_fixture_pm_ops
#include "goodix_berlin_core.c"

static int __init zircon_test_init(void)
{
	struct goodix_berlin_core cd = { .n16u = true };
	struct input_id id = { .bustype = BUS_SPI };
	struct input_mt_slot *slot;
	struct goodix_berlin_touch *contacts = (void *)cd.event.data;
	u8 info[256] = {};
	unsigned int offset = 2 + sizeof(struct goodix_berlin_ic_info_version) +
		sizeof(struct goodix_berlin_ic_info_feature) + 4 + 5;
	struct goodix_berlin_ic_info_misc *misc = (void *)&info[offset];
	unsigned int sum = 0, i;
	int ret;

	if (!of_machine_is_compatible("linux,dummy-virt"))
		return -ENODEV;
	cd.dev = root_device_register("zircon-qemu-touch");
	if (IS_ERR(cd.dev))
		return PTR_ERR(cd.dev);
	misc->point_struct_len = cpu_to_le16(8);
	misc->touch_data_addr = cpu_to_le32(0x12340);
	offset += sizeof(*misc) + 24;
	put_unaligned_le16(19520, info + offset);
	put_unaligned_le16(43392, info + offset + 2);
	ret = goodix_berlin_parse_ic_info(&cd, info, sizeof(info));
	if (ret || cd.touch_data_addr != 0x12340 || cd.max_x != 19520 || cd.max_y != 43392) {
		ret = -EINVAL;
		goto done;
	}
	ret = goodix_berlin_input_dev_config(&cd, &id);
	if (ret)
		goto done;
	ret = -EINVAL;
	if (input_abs_get_max(cd.input_dev, ABS_MT_POSITION_X) != 19520 ||
	    input_abs_get_max(cd.input_dev, ABS_MT_POSITION_Y) != 43392)
		goto done;
	slot = cd.input_dev->mt->slots;
	cd.event.hdr.request_type = 2;
	contacts[0].status = 0x10;
	contacts[0].x = cpu_to_le16(9760);
	contacts[0].y = cpu_to_le16(21696);
	contacts[0].w = cpu_to_le16(3);
	contacts[1].status = 0x70;
	contacts[1].x = cpu_to_le16(19519);
	contacts[1].y = cpu_to_le16(43391);
	contacts[1].w = cpu_to_le16(8);
	for (i = 0; i < 16; i++)
		sum += cd.event.data[i];
	put_unaligned_le16(sum, cd.event.data + 16);
	goodix_berlin_touch_handler(&cd);
	if (!input_mt_is_active(&slot[1]) || !input_mt_is_active(&slot[7]) ||
	    input_mt_get_value(&slot[1], ABS_MT_POSITION_X) != 9760 ||
	    input_mt_get_value(&slot[1], ABS_MT_POSITION_Y) != 21696 ||
	    input_mt_get_value(&slot[7], ABS_MT_POSITION_X) != 19519 ||
	    input_mt_get_value(&slot[7], ABS_MT_POSITION_Y) != 43391)
		goto done;
	cd.event.data[2] ^= 1;
	if (goodix_berlin_checksum_valid(cd.event.data, 18))
		goto done;
	cd.event.hdr.request_type = 0;
	goodix_berlin_touch_handler(&cd);
	if (input_mt_is_active(&slot[1]) || input_mt_is_active(&slot[7]))
		goto done;
	pr_info("N16U_TEST ranges=19520x43392 contacts=2 release=ok crc=ok\n");
	ret = 0;
done:
	root_device_unregister(cd.dev);
	return ret;
}
module_init(zircon_test_init);
