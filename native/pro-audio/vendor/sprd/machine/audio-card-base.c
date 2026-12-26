/*
 * Unisoc audio card driver
 *
 * SPDX-FileCopyrightText: 2023 Unisoc (Shanghai) Technologies Co., Ltd
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/string.h>
#include "audio-card.h"

static struct platform_driver *sprd_audio_card_drivers[] = {
	&sprd_asoc_card_driver,
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CARD_IIS)
	&sprd_asoc_i2s_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CARD_TDM)
	&sprd_asoc_tdm_driver,
#endif
};

static int __init sprd_audio_card_init(void)
{
	int ret;

	ret = platform_register_drivers(sprd_audio_card_drivers,
				ARRAY_SIZE(sprd_audio_card_drivers));
	if (ret)
		return ret;
	return 0;
}

static void __exit sprd_audio_card_exit(void)
{
	platform_unregister_drivers(sprd_audio_card_drivers,
				ARRAY_SIZE(sprd_audio_card_drivers));
}

module_init(sprd_audio_card_init);
module_exit(sprd_audio_card_exit);

MODULE_AUTHOR("Wei Chen <wei.chen3@unisoc.com>");
MODULE_DESCRIPTION("unisoc audio card driver");
MODULE_LICENSE("GPL v2");