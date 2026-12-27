// SPDX-License-Identifier: GPL-2.0
/* MT6368 VIBR is named iovdd on the N16U touch node. Register offsets and
 * selector 4 from MiCode mt6368-regulator.h / ldo_volt_table1.
 */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regmap.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/of_regulator.h>
#include <linux/spmi.h>

#define VIBR_CTRL 0x1c31
#define VIBR_VSEL 0x1d99
#define VIBR_1V8 4

static int mt6368_touch_enable(struct regulator_dev *rdev)
{
	unsigned int val;
	int ret = regmap_read(rdev->regmap, VIBR_CTRL, &val);

	if (ret)
		return ret;
	if (!(val & BIT(0))) {
		ret = regmap_update_bits(rdev->regmap, VIBR_VSEL, 0xf, VIBR_1V8);
		if (ret)
			return ret;
	}
	ret = regmap_read(rdev->regmap, VIBR_VSEL, &val);
	if (ret || (val & 0xf) != VIBR_1V8)
		return ret ?: -ERANGE;
	return regulator_enable_regmap(rdev);
}

static const struct regulator_ops vibr_ops = {
	.enable = mt6368_touch_enable,
	.disable = regulator_disable_regmap,
	.is_enabled = regulator_is_enabled_regmap,
};

static const struct regulator_desc vibr = {
	.name = "VIBR",
	.owner = THIS_MODULE,
	.type = REGULATOR_VOLTAGE,
	.ops = &vibr_ops,
	.enable_reg = VIBR_CTRL,
	.enable_mask = BIT(0),
	.n_voltages = 1,
	.fixed_uV = 1800000,
};

static const struct regmap_config mt6368_regs = {
	.reg_bits = 16,
	.val_bits = 8,
	.max_register = VIBR_VSEL,
};

static int mt6368_touch_probe(struct spmi_device *sdev)
{
	struct device *dev = &sdev->dev;
	struct regulator_config cfg = { .dev = dev };
	struct device_node *regs __free(device_node) =
		of_get_child_by_name(dev->of_node, "regulators");
	struct device_node *supply __free(device_node) =
		regs ? of_get_child_by_name(regs, "vibr") : NULL;
	struct device_node *touch __free(device_node) =
		of_find_compatible_node(NULL, NULL, "goodix,9916r-spi");
	struct device_node *io __free(device_node) =
		touch ? of_parse_phandle(touch, "iovdd-supply", 0) : NULL;
	unsigned int val;
	int ret;

	if (!supply || io != supply || sdev->usid != 5 ||
	    !of_machine_is_compatible("mediatek,MT6886"))
		return -ENODEV;
	cfg.regmap = devm_regmap_init_spmi_ext(sdev, &mt6368_regs);
	if (IS_ERR(cfg.regmap))
		return PTR_ERR(cfg.regmap);
	ret = regmap_read(cfg.regmap, VIBR_CTRL, &val);
	if (ret)
		return ret;
	if (val & BIT(0)) {
		ret = regmap_read(cfg.regmap, VIBR_VSEL, &val);
		if (ret || (val & 0xf) != VIBR_1V8)
			return dev_err_probe(dev, ret ?: -ERANGE, "unexpected VIBR voltage\n");
	}
	cfg.of_node = supply;
	cfg.init_data = of_get_regulator_init_data(dev, supply, &vibr);
	if (!cfg.init_data)
		return -EINVAL;
	return PTR_ERR_OR_ZERO(devm_regulator_register(dev, &vibr, &cfg));
}

static const struct of_device_id touch_match[] = {
	{ .compatible = "mediatek,mt6368" },
	{}
};

static struct spmi_driver touch_supply_driver = {
	.probe = mt6368_touch_probe,
	.driver = {
		.name = "mt6368-n16u-vibr",
		.of_match_table = touch_match,
	},
};
module_spmi_driver(touch_supply_driver);
MODULE_LICENSE("GPL");
