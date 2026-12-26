/*
 * Unisoc audio misc device driver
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
#include "audio-misc.h"

static struct platform_driver *sprd_audio_misc_drivers[] = {
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_MEM)
	&audio_mem_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_SIPC)
	&audio_sipc_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_AGDSP_PD)
	&agdsp_pd_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_APIPE)
	&apipe_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_CPBOOT)
	&sprd_audcp_boot_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_HFIFO_AP)
	&hfifo_ap_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_MCDT_R1)
	&mcdt_r1p0_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_MCDT_R2)
	&mcdt_r2p0_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_MCDT_LARK_R1)
	&mcdt_lark_r1p0_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_PIPE)
	&audio_pipe_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_DSPDUMP)
	&audio_dsp_dump_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_MODULE_KCTR)
	&audio_module_kctrl_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_VOICE_TRIGGER_IRQ)
	&voice_trigger_irq_driver,
#endif
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_VOLT_SENSOR)
	&audio_volt_sensor_driver,
#endif
};

static int __init sprd_audio_misc_init(void)
{
	int ret;
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_DSPDUMP)
	ret = audio_dsp_dump_creat_class();
	if (ret)
		return ret;
#endif
	ret = platform_register_drivers(sprd_audio_misc_drivers,
				ARRAY_SIZE(sprd_audio_misc_drivers));
	if (ret)
		return ret;

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_USB_OFFLOAD)
	ret = usb_offload_init();
	if (ret)
		return ret;
#endif

	return 0;
}

static void __exit sprd_audio_misc_exit(void)
{

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_DSPDUMP)
	audio_dsp_dump_destory_class();
#endif

	platform_unregister_drivers(sprd_audio_misc_drivers,
				ARRAY_SIZE(sprd_audio_misc_drivers));

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_USB_OFFLOAD)
	usb_offload_exit();
#endif
}

module_init(sprd_audio_misc_init);
module_exit(sprd_audio_misc_exit);

MODULE_AUTHOR("Wei Chen <wei.chen3@unisoc.com>");
MODULE_DESCRIPTION("unisoc audio misc device driver");
MODULE_LICENSE("GPL v2");