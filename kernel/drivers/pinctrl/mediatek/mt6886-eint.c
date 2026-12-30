// SPDX-License-Identifier: GPL-2.0
/* Bank layout and register offsets from MiCode zircon-t-oss mtk-eint.c.
 * Single-edge and level IRQs only. No wake, debounce or dual-edge emulation.
 */
#include <linux/irqchip/chained_irq.h>
#include <linux/irqdomain.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include "pinctrl-paris.h"
#include "mt6886-eint.h"

#define BANKS 5
#define LINES 243
#define WORDS 2
#define E_STAT 0x000
#define E_ACK 0x040
#define E_MASK_SET 0x0c0
#define E_MASK_CLR 0x100
#define E_SENS_SET 0x180
#define E_SENS_CLR 0x1c0
#define E_POL_SET 0x340
#define E_POL_CLR 0x380
#define E_DOM_EN 0x400

struct eint_line {
	void __iomem *word;
	u32 bit;
};

struct eint_bank {
	void __iomem *base;
	u32 valid[WORDS];
	u16 hwirq[WORDS * 32];
};

struct mt6886_eint {
	struct mtk_pinctrl *hw;
	struct irq_domain *domain;
	struct eint_bank bank[BANKS];
	struct eint_line line[LINES];
};

static void eint_write(struct irq_data *d, unsigned int reg)
{
	struct mt6886_eint *e = irq_data_get_irq_chip_data(d);
	struct eint_line *line = &e->line[d->hwirq];

	writel(line->bit, line->word + reg);
}

static void eint_mask(struct irq_data *d) { eint_write(d, E_MASK_SET); }
static void eint_unmask(struct irq_data *d) { eint_write(d, E_MASK_CLR); }
static void eint_ack(struct irq_data *d) { eint_write(d, E_ACK); }

static int eint_set_type(struct irq_data *d, unsigned int type)
{
	switch (type) {
	case IRQ_TYPE_EDGE_FALLING:
	case IRQ_TYPE_EDGE_RISING:
		eint_write(d, E_SENS_CLR);
		irq_set_handler_locked(d, handle_edge_irq);
		break;
	case IRQ_TYPE_LEVEL_LOW:
	case IRQ_TYPE_LEVEL_HIGH:
		eint_write(d, E_SENS_SET);
		irq_set_handler_locked(d, handle_level_irq);
		break;
	default:
		return -EINVAL;
	}
	eint_write(d, type & (IRQ_TYPE_LEVEL_LOW | IRQ_TYPE_EDGE_FALLING) ?
		   E_POL_CLR : E_POL_SET);
	return 0;
}

static int eint_request(struct irq_data *d)
{
	struct mt6886_eint *e = irq_data_get_irq_chip_data(d);
	struct mtk_pinctrl *hw = e->hw;
	const struct mtk_pin_desc *pin;
	int ret;

	if (d->hwirq >= hw->soc->npins)
		return 0; /* dedicated interrupt input */
	pin = &hw->soc->pins[d->hwirq];
	ret = gpiochip_lock_as_irq(&hw->chip, d->hwirq);
	if (ret)
		return ret;
	ret = mtk_hw_set_value(hw, pin, PINCTRL_PIN_REG_MODE, pin->eint.eint_m);
	if (!ret)
		ret = mtk_hw_set_value(hw, pin, PINCTRL_PIN_REG_DIR, MTK_INPUT);
	if (!ret) {
		ret = mtk_hw_set_value(hw, pin, PINCTRL_PIN_REG_SMT, MTK_ENABLE);
		if (ret == -ENOTSUPP)
			ret = 0;
	}
	if (ret)
		gpiochip_unlock_as_irq(&hw->chip, d->hwirq);
	return ret;
}

static void eint_release(struct irq_data *d)
{
	struct mt6886_eint *e = irq_data_get_irq_chip_data(d);

	if (d->hwirq < e->hw->soc->npins)
		gpiochip_unlock_as_irq(&e->hw->chip, d->hwirq);
}

static struct irq_chip mt6886_irqchip = {
	.name = "mt6886-eint",
	.irq_mask = eint_mask,
	.irq_unmask = eint_unmask,
	.irq_ack = eint_ack,
	.irq_set_type = eint_set_type,
	.irq_request_resources = eint_request,
	.irq_release_resources = eint_release,
	.flags = IRQCHIP_SET_TYPE_MASKED,
};

static int eint_map(struct irq_domain *domain, unsigned int irq, irq_hw_number_t line)
{
	struct mt6886_eint *e = domain->host_data;

	if (line >= LINES || !e->line[line].word)
		return -EINVAL;
	irq_set_chip_data(irq, e);
	irq_set_chip_and_handler(irq, &mt6886_irqchip, handle_level_irq);
	return 0;
}

