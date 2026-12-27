// SPDX-License-Identifier: GPL-2.0
/* MT6363 VEMC firmware handoff. Register definitions and voltage table
 * from MediaTek's mt6363-regulator.c and mt6363-regulator.h on zircon-t-oss.
 */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include <linux/regulator/of_regulator.h>
#include <linux/spmi.h>

#define MT6363_TOP_TRAP   0x0036
#define MT6363_VEMC_VOSEL 0x1b40
#define MT6363_VEMC_CTRL  0x1c23

static const unsigned int mt6363_voltages[] = {
	1200000, 1300000, 1500000, 1700000, 1800000, 2000000, 2500000, 2600000,
	2700000, 2800000, 2900000, 3000000, 3100000, 3300000, 3400000, 3500000,
};

static int mt6363_vemc_enabled(struct spmi_device *sdev)
{
	u8 value;
	int ret = spmi_ext_register_readl(sdev, MT6363_VEMC_CTRL, &value, 1);

	return ret ? ret : value & BIT(0);
}

static int mt6363_is_enabled(struct regulator_dev *rdev)
{
	return mt6363_vemc_enabled(rdev_get_drvdata(rdev));
}

static int mt6363_vemc_sel(struct regulator_dev *rdev)
{
	struct spmi_device *sdev = rdev_get_drvdata(rdev);
	u8 trap, sel;
	int ret;

	ret = spmi_ext_register_readl(sdev, MT6363_TOP_TRAP, &trap, 1);
	if (ret)
		return ret;
	if (trap > 1)
		return -EINVAL;
	ret = spmi_ext_register_readl(sdev, MT6363_VEMC_VOSEL, &sel, 1);
	if (ret)
		return ret;
	return (sel >> (4 * trap)) & 0xf;
}

static const struct regulator_ops mt6363_ops = {
	.is_enabled = mt6363_is_enabled,
	.get_voltage_sel = mt6363_vemc_sel,
	.list_voltage = regulator_list_voltage_table,
};

static const struct regulator_desc mt6363_vemc = {
	.name = "VEMC",
	.type = REGULATOR_VOLTAGE,
	.owner = THIS_MODULE,
	.ops = &mt6363_ops,
	.n_voltages = ARRAY_SIZE(mt6363_voltages),
	.volt_table = mt6363_voltages,
};

static int mt6363_probe(struct spmi_device *sdev)
{
	struct device *dev = &sdev->dev;
	struct regulator_config cfg = { .dev = dev, .driver_data = sdev };
	struct regulator_dev *rdev;
	struct device_node *regs;
	int ret;

	if (sdev->usid != 4)
		return -ENODEV;
	regs = of_get_child_by_name(dev->of_node, "regulators");
	if (!regs)
		return -ENODEV;
	cfg.of_node = of_get_child_by_name(regs, "vemc");
	of_node_put(regs);
	if (!cfg.of_node)
		return -ENODEV;
	cfg.init_data = of_get_regulator_init_data(dev, cfg.of_node, &mt6363_vemc);
	if (!cfg.init_data || !cfg.init_data->constraints.always_on) {
		ret = -EINVAL;
		goto put;
	}
	ret = mt6363_vemc_enabled(sdev);
	if (ret <= 0) {
		ret = dev_err_probe(dev, ret ?: -EHOSTDOWN, "VEMC unavailable\n");
		goto put;
	}
	rdev = devm_regulator_register(dev, &mt6363_vemc, &cfg);
	ret = PTR_ERR_OR_ZERO(rdev);
put:
	of_node_put(cfg.of_node);
	return ret;
}

static const struct of_device_id mt6363_match[] = {
	{ .compatible = "mediatek,mt6363" },
	{}
};
static struct spmi_driver mt6363_driver = {
	.probe = mt6363_probe,
	.driver = {
		.name = "mt6363-vemc-ro",
		.of_match_table = mt6363_match,
	},
};
module_spmi_driver(mt6363_driver);
MODULE_LICENSE("GPL");
