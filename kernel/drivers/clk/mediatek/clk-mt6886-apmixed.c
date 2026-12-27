// SPDX-License-Identifier: GPL-2.0
/* MT6886 firmware-owned PLL readback. Register layout from MiCode zircon-t-oss. */
#include <linux/clk-provider.h>
#include <linux/mfd/syscon.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <dt-bindings/clock/mt6886-clk.h>

struct mt6886_pll {
	struct clk_hw hw;
	struct regmap *map;
	unsigned int con1;
	bool audio;
};

/* 8 integer bits. The audio PLLs have a separate 32-bit PCW in CON2.
 * Do not write power, tuner, rate or hardware voter registers here.
 */
static unsigned long mt6886_rate(struct clk_hw *hw, unsigned long parent)
{
	struct mt6886_pll *pll = container_of(hw, struct mt6886_pll, hw);
	unsigned int val, pcw, shift;

	if (regmap_read(pll->map, pll->con1, &val))
		return 0;
	shift = (val >> 24) & 7;
	if (pll->audio) {
		if (regmap_read(pll->map, pll->con1 + 4, &pcw))
			return 0;
		shift += 24;
	} else {
		pcw = val & GENMASK(21, 0);
		shift += 14;
	}
	return DIV_ROUND_UP_ULL((u64)parent * pcw, BIT(shift));
}

static const struct clk_ops mt6886_pll_ops = {
	.recalc_rate = mt6886_rate,
};

static const struct {
	const char *name;
	unsigned int con1;
	bool audio;
} layout[CLK_APMIXED_NR_CLK] = {
	[CLK_APMIXED_MAINPLL] = { "mainpll", 0x354 },
	[CLK_APMIXED_UNIVPLL] = { "univpll", 0x30c },
	[CLK_APMIXED_MSDCPLL] = { "msdcpll", 0x364 },
	[CLK_APMIXED_MMPLL] = { "mmpll", 0x3a4 },
	[CLK_APMIXED_ADSPPLL] = { "adsppll", 0x384 },
	[CLK_APMIXED_UFSPLL] = { "ufspll", 0x24c },
	[CLK_APMIXED_APLL1] = { "apll1", 0x32c, true },
	[CLK_APMIXED_APLL2] = { "apll2", 0x340, true },
	[CLK_APMIXED_MPLL] = { "mpll", 0x394 },
	[CLK_APMIXED_EMIPLL] = { "emipll", 0x3b4 },
	[CLK_APMIXED_IMGPLL] = { "imgpll", 0x374 },
};

static int mt6886_apmixed_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct regmap *map = syscon_node_to_regmap(dev->of_node);
	const char *parent = "clk26m";
	struct clk_hw_onecell_data *data;
	struct mt6886_pll *plls;
	int i, ret;

	if (IS_ERR(map))
		return PTR_ERR(map);
	data = devm_kzalloc(dev, struct_size(data, hws, ARRAY_SIZE(layout)), GFP_KERNEL);
	plls = devm_kcalloc(dev, ARRAY_SIZE(layout), sizeof(*plls), GFP_KERNEL);
	if (!data || !plls)
		return -ENOMEM;
	data->num = ARRAY_SIZE(layout);
	for (i = 0; i < data->num; i++) {
		struct clk_init_data init = {
			.name = layout[i].name,
			.ops = &mt6886_pll_ops,
			.parent_names = &parent,
			.num_parents = 1,
			.flags = CLK_GET_RATE_NOCACHE,
		};

		plls[i].hw.init = &init;
		plls[i].map = map;
		plls[i].con1 = layout[i].con1;
		plls[i].audio = layout[i].audio;
		ret = devm_clk_hw_register(dev, &plls[i].hw);
		if (ret)
			return ret;
		data->hws[i] = &plls[i].hw;
	}
	return devm_of_clk_add_hw_provider(dev, of_clk_hw_onecell_get, data);
}

static const struct of_device_id mt6886_apmixed_match[] = {
	{ .compatible = "mediatek,mt6886-apmixedsys" },
	{}
};

static struct platform_driver mt6886_apmixed = {
	.probe = mt6886_apmixed_probe,
	.driver = {
		.name = "mt6886-apmixed",
		.of_match_table = mt6886_apmixed_match,
	},
};
builtin_platform_driver(mt6886_apmixed);
