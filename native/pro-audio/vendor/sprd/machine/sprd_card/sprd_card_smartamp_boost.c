// SPDX-License-Identifier: GPL-2.0-only
/*
 * Unisoc audio sound card smartamp boost driver
 *
 * Copyright (C) 2024 Unisoc, Inc.
 */

#include "sprd-asoc-debug.h"
#define pr_fmt(fmt) pr_sprd_fmt("BOARD")""fmt

#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include "sprd_card.h"

static const char * const smartamp_boost_texts[] = {
	"Bypass", "5V"
};
static const struct soc_enum smartamp_boost_enum =
	SOC_ENUM_SINGLE_VIRT(ARRAY_SIZE(smartamp_boost_texts),
						smartamp_boost_texts);

static int smartamp_boost_get(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_card *card = snd_kcontrol_chip(kcontrol);
	struct sprd_card_data *mdata = snd_soc_card_get_drvdata(card);
	struct smartamp_boost_data *spec_data = &mdata->boost_data;

	if (!spec_data) {
		pr_err("%s, Board special data is NULL!\n", __func__);
		return -EINVAL;
	}

	ucontrol->value.enumerated.item[0] = spec_data->boost_mode;

	return 0;
}

static int smartamp_boost_set(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	struct snd_soc_card *card = snd_kcontrol_chip(kcontrol);
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	struct sprd_card_data *mdata = snd_soc_card_get_drvdata(card);
	struct smartamp_boost_data *spec_data = &mdata->boost_data;
	int item = ucontrol->value.enumerated.item[0];

	if (!spec_data) {
		pr_err("%s, Board special data is NULL!\n", __func__);
		return -EINVAL;
	}

	if (item > e->items) {
		pr_err("Invalid item(%d) for hp sel\n", item);
		return -EINVAL;
	}

	pr_debug("smartamp boost mode: '%s'\n", texts->texts[item]);
	spec_data->boost_mode = item;
	gpio_set_value(spec_data->gpios[SMARTAMP_BOOST_GPIO_MADE], !!item);

	return 0;
}

static const struct snd_kcontrol_new smartamp_boost_controls[] = {
	SOC_ENUM_EXT("SmartAmp Boost", smartamp_boost_enum, smartamp_boost_get,
				smartamp_boost_set),
};

int smartamp_boost_control_add(struct snd_soc_card *card)
{
	int ret = 0;

	ret = snd_soc_add_card_controls(card, smartamp_boost_controls,
			ARRAY_SIZE(smartamp_boost_controls));
	if (ret < 0) {
		pr_err("%s, cannot add control\n", __func__);
		return ret;
	}
	pr_info("%s, add control success\n", __func__);

	return ret;
}
EXPORT_SYMBOL(smartamp_boost_control_add);

int sprd_asoc_card_parse_smartamp_boost(struct device *dev,
				  struct smartamp_boost_data *boost_data)
{
	int ret, i, index;
	unsigned long flags;
	const char *smartamp_boost_name = "sprd,smartamp-boost-names";
	const char *smartamp_boost_gpios = "sprd,smartamp-boost-gpios";
	struct device_node *np = dev->of_node;
	struct gpio_index_name {
		int index;
		const char *name;
	} gpio_maps[] = {
		{SMARTAMP_BOOST_GPIO_ENABLE, "boost_enable"},
		{SMARTAMP_BOOST_GPIO_MADE, "boost_mode"},
	};

	if (!boost_data) {
		pr_err("Board special data is NULL!\n");
		return -EINVAL;
	}
	if (of_property_read_bool(np, smartamp_boost_name)) {
		/* Parse gpios. */
		for (i = 0; i < ARRAY_SIZE(gpio_maps); i++) {
			const char *name = gpio_maps[i].name;

			index = of_property_match_string(np,
						smartamp_boost_name, name);
			if (index < 0) {
				pr_err("No match found for '%s' gpio!\n", name);
				return index;
			}
			ret = of_get_named_gpio(np, smartamp_boost_gpios, index);
			if (ret < 0) {
				pr_err("Get gpio for '%s' failed(%d)!\n",
					name, ret);
				return ret;
			}
			boost_data->gpios[gpio_maps[i].index] = (u32)ret;
			if (gpio_maps[i].index == SMARTAMP_BOOST_GPIO_ENABLE)
				flags = GPIOF_OUT_INIT_HIGH;
			else
				flags = GPIOF_OUT_INIT_LOW;
			ret = devm_gpio_request_one(dev, ret, flags, name);
			if (ret < 0) {
				pr_err("Gpio '%s' request failed(%d)!\n",
					name, ret);
				return ret;
			}
		}
	}
	return 0;
}
EXPORT_SYMBOL(sprd_asoc_card_parse_smartamp_boost);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("ASoC SPRD sound card smartamp boost");
