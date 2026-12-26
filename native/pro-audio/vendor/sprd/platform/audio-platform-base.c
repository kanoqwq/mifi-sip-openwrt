/*
 * Unisoc audio platform driver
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
#include "audio-platform.h"

static struct platform_driver *sprd_audio_platform_drivers[] = {
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_PLAT_COMPRESS)
	&sprd_platform_compr_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_PLAT_DMA_2STAGE)
	&sprd_platform_2stage_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_PLAT_DMAENGINE)
	&sprd_platfrom_pcm_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_PLAT_ROUTING)
	&sprd_pcm_routing_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_PLAT_DEEPBUFFER)
	&sprd_deepbuffer_pcm_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_PLAT_ROUTING_LARK)
	&sprd_pcm_routing_lark_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_PLAT_DMA_LARK_NORMAL)
	&sprd_platfrom_pcm_lark_normal_driver,
#endif
};

static int __init sprd_audio_platform_init(void)
{
	int ret;

	ret = platform_register_drivers(sprd_audio_platform_drivers,
				ARRAY_SIZE(sprd_audio_platform_drivers));
	if (ret)
		return ret;

	return 0;
}

static void __exit sprd_audio_platform_exit(void)
{
	platform_unregister_drivers(sprd_audio_platform_drivers,
				ARRAY_SIZE(sprd_audio_platform_drivers));
}

module_init(sprd_audio_platform_init);
module_exit(sprd_audio_platform_exit);

MODULE_AUTHOR("Wei Chen <wei.chen3@unisoc.com>");
MODULE_DESCRIPTION("unisoc audio platform driver");
MODULE_LICENSE("GPL v2");