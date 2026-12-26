/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Unisoc audio sound card driver
 *
 * Copyright (C) 2024 Unisoc, Inc.
 */

#ifndef __SPRD_CARD_H
#define __SPRD_CARD_H

#include <sound/soc.h>
#include <sound/control.h>
#include "sprd-asoc-card-utils.h"

#define ASOC_SPRD_PRT_NUM(array) { \
		.p.ptr = array, \
		.num = ARRAY_SIZE(array), \
	}

struct sprd_array_size {
	const void *ptr;
	size_t size;
};

int sprd_asoc_board_controls_probe(void);
int sprd_asoc_board_controls_late_probe(struct snd_soc_card *card);
void sprd_asoc_board_controls_shutdown(struct platform_device *pdev);

int sprd_asoc_card_parse_gpio_hook(struct device *dev);
/*zte add it for audio begin*/
int zte_asoc_card_parse_iic_pa_hook(struct device *dev);
/*zte add it for audio end*/
int sprd_asoc_card_ext_hook_free_gpio(struct device *dev);

int sprd_asoc_card_parse_smartamp_boost(struct device *dev,
				  struct smartamp_boost_data *boost_data);
int smartamp_boost_control_add(struct snd_soc_card *card);

extern struct sprd_array_size sprd_asoc_card_widgets;
extern struct sprd_array_size sprd_asoc_card_controls;

#endif /* __SPRD_CARD_H */
