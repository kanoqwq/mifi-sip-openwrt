// SPDX-License-Identifier: GPL-2.0-only
/*
 * Unisoc audio sound card driver
 *
 * Copyright (C) 2024 Unisoc, Inc.
 */

#include "sprd-asoc-debug.h"
#define pr_fmt(fmt) pr_sprd_fmt("BOARD")""fmt

#include <linux/module.h>
#include <linux/platform_device.h>
#include <sound/control.h>
#include <sound/soc.h>
#include <sound/soc-dapm.h>
#include <sound/pcm.h>
#include <uapi/sound/asound.h>

#include "dfm.h"
#include "sprd-asoc-card-utils.h"
#include "sprd-asoc-common.h"
#include "sprd_card.h"
#include "audio-card.h"
#include "audio_module_kctr.h"
#include "sprd_aaudio.h"
#include "agdsp_pd.h"
#include "audio_mem.h"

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

static int sprd_asoc_card_parse_misc(struct device *dev,
		struct sprd_card_data *priv)
{
	struct device_node *node = dev->of_node;
	u32 val;
	int ret;

	if (node && of_device_is_available(node)) {
		/* fm-hw-rate */
		ret = of_property_read_u32(node, "sprd-audio-card,fm-hw-rate", &val);
		if (ret == 0)
			priv->fm_hw_rate = val;
		dev_dbg(dev, "fm-hw-rate = %u\n", priv->fm_hw_rate);

		/* codec-replace-adc-rate */
		ret = of_property_read_u32(node,
			"sprd-audio-card,codec-replace-adc-rate", &val);
		if (ret == 0)
			priv->codec_replace_adc_rate = val;
		dev_dbg(dev, "codec_replace_adc_rate=%u\n",
			priv->codec_replace_adc_rate);

		/* fm-open-src */
		ret = of_property_read_u32(node, "sprd-audio-card,fm-open-src", &val);
		if (ret == 0)
			priv->is_fm_open_src = val;
		dev_dbg(dev, "is_fm_open_src=%u\n", priv->is_fm_open_src);
	}

	return 0;
}

static int sprd_card_late_probe(struct snd_soc_card *card)
{
	phys_addr_t agdsp_access_en_phys, agdsp_exception_info_phys;
	int size;
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5) || IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_L8)
	int ret;
#endif

	sprd_asoc_board_controls_late_probe(card);

	snd_soc_dapm_ignore_suspend(&card->dapm, "inter HP PA");
	snd_soc_dapm_ignore_suspend(&card->dapm, "inter Spk PA");
	snd_soc_dapm_ignore_suspend(&card->dapm, "inter Ear PA");

	if (smartamp_boost_control_add(card))
		pr_err("ERR: %s, smartamp_boost_control_add failed!\n", __func__);

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_MODULE_KCTR)
	if (audio_module_control_add(card))
		pr_err("ERR: %s, audio_module_control_add failed!\n", __func__);
#endif

#if IS_ENABLED(CONFIG_SND_HWDEP)
	sprd_add_hwdep_dev(card);
#endif

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5) || IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_L8)
	ret = aud_ipc_ch_open(AMSG_CH_MISC_CTRL);
	if (ret == 0 || ret == -1) {
		/* send agdsp access addr to dsp here */
		agdsp_get_smem_addr(&agdsp_access_en_phys);
		aud_send_cmd_no_param(AMSG_CH_MISC_CTRL, MISC_CMD_AGDSP_ACCESS_ADDR,
			agdsp_access_en_phys, 0, 0, 0, 2000);

		/* alloc this mem for dsp */
		agdsp_exception_info_phys = audio_mem_alloc(IRAM_SHM_AGDSP_EXCEPTION_INFO, &size);
		if (agdsp_exception_info_phys && size)
			aud_send_cmd_no_param(AMSG_CH_MISC_CTRL, MISC_CMD_AGDSP_EXCEPTION_INFO,
				agdsp_exception_info_phys, size, 0, 0, 2000);
	}
#endif

	return 0;
}

static const struct of_device_id sprd_card_of_match[] = {
	{.compatible = "unisoc,vbc-r3p0-codec-sc2731",},
	{.compatible = "unisoc,vbc-r1p0v3-codec-sc2721",},
	{.compatible = "unisoc,vbc-r1p0v3-codec-sc2731",},
	{.compatible = "unisoc,vbc-r2p0-codec-sc2723",},
	{.compatible = "unisoc,vbc-v4-codec-sc2730",},
	{},
};
MODULE_DEVICE_TABLE(of, sprd_card_of_match);

static int sprd_card_probe(struct platform_device *pdev)
{
	struct asoc_sprd_ptr_num pn_ops = ASOC_SPRD_PRT_NUM(sprd_dai_link_ops);
	struct snd_soc_card *card;
	struct sprd_card_data *priv;
	int ret;

	asoc_sprd_card_set_ops(&pn_ops);

	/* parse card dts and dai-links */
	ret = asoc_sprd_card_probe(pdev, &card);
	if (ret) {
		if (ret != -EPROBE_DEFER) {
			pr_info("ERR: %s, asoc_sprd_card_probe failed!\n", __func__);
                }
		goto error;
	}

	/* MUST use priv after asoc_sprd_card_probe */
	priv = snd_soc_card_get_drvdata(card);

	/* parse ext pa hooks (using gpio) */
	sprd_asoc_card_parse_gpio_hook(&pdev->dev);
	/*zte add it for audio begin*/
	zte_asoc_card_parse_iic_pa_hook(&pdev->dev);
	/*zte add it for audio end*/
	/* parse smartamp boost */
	ret = sprd_asoc_card_parse_smartamp_boost(&pdev->dev, &priv->boost_data);
	if (ret)
		pr_err("%s: parse smartamp_boost failed (%d)\n", __func__, ret);

	/* parse othes misc props */
	ret = sprd_asoc_card_parse_misc(&pdev->dev, priv);
	if (ret)
		pr_err("%s: parse misc failed (%d)\n", __func__, ret);

	sprd_asoc_board_controls_probe();

	/* Add your special configurations here */
	/* Add card special kcontrols */
	card->controls = sprd_asoc_card_controls.ptr;
	card->num_controls = sprd_asoc_card_controls.size;

	card->dapm_widgets = sprd_asoc_card_widgets.ptr;
	card->num_dapm_widgets = sprd_asoc_card_widgets.size;

	card->late_probe = sprd_card_late_probe;
	ret = asoc_sprd_register_card(&pdev->dev, card);
	if (ret < 0)
		goto error;

	return ret;
error:
	/* free the requested gpios if using ext-pa */
	sprd_asoc_card_ext_hook_free_gpio(&pdev->dev);
	return ret;
}

static int sprd_card_remove(struct platform_device *pdev)
{
	return asoc_sprd_card_remove(pdev);
}

static void sprd_card_shutdown(struct platform_device *pdev)
{
	sprd_asoc_board_controls_shutdown(pdev);
}

struct platform_driver sprd_asoc_card_driver = {
	.driver = {
		.name = "sprd-sound-card",
		.owner = THIS_MODULE,
		.pm = &snd_soc_pm_ops,
		.of_match_table =
			sprd_card_of_match,
	},
	.probe = sprd_card_probe,
	.remove = sprd_card_remove,
	.shutdown = sprd_card_shutdown,
};

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("ASoC SPRD Sound Card");
MODULE_AUTHOR("Peng Lee <peng.lee@spreadtrum.com>");
