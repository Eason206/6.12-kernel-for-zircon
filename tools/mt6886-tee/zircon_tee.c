// SPDX-License-Identifier: GPL-2.0
/* MiCode zircon-t-oss drivers/tee/mitee/core.c uses SMC without an OF node.
 * Supply only the conduit. Upstream OP-TEE verifies UID, revision, memory
 * and capabilities. Never advertise a usable TEE on a failed probe.
 */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/property.h>

static struct platform_device *transport;
static const struct property_entry props[] = {
	PROPERTY_ENTRY_STRING("method", "smc"),
	{}
};

static int __init zircon_tee_init(void)
{
	struct device_node *n;
	struct platform_device_info info = {
		.name = "optee",
		.id = PLATFORM_DEVID_AUTO,
		.properties = props,
	};

	if (!of_machine_is_compatible("mediatek,MT6886"))
		return -ENODEV;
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
	return 0;
}

static void __exit zircon_tee_exit(void)
{
	platform_device_unregister(transport);
}
module_init(zircon_tee_init);
module_exit(zircon_tee_exit);
MODULE_SOFTDEP("pre: tee optee");
MODULE_LICENSE("GPL");
