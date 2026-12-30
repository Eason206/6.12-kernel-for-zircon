// SPDX-License-Identifier: GPL-2.0
/* Passive boot breadcrumbs. Never mark an Android slot or write partitions. */
#include <linux/init.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/panic_notifier.h>
#include <linux/reboot.h>
#include <linux/ktime.h>

static atomic_t phase = ATOMIC_INIT(0);

static void record(const char *event)
{
	pr_emerg("zircon_bootlog event=%s phase=%d uptime_ms=%lld\n",
		 event, atomic_read(&phase), ktime_to_ms(ktime_get_boottime()));
}

static int panic_seen(struct notifier_block *nb, unsigned long action, void *p)
{
	record("panic");
	return NOTIFY_DONE;
}

static int reboot_seen(struct notifier_block *nb, unsigned long action, void *p)
{
	record(action == SYS_POWER_OFF ? "poweroff" : "reboot");
	return NOTIFY_DONE;
}

static struct notifier_block panic_nb = { .notifier_call = panic_seen };
static struct notifier_block reboot_nb = { .notifier_call = reboot_seen };

static void __maybe_unused unregister_log(void)
{
	unregister_reboot_notifier(&reboot_nb);
	atomic_notifier_chain_unregister(&panic_notifier_list, &panic_nb);
}

static int __init register_log(void)
{
	int ret;

	if (!of_machine_is_compatible("mediatek,MT6886"))
		return -ENODEV;
	ret = atomic_notifier_chain_register(&panic_notifier_list, &panic_nb);
	if (ret)
		return ret;
	ret = register_reboot_notifier(&reboot_nb);
	if (ret) {
		atomic_notifier_chain_unregister(&panic_notifier_list, &panic_nb);
		return ret;
	}
	atomic_set(&phase, 1);
	record("registered");
	return 0;
}

#ifdef MODULE
module_init(register_log);
module_exit(unregister_log);
#else
core_initcall(register_log);
/* Like xaga's stage trace, but leave persistence to the pstore backend.
 * Never assume that two MTK boards reserve the same physical region.
 */
static int __init stage(int id, const char *name)
{
	if (atomic_cmpxchg(&phase, id - 1, id) == id - 1)
		record(name);
	return 0;
}

static int __init zircon_postcore(void) { return stage(2, "postcore"); }
static int __init zircon_arch(void) { return stage(3, "arch"); }
static int __init zircon_subsys(void) { return stage(4, "subsys"); }
static int __init zircon_fs(void) { return stage(5, "fs"); }
static int __init zircon_device(void) { return stage(6, "device"); }
static int __init zircon_late(void) { return stage(7, "late_init"); }

postcore_initcall_sync(zircon_postcore);
arch_initcall_sync(zircon_arch);
subsys_initcall_sync(zircon_subsys);
fs_initcall_sync(zircon_fs);
device_initcall_sync(zircon_device);
late_initcall_sync(zircon_late);
#endif
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Zircon boot phase and panic log markers");
