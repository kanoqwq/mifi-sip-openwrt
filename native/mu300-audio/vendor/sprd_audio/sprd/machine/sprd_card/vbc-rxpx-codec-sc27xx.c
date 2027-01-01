/*
 * sound/soc/sprd/vbc-rxpx-codec-sc27xx.c
 *
 * Copyright (C) 2015 SpreadTrum Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#include "sprd-asoc-debug.h"
#define pr_fmt(fmt) pr_sprd_fmt("BOARD")""fmt

#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <sound/control.h>
#include <sound/soc.h>
#include <sound/soc-dapm.h>
#include <sound/pcm.h>
#include <uapi/sound/asound.h>

#include "dfm.h"
#include "sprd-asoc-card-utils.h"
#include "sprd-asoc-common.h"

static struct sprd_dfm_priv priv_dfm;
struct sprd_dfm_priv dfm_priv_get(void)
{
	return priv_dfm;
}
EXPORT_SYMBOL(dfm_priv_get);

static int dfm_rate(struct snd_pcm_substream *substream,
		    struct snd_pcm_hw_params *params)
{
	int ret;
	struct sprd_dfm_priv dfm;
	struct sprd_card_data *mdata = NULL;
	struct snd_soc_pcm_runtime *srtd = substream->private_data;

	mdata = snd_soc_card_get_drvdata(srtd->card);

	if (mdata == NULL) {
		pr_err("%s mdata is NULL\n", __func__);
		return 0;
	}
	if (mdata->fm_hw_rate)
		dfm.hw_rate = mdata->fm_hw_rate;
	else
		dfm.hw_rate = params_rate(params);

	if (dfm.hw_rate == 8000)
		dfm.sample_rate = 8000;
	else if (mdata->is_fm_open_src)
		dfm.sample_rate = 44100;
	else
		dfm.sample_rate = params_rate(params);

	pr_info("%s: hw_rate:%d,  sample_rate:%d\n",
		__func__, dfm.hw_rate, dfm.sample_rate);

	if (dfm.hw_rate != dfm.sample_rate) {
		struct snd_interval *rate =
		    hw_param_interval(params, SNDRV_PCM_HW_PARAM_RATE);
		struct snd_interval dfm_rates;

		dfm_rates.min = dfm.sample_rate;
		dfm_rates.max = dfm.sample_rate;
		dfm_rates.openmin = dfm_rates.openmax = 0;
		dfm_rates.integer = 0;

		ret = snd_interval_refine(rate, &dfm_rates);
		if (ret < 0) {
			pr_err("ERR: dfm sample rate refine failed!\n");
			return ret;
		}
	}

	priv_dfm = dfm;

	return 0;
}

static int dfm_params(struct snd_pcm_substream *substream,
		      struct snd_pcm_hw_params *params)
{

	sp_asoc_pr_dbg("%s\n", __func__);
	dfm_rate(substream, params);

	return 0;
}

static struct snd_soc_ops sprd_dai_link_ops[] = {
	{.hw_params = dfm_params,},	/* dfm_ops */
};

static int vbc_rxpx_codec_sc27xx_late_probe(struct snd_soc_card *card)
{
	sprd_asoc_board_comm_late_probe(card);

	snd_soc_dapm_ignore_suspend(snd_soc_card_to_dapm(card), "inter HP PA");
	snd_soc_dapm_ignore_suspend(snd_soc_card_to_dapm(card), "inter Spk PA");
	snd_soc_dapm_ignore_suspend(snd_soc_card_to_dapm(card), "inter Ear PA");

	return 0;
}

static const struct sprd_asoc_data sprd_asoc_data_r3p0_2731 = {
	.vbc_type = BOARD_T_VBC_R3P0,
	.codec_type = BOARD_T_CODEC_2731,
};
static const struct sprd_asoc_data sprd_asoc_data_r1p0v3_2721 = {
	.vbc_type = BOARD_T_VBC_R1P0V3,
	.codec_type = BOARD_T_CODEC_2721,
};
static const struct sprd_asoc_data sprd_asoc_data_r1p0v3_2731 = {
	.vbc_type = BOARD_T_VBC_R1P0V3,
	.codec_type = BOARD_T_CODEC_2731,
};
static const struct sprd_asoc_data sprd_asoc_data_r2p0_2723 = {
	.vbc_type = BOARD_T_VBC_R2P0,
	.codec_type = BOARD_T_CODEC_2723,
};
static const struct sprd_asoc_data sprd_asoc_data_v4_2730 = {
	.vbc_type = BOARD_T_VBC_V4,
	.codec_type = BOARD_T_CODEC_2730,
};

static const struct of_device_id vbc_rxpx_codec_sc27xx_of_match[] = {
	{.compatible = "unisoc,vbc-r3p0-codec-sc2731",
	 .data = &sprd_asoc_data_r3p0_2731},
	{.compatible = "unisoc,vbc-r1p0v3-codec-sc2721",
	 .data = &sprd_asoc_data_r1p0v3_2721},
	{.compatible = "unisoc,vbc-r1p0v3-codec-sc2731",
	 .data = &sprd_asoc_data_r1p0v3_2731},
	{.compatible = "unisoc,vbc-r2p0-codec-sc2723",
	 .data = &sprd_asoc_data_r2p0_2723},
	 {.compatible = "unisoc,vbc-v4-codec-sc2730",
	 .data = &sprd_asoc_data_v4_2730},
	{},
};
/* MU300: no autoload (mu300-audio-dsp loads the stack with its parameters): MODULE_DEVICE_TABLE(of, vbc_rxpx_codec_sc27xx_of_match); */

