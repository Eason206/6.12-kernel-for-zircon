// SPDX-License-Identifier: GPL-2.0
/* MiCode zircon-t-oss drivers/tee/mitee/core.c uses SMC without an OF node.
 * Select the board transport. Upstream OP-TEE verifies UID, revision, memory
 * and capabilities. Never advertise a usable TEE on a failed probe.
 */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/property.h>


static const struct property_entry props[] = {
	PROPERTY_ENTRY_STRING("method", "smc"),
	PROPERTY_ENTRY_BOOL("xiaomi,zircon-mitee"),
	{}
};

static int __init zircon_tee_init(void)
{
	struct device_node *n;
	struct platform_device *transport;
	struct platform_device_info info = {
		.name = "optee",
		.id = PLATFORM_DEVID_AUTO,
		.properties = props,
	};

	if (!IS_BUILTIN(CONFIG_OPTEE) || !of_machine_is_compatible("mediatek,MT6886"))
		return -ENODEV;
	/* A matching SoC alone does not establish the board identity. */
	n = of_find_compatible_node(NULL, NULL, "n16u_42_02_0a_dsc_vdo,lcm");
	if (!n || !of_device_is_available(n)) {
		of_node_put(n);
		pr_info("zircon-tee: missing N16U panel, leaving SMC untouched\n");
		return -ENODEV;
	}
	of_node_put(n);
	/* Never issue SMC on HVC-only guests, even with a test DT overlay. */
	n = of_find_compatible_node(NULL, NULL, "arm,psci-1.0");
	if (!n)
		n = of_find_compatible_node(NULL, NULL, "arm,psci-0.2");
	if (!n || of_property_match_string(n, "method", "smc") < 0 ||
	    of_machine_is_compatible("linux,dummy-virt")) {
		of_node_put(n);
		pr_info("zircon-tee: no validated secure endpoint (non-SMC platform)\n");
		return -ENODEV;
	}
	of_node_put(n);
	n = of_find_compatible_node(NULL, NULL, "linaro,optee-tz");
	if (n) {
		of_node_put(n);
		return -EEXIST;
	}
	transport = platform_device_register_full(&info);
	if (IS_ERR(transport))
		return PTR_ERR(transport);
	device_lock(&transport->dev);
	if (!transport->dev.driver) {
		device_unlock(&transport->dev);
		platform_device_unregister(transport);
		pr_info("zircon-tee: no validated secure endpoint\n");
		return -ENODEV;
	}
	device_unlock(&transport->dev);
	pr_info("zircon-tee: OP-TEE transport bound, KeyMint status unknown\n");
	return 0;
}

/* OP-TEE core registers its platform driver at device_initcall. */
late_initcall(zircon_tee_init);
MODULE_LICENSE("GPL");
