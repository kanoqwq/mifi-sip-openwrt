/*
 * Unisoc audio dai driver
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
#include "audio-dai.h"

static struct platform_driver *sprd_audio_dai_drivers[] = {
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_DAI_I2S)
	&i2s_dai_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_DAI_DP)
	&sprd_dp_dai_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_DAI_TDM)
	&tdm_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_DAI_VAUDIO)
	&sprd_vaudio_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_DAI_VBC_V3)
	&vbc_r1p0v3_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_DAI_VBC_V4)
	&sprd_fe_dai_driver,
	&vbc_v4_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_DAI_LARK)
	&sprd_fe_dai_lark_driver,
	&sprd_be_dai_lark_driver,
#endif
};

static int __init sprd_audio_dai_init(void)
{
	int ret;

	ret = platform_register_drivers(sprd_audio_dai_drivers,
				ARRAY_SIZE(sprd_audio_dai_drivers));
	if (ret)
		return ret;

	return 0;
}

static void __exit sprd_audio_dai_exit(void)
{
	platform_unregister_drivers(sprd_audio_dai_drivers,
				ARRAY_SIZE(sprd_audio_dai_drivers));
}

module_init(sprd_audio_dai_init);
module_exit(sprd_audio_dai_exit);

MODULE_AUTHOR("Wei Chen <wei.chen3@unisoc.com>");
MODULE_DESCRIPTION("unisoc audio dai driver");
MODULE_LICENSE("GPL v2");