static const struct irq_domain_ops mt6886_domain_ops = {
	.map = eint_map,
	.xlate = irq_domain_xlate_twocell,
};

static void eint_handler(struct irq_desc *desc)
{
	struct mt6886_eint *e = irq_desc_get_handler_data(desc);
	struct irq_chip *chip = irq_desc_get_chip(desc);
	int b, w;

	chained_irq_enter(chip, desc);
	for (b = 0; b < BANKS; b++) {
		struct eint_bank *bank = &e->bank[b];

		for (w = 0; w < WORDS; w++) {
			void __iomem *word = bank->base + w * 4;
			u32 pending;

			if (!bank->valid[w])
				continue;
			pending = readl(word + E_STAT) & bank->valid[w];
			while (pending) {
				int bit = __ffs(pending);
				u16 line = bank->hwirq[w * 32 + bit];

				if (generic_handle_domain_irq(e->domain, line)) {
					writel(BIT(bit), word + E_MASK_SET);
					writel(BIT(bit), word + E_ACK);
				}
				pending &= ~BIT(bit);
			}
		}
	}
	chained_irq_exit(chip, desc);
}

int mt6886_to_irq(struct gpio_chip *chip, unsigned int offset)
{
	struct mtk_pinctrl *hw = gpiochip_get_data(chip);
	struct irq_domain *domain = irq_find_host(hw->dev->of_node);
	unsigned int irq;

	if (!domain)
		return -EPROBE_DEFER;
	if (offset >= hw->soc->npins || hw->soc->pins[offset].eint.eint_n != offset)
		return -ENXIO;
	irq = irq_create_mapping(domain, offset);
	return irq ? (int)irq : -ENXIO;
}

static int eint_routes(struct mt6886_eint *e, struct device_node *np)
{
	const __be32 *cells;
	int len, i;
	u32 banks, lines;

	if (of_property_read_u32(np, "mediatek,instance-num", &banks) || banks != BANKS ||
	    of_property_read_u32(np, "mediatek,total-pin-number", &lines) || lines != LINES)
		return -EINVAL;
	cells = of_get_property(np, "mediatek,pins", &len);
	if (!cells || len <= 0 || len % 16 || len > LINES * 16)
		return -EINVAL;
	for (i = 0; i < len / 16; i++, cells += 4) {
		u32 id = be32_to_cpup(cells);
		u32 b = be32_to_cpup(cells + 1);
		u32 idx = be32_to_cpup(cells + 2);
		u32 w = idx / 32;
		u32 mask = BIT(idx % 32);

		if (id >= LINES || b >= BANKS || w >= WORDS ||
		    e->line[id].word || (e->bank[b].valid[w] & mask))
			return -EINVAL;
		if (id < e->hw->soc->npins && e->hw->soc->pins[id].eint.eint_n != id)
			return -EINVAL;
		e->line[id].word = e->bank[b].base + w * 4;
		e->line[id].bit = mask;
		e->bank[b].valid[w] |= mask;
		e->bank[b].hwirq[idx] = id;
	}
	return len / 16;
}

int mt6886_eint_init(struct mtk_pinctrl *hw)
{
	struct device *dev = hw->dev;
	struct device_node *np __free(device_node) =
		of_parse_phandle(dev->of_node, "mediatek,eint", 0);
	struct mt6886_eint *e;
	int i, w, irq, count;

	if (!np || !of_device_is_compatible(np, "mediatek,mt6983-eint"))
		return -ENODEV;
	e = devm_kzalloc(dev, sizeof(*e), GFP_KERNEL);
	if (!e)
		return -ENOMEM;
	e->hw = hw;
	for (i = 0; i < BANKS; i++) {
		struct resource res;

		if (of_address_to_resource(np, i, &res) || resource_size(&res) < 0x408)
			return -EINVAL;
		e->bank[i].base = devm_ioremap_resource(dev, &res);
		if (IS_ERR(e->bank[i].base))
			return PTR_ERR(e->bank[i].base);
	}
	count = eint_routes(e, np);
	if (count < 0)
		return count;
	irq = of_irq_get(np, 0);
	if (irq <= 0)
		return irq ?: -EINVAL;
	e->domain = irq_domain_create_linear(dev_fwnode(dev), LINES, &mt6886_domain_ops, e);
	if (!e->domain)
		return -ENOMEM;
	for (i = 0; i < BANKS; i++) {
		for (w = 0; w < WORDS; w++) {
			void __iomem *word = e->bank[i].base + w * 4;
			u32 valid = e->bank[i].valid[w];

			if (!valid)
				continue;
			writel(valid, word + E_MASK_SET);
			writel(readl(word + E_DOM_EN) | valid, word + E_DOM_EN);
		}
	}
	irq_set_chained_handler_and_data(irq, eint_handler, e);
	dev_info(dev, "MT6886 EINT: %d routes across %d banks\n", count, BANKS);
	return 0;
}
