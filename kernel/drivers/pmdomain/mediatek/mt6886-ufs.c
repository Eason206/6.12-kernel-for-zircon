// SPDX-License-Identifier: GPL-2.0
/* MT6886 early UFS handoff. Layout from MiCode mtk-scpsys-mt6886.c. */
#include <linux/mfd/syscon.h>
#include <linux/platform_device.h>
#include <linux/pm_domain.h>
#include <linux/regmap.h>
#include <dt-bindings/power/mt6886-power.h>

struct mt6886_ufs_domains {
	struct genpd_onecell_data provider;
	struct generic_pm_domain *domains[MT6886_SPM_POWER_DOMAIN_NR];
	struct generic_pm_domain host;
	struct generic_pm_domain phy;
};

/* Only expose domains already powered up and out of reset by firmware.
 * Do not try to repair a partial handoff with an unverified SPM sequence.
 */
static int mt6886_check_power(struct regmap *spm, unsigned int reg, bool host)
{
	unsigned int val;
	unsigned int on = BIT(31) | BIT(30) | BIT(3) | BIT(2) | BIT(0);
	unsigned int off = BIT(12) | BIT(8) | BIT(4) | BIT(1);
	int ret = regmap_read(spm, reg, &val);

	if (ret)
		return ret;
	if (host) {
		on |= BIT(6);
		off |= BIT(5);
	}
	return (val & (on | off)) == on ? 0 : -EHOSTDOWN;
}

static int mt6886_check_bus(struct device_node *np, const char *name,
			   unsigned int reg, unsigned int mask)
{
	struct regmap *map = syscon_regmap_lookup_by_phandle(np, name);
	unsigned int val;
	int ret;

	if (IS_ERR(map))
		return PTR_ERR(map);
	ret = regmap_read(map, reg, &val);
	if (ret)
		return ret;
	return val & mask ? -EHOSTDOWN : 0;
}

static int mt6886_ufs_pd_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *np = dev->of_node;
	struct regmap *spm = syscon_node_to_regmap(np);
	struct mt6886_ufs_domains *pd;
	int ret;

	if (IS_ERR(spm))
		return PTR_ERR(spm);
	ret = mt6886_check_power(spm, 0xe10, true);
	if (!ret)
		ret = mt6886_check_power(spm, 0xe14, false);
	if (!ret)
		ret = mt6886_check_bus(np, "vlpcfg", 0x220, BIT(7) | BIT(8));
	if (!ret)
		ret = mt6886_check_bus(np, "infracfg", 0xc8c, BIT(4));
	if (!ret)
		ret = mt6886_check_bus(np, "ufscfg-ao-bus", 0x5c, BIT(0));
	if (ret)
		return dev_err_probe(dev, ret, "UFS power or bus handoff incomplete\n");

	pd = devm_kzalloc(dev, sizeof(*pd), GFP_KERNEL);
	if (!pd)
		return -ENOMEM;
	pd->host.name = "ufs0_shutdown";
	pd->phy.name = "ufs0_phy";
	pd->host.flags = GENPD_FLAG_ALWAYS_ON;
	pd->phy.flags = GENPD_FLAG_ALWAYS_ON;
	pd->domains[MT6886_POWER_DOMAIN_UFS0_SHUTDOWN] = &pd->host;
	pd->domains[MT6886_POWER_DOMAIN_UFS0_PHY] = &pd->phy;
	pd->provider.domains = pd->domains;
	pd->provider.num_domains = ARRAY_SIZE(pd->domains);
	ret = pm_genpd_init(&pd->phy, NULL, false);
	if (ret)
		return ret;
	ret = pm_genpd_init(&pd->host, NULL, false);
	if (ret)
		goto remove_phy;
	ret = of_genpd_add_provider_onecell(np, &pd->provider);
	if (!ret)
		return 0;
	pm_genpd_remove(&pd->host);
remove_phy:
	pm_genpd_remove(&pd->phy);
	return ret;
}

static const struct of_device_id mt6886_ufs_pd_match[] = {
	{ .compatible = "mediatek,mt6886-scpsys" },
	{}
};

static struct platform_driver mt6886_ufs_pd = {
	.probe = mt6886_ufs_pd_probe,
	.driver = {
		.name = "mt6886-ufs-handoff",
		.of_match_table = mt6886_ufs_pd_match,
		.suppress_bind_attrs = true,
	},
};
builtin_platform_driver(mt6886_ufs_pd);
