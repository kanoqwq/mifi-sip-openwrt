// SPDX-License-Identifier: GPL-2.0-only
/* The original driver groups are one plugin module to avoid circular module
 * dependencies between the stock DAI, routing, codec and machine layers. */
#include <linux/init.h>
#include <linux/module.h>
#include <linux/platform_device.h>

extern struct platform_driver hfifo_ap_driver;
extern struct platform_driver audio_module_kctrl_driver;

int sprd_audio_codec_init(void);
int sprd_audio_platform_init(void);
int sprd_audio_dai_init(void);
int sprd_audio_card_init(void);
void sprd_audio_codec_exit(void);
void sprd_audio_platform_exit(void);
void sprd_audio_dai_exit(void);
void sprd_audio_card_exit(void);

static int __init pro_audio_stack_init(void)
{
	int ret = platform_driver_register(&hfifo_ap_driver);
	if (ret) {
		pr_err("Pro audio HFIFO registration failed: %d\n", ret);
		return ret;
	}
	ret = platform_driver_register(&audio_module_kctrl_driver);
	if (ret) {
		pr_err("Pro audio control registration failed: %d\n", ret);
		goto hfifo;
	}
	ret = sprd_audio_codec_init();
	if (ret) {
		pr_err("Pro audio codec registration failed: %d\n", ret);
		goto kcontrol;
	}
	ret = sprd_audio_platform_init();
	if (ret) {
		pr_err("Pro audio PCM platform registration failed: %d\n", ret);
		goto codec;
	}
	ret = sprd_audio_dai_init();
	if (ret) {
		pr_err("Pro audio DAI registration failed: %d\n", ret);
		goto platform;
	}
	ret = sprd_audio_card_init();
	if (!ret)
		return 0;
	pr_err("Pro audio card registration failed: %d\n", ret);
	sprd_audio_dai_exit();
platform:
	sprd_audio_platform_exit();
codec:
	sprd_audio_codec_exit();
kcontrol:
	platform_driver_unregister(&audio_module_kctrl_driver);
hfifo:
	platform_driver_unregister(&hfifo_ap_driver);
	return ret;
}

static void __exit pro_audio_stack_exit(void)
{
	sprd_audio_card_exit();
	sprd_audio_dai_exit();
	sprd_audio_platform_exit();
	sprd_audio_codec_exit();
	platform_driver_unregister(&audio_module_kctrl_driver);
	platform_driver_unregister(&hfifo_ap_driver);
}
module_init(pro_audio_stack_init);
module_exit(pro_audio_stack_exit);
MODULE_DESCRIPTION("Pro SIP plugin stock sound-card, DAI, PCM and codec stack");
MODULE_LICENSE("GPL v2");
