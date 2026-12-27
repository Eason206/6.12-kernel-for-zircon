// SPDX-License-Identifier: GPL-2.0
/* MT6886 PMIF for VEMC readback and the N16U touch supply. Offsets from MiCode spmi-mtk-pmif-core.c. */
#include <linux/bitfield.h>
#include <linux/iopoll.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/spmi.h>

#define SWINF2_ACC     0x880
#define SWINF2_WDATA   0x884
#define SWINF2_RDATA   0x894
#define SWINF2_VLD_CLR 0x8a4
#define SWINF2_STA     0x8a8
#define FSM_STATE      GENMASK(3, 1)
#define WFVLDCLR       6

struct mt6886_pmif {
	void __iomem *base;
	struct mutex lock;
};

/* Only allow access to the two MT6368 VIBR registers used by Goodix. */
static bool touch_supply(u8 sid, u16 addr)
{
	return sid == 5 && (addr == 0x1c31 || addr == 0x1d99);
}
static int mt6886_pmif_read(struct spmi_controller *ctrl, u8 opcode, u8 sid,
			    u16 addr, u8 *buf, size_t len)
{
	struct mt6886_pmif *pmif = spmi_controller_get_drvdata(ctrl);
	void __iomem *base = pmif->base;
	u32 val;
	int ret;

	if (opcode != SPMI_CMD_EXT_READL || len != 1 ||
	    (sid != 4 && !touch_supply(sid, addr)))
		return -EOPNOTSUPP;

	mutex_lock(&pmif->lock);
	ret = readl_poll_timeout(base + SWINF2_STA, val,
				 !FIELD_GET(FSM_STATE, val), 10, 100000);
	if (ret)
		goto out;
	writel((3U << 30) | (sid << 24) | addr, base + SWINF2_ACC);
	ret = readl_poll_timeout(base + SWINF2_STA, val,
				 FIELD_GET(FSM_STATE, val) == WFVLDCLR, 10, 100000);
	if (!ret) {
		*buf = readl(base + SWINF2_RDATA) & 0xff;
		writel(1, base + SWINF2_VLD_CLR);
	}
out:
	mutex_unlock(&pmif->lock);
	return ret;
}

static int mt6886_pmif_write(struct spmi_controller *ctrl, u8 opcode, u8 sid,
			     u16 addr, const u8 *buf, size_t len)
{
	struct mt6886_pmif *pmif = spmi_controller_get_drvdata(ctrl);
	void __iomem *base = pmif->base;
	u32 val;
	int ret;

	if (opcode != SPMI_CMD_EXT_WRITEL || len != 1 || !touch_supply(sid, addr))
		return -EOPNOTSUPP;
	/* Only the 1.8 V selector used by N16U is allowed. */
	if (addr == 0x1d99 && (buf[0] & 0xf) != 4)
		return -EINVAL;
	mutex_lock(&pmif->lock);
	ret = readl_poll_timeout(base + SWINF2_STA, val,
				 !FIELD_GET(FSM_STATE, val), 10, 100000);
	if (!ret) {
		writel(*buf, base + SWINF2_WDATA);
		writel((3U << 30) | BIT(29) | (sid << 24) | addr, base + SWINF2_ACC);
		ret = readl_poll_timeout(base + SWINF2_STA, val,
					 !FIELD_GET(FSM_STATE, val), 10, 100000);
	}
	mutex_unlock(&pmif->lock);
	return ret;
}

static int mt6886_pmif_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct spmi_controller *ctrl;
	struct mt6886_pmif *pmif;
	struct resource *res;
	u32 channel;

	if (of_property_read_u32(dev->of_node, "ap_swinf_no", &channel) ||
	    channel != 2)
		return -EINVAL;
	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "pmif");
	if (!res || resource_size(res) < SWINF2_STA + 4)
		return -EINVAL;
	ctrl = devm_spmi_controller_alloc(dev, sizeof(*pmif));
	if (IS_ERR(ctrl))
		return PTR_ERR(ctrl);
	pmif = spmi_controller_get_drvdata(ctrl);
	pmif->base = devm_ioremap_resource(dev, res);
	if (IS_ERR(pmif->base))
		return PTR_ERR(pmif->base);
	mutex_init(&pmif->lock);
	ctrl->read_cmd = mt6886_pmif_read;
	ctrl->write_cmd = mt6886_pmif_write;
	return devm_spmi_controller_add(dev, ctrl);
}

static const struct of_device_id mt6886_pmif_match[] = {
	{ .compatible = "mediatek,mt6886-spmi" },
	{}
};

static struct platform_driver mt6886_pmif_driver = {
	.probe = mt6886_pmif_probe,
	.driver = {
		.name = "mt6886-pmif",
		.of_match_table = mt6886_pmif_match,
	},
};
builtin_platform_driver(mt6886_pmif_driver);