static struct platform_device *plugin_card;

static int vbc_rxpx_codec_sc27xx_probe(struct platform_device *pdev)
{
	int ret;
	struct snd_soc_card *card;
	struct asoc_sprd_ptr_num pn_ops = ASOC_SPRD_PRT_NUM(sprd_dai_link_ops);
	const struct of_device_id *of_id;
	struct sprd_card_data *mdata;

	asoc_sprd_card_set_ops(&pn_ops);

	ret = asoc_sprd_card_probe(pdev, &card, pdev == plugin_card);
	if (ret) {
		pr_err("ERR: %s, asoc_sprd_card_probe failed!\n", __func__);
		goto error;
	}

	sprd_asoc_board_comm_probe();
	/* Get the board type. */
	of_id = of_match_node(vbc_rxpx_codec_sc27xx_of_match,
			      pdev->dev.of_node);
	if (!of_id) {
		pr_err("Get the asoc board of device id failed!\n");
		ret = -ENODEV;
		goto error;
	}
	mdata = snd_soc_card_get_drvdata(card);
	if (mdata)
		mdata->board_type = (struct sprd_asoc_data *)of_id->data;

	/* Add your special configurations here */
	/* Add card special kcontrols */
	card->controls = sprd_asoc_card_controls.ptr;
	card->num_controls = sprd_asoc_card_controls.size;

	card->dapm_widgets = sprd_asoc_card_widgets.ptr;
	card->num_dapm_widgets = sprd_asoc_card_widgets.size;

	card->late_probe = vbc_rxpx_codec_sc27xx_late_probe;
	ret = asoc_sprd_register_card(&pdev->dev, card);
	if (ret < 0)
		goto error;
	return ret;
error:
	/* free the requested gpios if using ext-pa */
	sprd_asoc_card_ext_hook_free_gpio(&pdev->dev);
	return ret;
}

static struct platform_driver vbc_rxpx_codec_sc27xx_driver = {
	.driver = {
		.name = "vbc-rxpx-codec-sc27xx",
		.owner = THIS_MODULE,
		.pm = &snd_soc_pm_ops,
		.of_match_table =
			vbc_rxpx_codec_sc27xx_of_match,
	},
	.probe = vbc_rxpx_codec_sc27xx_probe,
	.remove = asoc_sprd_card_remove,
	.shutdown = sprd_asoc_shutdown,
};

static bool enable_disabled_card;
module_param(enable_disabled_card, bool, 0444);
MODULE_PARM_DESC(enable_disabled_card, "register the MU300 voice card when its DT node is disabled");

static struct device_node *find_disabled_voice_card(void)
{
	struct device_node *root, *node, *candidate = NULL;
	const char *status, *name;

	if (!of_machine_is_compatible("sprd,ums9620"))
		return NULL;
	root = of_find_node_by_path("/");
	if (!root)
		return NULL;

	for_each_child_of_node(root, node) {
		if (!of_device_is_compatible(node, "unisoc,vbc-v4-codec-sc2730"))
			continue;
		/* Leave a configured card to the ordinary platform probe. */
		if (of_device_is_available(node))
			goto ambiguous;
		if (of_property_read_string(node, "status", &status) ||
		    strcmp(status, "disabled") ||
		    of_property_read_string(node, "sprd-audio-card,name", &name) ||
		    !*name || of_property_present(node, "reg"))
			continue;
		if (candidate)
			goto ambiguous;
		candidate = of_node_get(node);
	}
	of_node_put(root);
	return candidate;

ambiguous:
	of_node_put(node);
	of_node_put(candidate);
	of_node_put(root);
	return NULL;
}

static int register_disabled_card(void)
{
	struct platform_device *existing, *pdev;
	struct device_node *node;
	int ret = 0;

	node = find_disabled_voice_card();
	if (!node)
		return 0;

	existing = of_find_device_by_node(node);
	if (existing) {
		put_device(&existing->dev);
		goto put_node;
	}

	/* This card has no MMIO resources of its own. Keep the original node
	 * for DAI links and phandles, without changing the live device tree.
	 */
	pdev = platform_device_alloc("mu300-sip-voice-card", PLATFORM_DEVID_NONE);
	if (!pdev) {
		ret = -ENOMEM;
		goto put_node;
	}
	device_set_node(&pdev->dev, of_fwnode_handle(of_node_get(node)));
	/* platform_device_add() may probe synchronously. */
	plugin_card = pdev;
	ret = platform_device_add(pdev);
	if (ret) {
		plugin_card = NULL;
		platform_device_put(pdev);
	}

put_node:
	of_node_put(node);
	return ret;
}

static int __init vbc_rxpx_codec_sc27xx_init(void)
{
	int ret;

	ret = platform_driver_register(&vbc_rxpx_codec_sc27xx_driver);
	if (ret || !enable_disabled_card)
		return ret;
	ret = register_disabled_card();
	if (ret)
		platform_driver_unregister(&vbc_rxpx_codec_sc27xx_driver);
	return ret;
}

late_initcall_sync(vbc_rxpx_codec_sc27xx_init);

static void __exit vbc_rxpx_codec_sc27xx_exit(void)
{
	if (plugin_card)
		platform_device_unregister(plugin_card);
	platform_driver_unregister(&vbc_rxpx_codec_sc27xx_driver);
}
module_exit(vbc_rxpx_codec_sc27xx_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("ASoC SPRD Sound Card VBC rxpx & Codec Sc27xx");
MODULE_AUTHOR("Peng Lee <peng.lee@spreadtrum.com>");
