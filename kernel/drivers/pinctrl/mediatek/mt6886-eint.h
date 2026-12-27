/* SPDX-License-Identifier: GPL-2.0 */
#ifndef MT6886_EINT_H
#define MT6886_EINT_H
int mt6886_eint_init(struct mtk_pinctrl *hw);
int mt6886_to_irq(struct gpio_chip *chip, unsigned int offset);
#endif
