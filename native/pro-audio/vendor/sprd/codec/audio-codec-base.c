/*
 * Unisoc audio codec driver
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
#include "audio-codec.h"

static struct platform_driver *sprd_audio_codec_drivers[] = {
	&sprd_dummy_driver,
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_DP)
	&sprd_dp_codec_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_SC2721)
	&sprd_codec_sc2721_power_driver,
	&sprd_codec_sc2721_codec_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_SC2730)
	&sprd_codec_sc2730_power_driver,
	&sprd_codec_sc2730_codec_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_UMP9620)
	&sprd_codec_ump9620_power_driver,
	&sprd_codec_ump9620_codec_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_UMP9650)
	&sprd_codec_ump9650_power_driver,
	&sprd_codec_ump9650_codec_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_UMP9360)
	&sprd_codec_ump9360_power_driver,
	&sprd_codec_ump9360_codec_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_PDM_R2P0)
	&pdm_driver,
#endif
};

static int __init sprd_audio_codec_init(void)
{
	int ret;

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_SC2721)
	sprd_codec_sc2721_power_add_devices();
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_SC2730)
	sprd_codec_sc2730_power_add_devices();
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_UMP9620)
	sprd_codec_ump9620_power_add_devices();
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_UMP9650)
	sprd_codec_ump9650_power_add_devices();
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_UMP9360)
	sprd_codec_ump9360_power_add_devices();
#endif
	ret = platform_register_drivers(sprd_audio_codec_drivers,
				ARRAY_SIZE(sprd_audio_codec_drivers));
	if (ret)
		return ret;
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_UCP1301)
	ret = ucp1301_init();
	if (ret)
		return ret;
#endif

	return 0;
}

static void __exit sprd_audio_codec_exit(void)
{
	platform_unregister_drivers(sprd_audio_codec_drivers,
				ARRAY_SIZE(sprd_audio_codec_drivers));
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_UCP1301)
	ucp1301_exit();
#endif
}

module_init(sprd_audio_codec_init);
module_exit(sprd_audio_codec_exit);

MODULE_AUTHOR("Wei Chen <wei.chen3@unisoc.com>");
MODULE_DESCRIPTION("unisoc audio codec driver");
MODULE_LICENSE("GPL v2");