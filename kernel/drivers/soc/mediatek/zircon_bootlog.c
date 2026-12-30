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
static int __init zircon_late(void)
{
	if (atomic_cmpxchg(&phase, 1, 2) == 1)
		record("late_init");
	return 0;
}
late_initcall_sync(zircon_late);
#endif
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Zircon boot phase and panic log markers");
