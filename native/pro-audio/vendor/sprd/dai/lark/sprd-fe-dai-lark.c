// SPDX-License-Identifier: GPL-2.0-only
/*
 * audio/sprd/dai/lark/
 *
 * Front end cpu dai of sprd audio driver
 *
 * SPDX-FileCopyrightText: 2018 Unisoc (Shanghai) Technologies Co., Ltd
 *
 */

#include "sprd-asoc-debug.h"
#define pr_fmt(fmt) pr_sprd_fmt(" FE DAI ") ""fmt

#include <linux/device.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/string.h>
#include <linux/pm_runtime.h>
#include <sound/core.h>
#include <sound/pcm_params.h>
#include <sound/soc.h>

#include "audio-dai.h"
#include "audio_module_kctr.h"
#include "mcdt_hw.h"
#include "hfifo_ap.h"
#include "sprd-fe-dai-lark.h"
#include "audio-sipc.h"
#include "sprd-string.h"
#include "sprd-platform-pcm-routing-lark.h"
#include "sprd-deepbuffer.h"
#include "sprd-dmaengine-pcm.h"

#define TO_STRING(e) #e
#define SPRD_FE_PCM_FORMATS	(SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_S24_LE | \
				SNDRV_PCM_FMTBIT_S24_3LE | SNDRV_PCM_FMTBIT_S32_LE)

static struct sprd_pcm_dma_params pcm_normal_ap01_p;
static struct sprd_pcm_dma_params pcm_normal_ap23_p;
static struct sprd_pcm_dma_params pcm_normal_ap01_c;
static struct sprd_pcm_dma_params pcm_normal_ap23_c;
static struct sprd_pcm_dma_params pcm_dsp_cap_mcdt;
static struct sprd_pcm_dma_params pcm_fast_play_mcdt;

static const char *stream_to_str(int stream)
{
	return (stream == SNDRV_PCM_STREAM_PLAYBACK) ?
		"playback" : "capture";
}

static char *fe_dai_id_str[FE_DAI_ID_MAX] = {
	[FE_DAI_ID_DO_NOT_USE] = TO_STRING(FE_DAI_ID_DO_NOT_USE),
	[FE_DAI_ID_NORMAL_AP01] = TO_STRING(FE_DAI_ID_NORMAL_AP01),
	[FE_DAI_ID_NORMAL_AP23] = TO_STRING(FE_DAI_ID_NORMAL_AP23),
	[FE_DAI_ID_CAPTURE_DSP] = TO_STRING(FE_DAI_ID_CAPTURE_DSP),
	[FE_DAI_ID_FAST_P] = TO_STRING(FE_DAI_ID_FAST_P),
	[FE_DAI_ID_OFFLOAD] = TO_STRING(FE_DAI_ID_OFFLOAD),
	[FE_DAI_ID_VOICE] = TO_STRING(FE_DAI_ID_VOICE),
	[FE_DAI_ID_VOIP] = TO_STRING(FE_DAI_ID_VOIP),
	[FE_DAI_ID_FM] = TO_STRING(FE_DAI_ID_FM),
	[FE_DAI_ID_FM_CAPTURE_AP] = TO_STRING(FE_DAI_ID_FM_CAPTURE_AP),
	[FE_DAI_ID_VOICE_CAPTURE] = TO_STRING(FE_DAI_ID_VOICE_CAPTURE),
	[FE_DAI_ID_LOOP] = TO_STRING(FE_DAI_ID_LOOP),
	[FE_DAI_ID_A2DP_OFFLOAD] = TO_STRING(FE_DAI_ID_A2DP_OFFLOAD),
	[FE_DAI_ID_A2DP_PCM] = TO_STRING(FE_DAI_ID_A2DP_PCM),
	[FE_DAI_ID_FM_CAP_DSP] = TO_STRING(FE_DAI_ID_FM_CAP_DSP),
	[FE_DAI_ID_BTSCO_CAP_DSP] = TO_STRING(FE_DAI_ID_BTSCO_CAP_DSP),
	[FE_DAI_ID_FM_DSP] = TO_STRING(FE_DAI_ID_FM_DSP),
	[FE_DAI_ID_DUMP] = TO_STRING(FE_DAI_ID_DUMP),
	[FE_DAI_ID_BTSCO_CAP_AP] = TO_STRING(FE_DAI_ID_BTSCO_CAP_AP),
	[FE_DAI_ID_HFP] = TO_STRING(FE_DAI_ID_HFP),
	[FE_DAI_ID_RECOGNISE_CAPTURE] = TO_STRING(FE_DAI_ID_RECOGNISE_CAPTURE),
	[FE_DAI_ID_VOICE_PCM_P] = TO_STRING(FE_DAI_ID_VOICE_PCM_P),
	[FE_DAI_ID_HIFI_P] = TO_STRING(FE_DAI_ID_HIFI_P),
	[FE_DAI_ID_HIFI_FAST_P] = TO_STRING(FE_DAI_ID_HIFI_FAST_P),
	[FE_DAI_ID_MM_P] = TO_STRING(FE_DAI_ID_MM_P),
	[FE_DAI_ID_RECOGNITION] = TO_STRING(FE_DAI_ID_RECOGNITION),
	[FE_DAI_ID_VTS_VIRT] = TO_STRING(FE_DAI_ID_VTS_VIRT),
	[FE_DAI_ID_FAST_DPBF_P] = TO_STRING(FE_DAI_ID_FAST_DPBF_P),
	[FE_DAI_ID_CAPTURE_DPBF] = TO_STRING(FE_DAI_ID_CAPTURE_DPBF),
	[FE_DAI_ID_TDM0_DSP_P] = TO_STRING(FE_DAI_ID_TDM0_DSP_P),
	[FE_DAI_ID_TDM1_DSP_P] = TO_STRING(FE_DAI_ID_TDM1_DSP_P),
	[FE_DAI_ID_TDM2_DSP_P] = TO_STRING(FE_DAI_ID_TDM2_DSP_P),
	[FE_DAI_ID_TDM3_DSP_P] = TO_STRING(FE_DAI_ID_TDM3_DSP_P),
	[FE_DAI_ID_TDM_DSP_C] = TO_STRING(FE_DAI_ID_TDM_DSP_C),
	[FE_DAI_ID_USS] = TO_STRING(FE_DAI_ID_USS),
	[FE_DAI_ID_HDMI_C] = TO_STRING(FE_DAI_ID_HDMI_C),
};

static const char *fe_dai_id_to_str(int fe_dai_id)
{
	if (fe_dai_id >= FE_DAI_ID_MAX) {
		pr_err("invalid fe_dai_id %d\n", fe_dai_id);
		return "";
	}
	if (!fe_dai_id_str[fe_dai_id]) {
		pr_err("null dai_id string fe_dai_id=%d\n", fe_dai_id);
		return "";
	}

	return fe_dai_id_str[fe_dai_id];
}

static char *fe_dai_id_aif_name_playback[FE_DAI_ID_MAX] = {
	[FE_DAI_ID_DO_NOT_USE] = NULL,
	[FE_DAI_ID_NORMAL_AP01] = "FE_IF_NORMAL_AP01_P",
	[FE_DAI_ID_NORMAL_AP23] = "FE_IF_NORMAL_AP23_P",
	[FE_DAI_ID_CAPTURE_DSP] = NULL,
	[FE_DAI_ID_FAST_P] = "FE_IF_FAST_P",
	[FE_DAI_ID_OFFLOAD] = "FE_IF_OFFLOAD_P",
	[FE_DAI_ID_VOICE] = "FE_IF_VOICE_P",
	[FE_DAI_ID_VOIP] = "FE_IF_VOIP_P",
	[FE_DAI_ID_FM] = "FE_IF_FM_P",
	[FE_DAI_ID_FM_CAPTURE_AP] = NULL,
	[FE_DAI_ID_VOICE_CAPTURE] = NULL,
	[FE_DAI_ID_LOOP] = "FE_IF_LOOP_P",
	[FE_DAI_ID_A2DP_OFFLOAD] = "FE_IF_A2DP_OFFLOAD_P",
	[FE_DAI_ID_A2DP_PCM] = "FE_IF_A2DP_PCM_P",
	[FE_DAI_ID_FM_CAP_DSP] = NULL,
	[FE_DAI_ID_BTSCO_CAP_DSP] = NULL,
	[FE_DAI_ID_FM_DSP] = "FE_IF_FM_DSP_P",
	[FE_DAI_ID_DUMP] = NULL,
	[FE_DAI_ID_BTSCO_CAP_AP] = NULL,
	[FE_DAI_ID_HFP] = "FE_IF_HFP_P",
	[FE_DAI_ID_RECOGNISE_CAPTURE] = NULL,
	[FE_DAI_ID_VOICE_PCM_P] = "FE_IF_VOICE_PCM_P",
	[FE_DAI_ID_HIFI_P] = "FE_IF_HIFI_P",
	[FE_DAI_ID_HIFI_FAST_P] = "FE_IF_HIFI_FAST_P",
	[FE_DAI_ID_DP_P] = "DP_DL",
	[FE_DAI_ID_MM_P] = "FE_IF_MM_P",
	[FE_DAI_ID_RECOGNITION] = NULL,
	[FE_DAI_ID_VTS_VIRT] = NULL,
	[FE_DAI_ID_FAST_DPBF_P] = "FE_IF_FAST_DPBF_P",
	[FE_DAI_ID_CAPTURE_DPBF] = NULL,
	[FE_DAI_ID_TDM0_DSP_P] = "FE_IF_TDM0_DSP_P",
	[FE_DAI_ID_TDM1_DSP_P] = "FE_IF_TDM1_DSP_P",
	[FE_DAI_ID_TDM2_DSP_P] = "FE_IF_TDM2_DSP_P",
	[FE_DAI_ID_TDM3_DSP_P] = "FE_IF_TDM3_DSP_P",
	[FE_DAI_ID_TDM_DSP_C] = NULL,
	[FE_DAI_ID_USS] = "FE_IF_USS_P",
	[FE_DAI_ID_HDMI_C] = NULL,
};

static char *fe_dai_id_aif_name_capture[FE_DAI_ID_MAX] = {
	[FE_DAI_ID_DO_NOT_USE] = NULL,
	[FE_DAI_ID_NORMAL_AP01] = "FE_IF_NORMAL_AP01_C",
	[FE_DAI_ID_NORMAL_AP23] = "FE_IF_NORMAL_AP23_C",
	[FE_DAI_ID_CAPTURE_DSP] = "FE_IF_CAP_DSP_C",
	[FE_DAI_ID_FAST_P] = NULL,
	[FE_DAI_ID_OFFLOAD] = NULL,
	[FE_DAI_ID_VOICE] = "FE_IF_VOICE_C",
	[FE_DAI_ID_VOIP] = "FE_IF_VOIP_C",
	[FE_DAI_ID_FM] = NULL,
	[FE_DAI_ID_FM_CAPTURE_AP] = "FE_IF_FM_CAP_C",
	[FE_DAI_ID_VOICE_CAPTURE] = "FE_IF_VOICE_CAP_C",
	[FE_DAI_ID_LOOP] = "FE_IF_LOOP_C",
	[FE_DAI_ID_A2DP_OFFLOAD] = NULL,
	[FE_DAI_ID_A2DP_PCM] = NULL,
	[FE_DAI_ID_FM_CAP_DSP] = "FE_IF_FM_CAP_DSP_C",
	[FE_DAI_ID_BTSCO_CAP_DSP] = "FE_IF_BTSCO_CAP_DSP_C",
	[FE_DAI_ID_FM_DSP] = NULL,
	[FE_DAI_ID_DUMP] = "FE_IF_DUMP_C",
	[FE_DAI_ID_BTSCO_CAP_AP] = "FE_IF_BTCAP_AP_C",
	[FE_DAI_ID_HFP] = "FE_IF_HFP_C",
	[FE_DAI_ID_RECOGNISE_CAPTURE] = "FE_IF_RECOGNISE_CAP_C",
	[FE_DAI_ID_VOICE_PCM_P] = NULL,
	[FE_DAI_ID_HIFI_P] = NULL,
	[FE_DAI_ID_HIFI_FAST_P] = NULL,
	[FE_DAI_ID_MM_P] = NULL,
	[FE_DAI_ID_RECOGNITION] = "FE_IF_RECOGNITION_C",
	[FE_DAI_ID_VTS_VIRT] = "FE_IF_VTS_VIRT_C",
	[FE_DAI_ID_FAST_DPBF_P] = NULL,
	[FE_DAI_ID_CAPTURE_DPBF] = "FE_IF_CAPTURE_DPBF_C",
	[FE_DAI_ID_TDM0_DSP_P] = NULL,
	[FE_DAI_ID_TDM1_DSP_P] = NULL,
	[FE_DAI_ID_TDM2_DSP_P] = NULL,
	[FE_DAI_ID_TDM3_DSP_P] = NULL,
	[FE_DAI_ID_TDM_DSP_C] = "FE_IF_TDM_DSP_C",
	[FE_DAI_ID_USS] = "FE_IF_USS_C",
	[FE_DAI_ID_HDMI_C] = "FE_IF_HDMI_C",
};

static enum data_stream_type fe_data_stream_type[FE_DAI_ID_MAX] = {
	[FE_DAI_ID_DO_NOT_USE] = data_stream_mcdt,
	[FE_DAI_ID_NORMAL_AP01] = data_stream_mcdt,
	[FE_DAI_ID_NORMAL_AP23] = data_stream_mcdt,
	[FE_DAI_ID_CAPTURE_DSP] = data_stream_mcdt,
	[FE_DAI_ID_FAST_P] = data_stream_mcdt,
	[FE_DAI_ID_OFFLOAD] = data_stream_mcdt,
	[FE_DAI_ID_VOICE] = data_stream_mcdt,
	[FE_DAI_ID_VOIP] = data_stream_sblock,
	[FE_DAI_ID_FM] = data_stream_sblock,
	[FE_DAI_ID_FM_CAPTURE_AP] = data_stream_sblock,
	[FE_DAI_ID_VOICE_CAPTURE] = data_stream_sblock,
	[FE_DAI_ID_LOOP] = data_stream_sblock,
	[FE_DAI_ID_A2DP_OFFLOAD] = data_stream_sblock,
	[FE_DAI_ID_A2DP_PCM] = data_stream_sblock,
	[FE_DAI_ID_FM_CAP_DSP] = data_stream_sblock,
	[FE_DAI_ID_BTSCO_CAP_DSP] = data_stream_sblock,
	[FE_DAI_ID_FM_DSP] = data_stream_sblock,
	[FE_DAI_ID_DUMP] = data_stream_sblock,
	[FE_DAI_ID_BTSCO_CAP_AP] = data_stream_sblock,
	[FE_DAI_ID_HFP] = data_stream_sblock,
	[FE_DAI_ID_RECOGNISE_CAPTURE] = data_stream_sblock,
	[FE_DAI_ID_VOICE_PCM_P] = data_stream_sblock,
	[FE_DAI_ID_HIFI_P] = data_stream_sblock,
	[FE_DAI_ID_HIFI_FAST_P] = data_stream_sblock,
	[FE_DAI_ID_MM_P] = data_stream_sblock,
	[FE_DAI_ID_RECOGNITION] = data_stream_sblock,
	[FE_DAI_ID_VTS_VIRT] = data_stream_sblock,
	[FE_DAI_ID_FAST_DPBF_P] = data_stream_sblock,
	[FE_DAI_ID_CAPTURE_DPBF] = data_stream_sblock,
	[FE_DAI_ID_TDM0_DSP_P] = data_stream_sblock,
	[FE_DAI_ID_TDM1_DSP_P] = data_stream_sblock,
	[FE_DAI_ID_TDM2_DSP_P] = data_stream_sblock,
	[FE_DAI_ID_TDM3_DSP_P] = data_stream_sblock,
	[FE_DAI_ID_TDM_DSP_C] = data_stream_sblock,
	[FE_DAI_ID_USS] = data_stream_sblock,
	[FE_DAI_ID_HDMI_C] = data_stream_sblock,
};

static enum data_stream_type get_fe_dai_data_type(int fe_dai_id)
{
	if (fe_dai_id >= FE_DAI_ID_MAX) {
		pr_err("invalid fe_dai_id %d\n", fe_dai_id);
		return 0;
	}

	return fe_data_stream_type[fe_dai_id];
}

int send_fe_info_to_dsp(u32 command, int scene_id,
		int stream, void *param, size_t param_size)
{
	int ret = 0;

	pr_info("%s, cmd = %d, fe_dai_id = %d, stream = %d\n",
		__func__, command, scene_id, stream);
	if (command != FE_CMD_TRIGGER) {
		ret = aud_send_cmd(AMSG_CH_FE_DAI, scene_id, stream,
			command, param, param_size, FE_CMD_TIMEOUT);
	}

	return ret;
}

static void mcdt_dma_deinit(struct snd_soc_dai *fe_dai, int stream)
{
	//int is_playback = stream == SNDRV_PCM_STREAM_PLAYBACK ? 1 : 0;

	switch (fe_dai->id) {
	case FE_DAI_ID_CAPTURE_DSP:
		mcdt_adc_dma_disable(MCDT_CHAN_DSP_CAP);
		break;
	case FE_DAI_ID_FAST_P:
		mcdt_dac_dma_disable(MCDT_CHAN_FAST_PLAY);
		break;
	default:
		break;
	}
}

static int mcdt_dma_config_init(struct snd_soc_dai *fe_dai, int stream)
{
	int uid = 0;
	//int is_playback = stream == SNDRV_PCM_STREAM_PLAYBACK ? 1 : 0;

	switch (fe_dai->id) {
	case FE_DAI_ID_CAPTURE_DSP:
		uid = mcdt_adc_dma_enable(MCDT_CHAN_DSP_CAP,
			MCDT_FULL_WMK_DSP_CAP);
		pcm_dsp_cap_mcdt.channels[0] = uid;
		break;
	case FE_DAI_ID_FAST_P:
		uid = mcdt_dac_dma_enable(MCDT_CHAN_FAST_PLAY,
			MCDT_EMPTY_WMK_FAST_PLAY);
		pcm_fast_play_mcdt.channels[0] = uid;
		break;
	default:
		uid = 0;
		break;
	}

	if (uid < 0) {
		pr_err("%s failed dai_id=%d stream=%d\n", __func__,
			fe_dai->id, stream);
		return uid;
	}

	return 0;
}

static int sprd_normal_playback_dma_step_set(struct snd_pcm_hw_params *params,
					struct snd_pcm_substream *substream,
					struct snd_soc_dai *fe_dai)
{
	int32_t is_24bit = false;
	int32_t is_normal_playback = false;

	is_24bit = params_format(params) == SNDRV_PCM_FORMAT_S24_LE;
	is_normal_playback = ((fe_dai->id == FE_DAI_ID_NORMAL_AP01) &&
		(substream->stream == SNDRV_PCM_STREAM_PLAYBACK));
	if (is_24bit && is_normal_playback) {
		pr_info("%s is use 24bit\n", __func__);
		return DMA_SLAVE_BUSWIDTH_8_BYTES;
	}

	return DMA_SLAVE_BUSWIDTH_4_BYTES;
}

static void sprd_dma_config(struct snd_pcm_substream *substream,
	struct snd_pcm_hw_params *params, struct snd_soc_dai *fe_dai)
{
	int is_playback = substream->stream == SNDRV_PCM_STREAM_PLAYBACK ? 1 : 0;

	switch (fe_dai->id) {
	case FE_DAI_ID_NORMAL_AP01:
		if (is_playback) {
			/*normal ap01 playback*/
			pcm_normal_ap01_p.name = "VBC NORMAL AP01 PLY";
			pcm_normal_ap01_p.irq_type = SPRD_DMA_BLK_INT;
			pcm_normal_ap01_p.desc.datawidth = DMA_SLAVE_BUSWIDTH_4_BYTES;
			pcm_normal_ap01_p.desc.fragmens_len = HFIFO_AP01_PLY_FRAGMENT;
			pcm_normal_ap01_p.desc.src_step =
				sprd_normal_playback_dma_step_set(params, substream, fe_dai);
			pcm_normal_ap01_p.desc.des_step = 0;
			pcm_normal_ap01_p.use_normal = 1;
			pcm_normal_ap01_p.dev_paddr[0] =
				get_hfifo_ap_mem_phy_base() + get_tx_phy_base(VBC_TX_CH0);
			pcm_normal_ap01_p.dev_paddr[1] =
				get_hfifo_ap_mem_phy_base() + get_tx_phy_base(VBC_TX_CH1);
			pcm_normal_ap01_p.channels[0] = hfifo_ap_get_tx_dma_req(VBC_TX_CH0);
			pcm_normal_ap01_p.channels[1] = hfifo_ap_get_tx_dma_req(VBC_TX_CH1);
			pcm_normal_ap01_p.used_dma_channel_name[0] = "normal_p_l";
			pcm_normal_ap01_p.used_dma_channel_name[1] = "normal_p_r";
		} else {
			/*normal ap01 capture*/
			pcm_normal_ap01_c.name = "VBC NORMAL AP01 CAP";
			pcm_normal_ap01_c.irq_type = SPRD_DMA_BLK_INT;
			pcm_normal_ap01_c.desc.datawidth = DMA_SLAVE_BUSWIDTH_4_BYTES;
			pcm_normal_ap01_c.desc.fragmens_len = HFIFO_AR01_CAP_FRAGMENT;
			pcm_normal_ap01_c.desc.src_step = 0;
			pcm_normal_ap01_c.desc.des_step = DMA_SLAVE_BUSWIDTH_4_BYTES;
			pcm_normal_ap01_c.use_normal = 1;
			pcm_normal_ap01_c.dev_paddr[0] =
				get_hfifo_ap_mem_phy_base() + get_rx_phy_base(VBC_RX_CH0);
			pcm_normal_ap01_c.dev_paddr[1] =
				get_hfifo_ap_mem_phy_base() + get_rx_phy_base(VBC_RX_CH1);
			pcm_normal_ap01_c.channels[0] = hfifo_ap_get_rx_dma_req(VBC_RX_CH0);
			pcm_normal_ap01_c.channels[1] = hfifo_ap_get_rx_dma_req(VBC_RX_CH1);
			pcm_normal_ap01_c.used_dma_channel_name[0] = "normal_c_l";
			pcm_normal_ap01_c.used_dma_channel_name[1] = "normal_c_r";
		}
		break;
	case FE_DAI_ID_NORMAL_AP23:
		if (is_playback) {
			/*normal ap23 playback*/
			pcm_normal_ap23_p.name = "VBC NORMAL AP23 PLY";
			pcm_normal_ap23_p.irq_type = SPRD_DMA_BLK_INT;
			pcm_normal_ap23_p.desc.datawidth = DMA_SLAVE_BUSWIDTH_4_BYTES;
			pcm_normal_ap23_p.desc.fragmens_len = HFIFO_AP23_PLY_FRAGMENT;
			pcm_normal_ap23_p.desc.src_step = DMA_SLAVE_BUSWIDTH_4_BYTES;
			pcm_normal_ap23_p.desc.des_step = 0;
			pcm_normal_ap23_p.use_normal = 1;
			pcm_normal_ap23_p.dev_paddr[0] =
				get_hfifo_ap_mem_phy_base() + get_tx_phy_base(VBC_TX_CH2);
			pcm_normal_ap23_p.dev_paddr[1] =
				get_hfifo_ap_mem_phy_base() + get_tx_phy_base(VBC_TX_CH3);
			pcm_normal_ap23_p.channels[0] = hfifo_ap_get_tx_dma_req(VBC_TX_CH0);
			pcm_normal_ap23_p.channels[1] = hfifo_ap_get_tx_dma_req(VBC_TX_CH1);
			pcm_normal_ap23_p.used_dma_channel_name[0] = "normal23_p_l";
			pcm_normal_ap23_p.used_dma_channel_name[1] = "normal23_p_r";
		} else {
			/*normal ap23 capture*/
			pcm_normal_ap23_c.name = "VBC NORMAL AP23 CAP";
			pcm_normal_ap23_c.irq_type = SPRD_DMA_BLK_INT;
			pcm_normal_ap23_c.desc.datawidth = DMA_SLAVE_BUSWIDTH_4_BYTES;
			pcm_normal_ap23_c.desc.fragmens_len = HFIFO_AR01_CAP_FRAGMENT;
			pcm_normal_ap23_c.desc.src_step = 0;
			pcm_normal_ap23_c.desc.des_step = DMA_SLAVE_BUSWIDTH_4_BYTES;
			pcm_normal_ap23_c.use_normal = 1;
			pcm_normal_ap23_c.dev_paddr[0] =
				get_hfifo_ap_mem_phy_base() + get_rx_phy_base(VBC_RX_CH2);
			pcm_normal_ap23_c.dev_paddr[1] =
				get_hfifo_ap_mem_phy_base() + get_rx_phy_base(VBC_RX_CH3);
			pcm_normal_ap23_c.channels[0] = hfifo_ap_get_rx_dma_req(VBC_RX_CH2);
			pcm_normal_ap23_c.channels[1] = hfifo_ap_get_rx_dma_req(VBC_RX_CH3);
			pcm_normal_ap23_c.used_dma_channel_name[0] = "normal23_c_l";
			pcm_normal_ap23_c.used_dma_channel_name[1] = "normal23_c_r";
		}
		break;
	case FE_DAI_ID_CAPTURE_DSP:
		/* dsp captrue */
		pcm_dsp_cap_mcdt.name = "VBC DSP_CAP C";
		pcm_dsp_cap_mcdt.irq_type = SPRD_DMA_BLK_INT;
		pcm_dsp_cap_mcdt.desc.datawidth = DMA_SLAVE_BUSWIDTH_4_BYTES;
		if (params_channels(params) == 1)
			pcm_dsp_cap_mcdt.desc.fragmens_len = MCDT_DSPCAP_FRAGMENT_SINGLE_CHAN;
		else
			pcm_dsp_cap_mcdt.desc.fragmens_len = MCDT_DSPCAP_FRAGMENT;
		pcm_dsp_cap_mcdt.use_mcdt = 1;
		pcm_dsp_cap_mcdt.dev_paddr[0] =
			mcdt_adc_dma_phy_addr(MCDT_CHAN_DSP_CAP);
		pcm_dsp_cap_mcdt.used_dma_channel_name[0] = "dspcap_c";
		break;
	case FE_DAI_ID_FAST_P:
		/*fast playback*/
		pcm_fast_play_mcdt.name = "VBC PCM Fast P";
		pcm_fast_play_mcdt.irq_type = SPRD_DMA_BLK_INT;
		pcm_fast_play_mcdt.desc.datawidth =
			DMA_SLAVE_BUSWIDTH_4_BYTES;
		pcm_fast_play_mcdt.desc.fragmens_len = MCDT_FAST_PLAY_FRAGMENT;
		pcm_fast_play_mcdt.use_mcdt = 1;
		pcm_fast_play_mcdt.dev_paddr[0] =
			mcdt_dac_dma_phy_addr(MCDT_CHAN_FAST_PLAY);
		pcm_fast_play_mcdt.used_dma_channel_name[0] = "fast_p";
		break;
	default:
		pr_info("%s %s do not use dma\n", __func__,
			fe_dai_id_to_str(fe_dai->id));
		break;
	}
}

static struct sprd_pcm_dma_params *get_dma_data_params(struct snd_soc_dai *fe_dai,
	int stream)
{
	int is_playback = stream == SNDRV_PCM_STREAM_PLAYBACK ? 1 : 0;
	struct sprd_pcm_dma_params *dma_data;

	switch (fe_dai->id) {
	case FE_DAI_ID_NORMAL_AP01:
		dma_data = is_playback ? &pcm_normal_ap01_p : &pcm_normal_ap01_c;
		break;
	case FE_DAI_ID_NORMAL_AP23:
		dma_data = is_playback ? &pcm_normal_ap23_p : &pcm_normal_ap23_c;
		break;
	case FE_DAI_ID_CAPTURE_DSP:
		dma_data = &pcm_dsp_cap_mcdt;
		break;
	case FE_DAI_ID_FAST_P:
		dma_data = &pcm_fast_play_mcdt;
		break;
	default:
		dma_data = NULL;
		break;
	}

	return dma_data;
}

static int fe_dai_startup(struct snd_pcm_substream *substream,
			      struct snd_soc_dai *dai)
{
	struct fe_stream_info_t startup_info;
	struct vts_startup_info vts_stratup_info;
	int stream = substream->stream;
	int fe_dai_id = dai->id;
	int ret = 0;
	struct sprd_fe_dai_t *fe_dai = dev_get_drvdata(dai->dev);
	struct snd_soc_pcm_runtime *fe_rtd = asoc_substream_to_rtd(substream);
	struct snd_soc_component *component;
	const struct audio_module_priv *p_audio_mode = get_audio_module_private_data();
	int i;

	pr_info("%s dai:%s(%d) stream: %s\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, stream_to_str(stream));

	if (!fe_dai->is_openned && !(aud_ipc_ch_open(AMSG_CH_FE_DAI)))
		fe_dai->is_openned = true;
	startup_info.id = fe_dai_id;
	startup_info.stream = stream;
	startup_info.channel_id = 0;	/* don't use this param in dsp */
	startup_info.data_type = get_fe_dai_data_type(fe_dai_id);

	if (fe_dai_id == FE_DAI_ID_VTS_VIRT) {
		memcpy(&vts_stratup_info.stream_info, &startup_info, sizeof(startup_info));
		vts_stratup_info.vts_mic_type = p_audio_mode->vts_mic_type_sel;
		vts_stratup_info.proc_in_channels = p_audio_mode->proc_in_channels_num;
		vts_stratup_info.proc_out_channels = p_audio_mode->proc_out_channels_num;
		pr_info("%s vts_mic_type: %d, in_channels: %d, out_channels: %d\n", __func__,
		vts_stratup_info.vts_mic_type,
		vts_stratup_info.proc_in_channels,
		vts_stratup_info.proc_out_channels);

		ret = send_fe_info_to_dsp(FE_CMD_STARTUP, fe_dai_id, stream,
				&vts_stratup_info, sizeof(vts_stratup_info));
	} else {
		ret = send_fe_info_to_dsp(FE_CMD_STARTUP, fe_dai_id, stream,
				&startup_info, sizeof(startup_info));
	}

	if (fe_dai_id == FE_DAI_ID_VTS_VIRT) {
		for_each_rtd_components(fe_rtd, i, component) {
			pm_runtime_mark_last_busy(component->dev);
			pm_runtime_put_autosuspend(component->dev);
		}
		pr_info("%s, pd of fe devices put\n", __func__);
	}

	pr_info("%s dai:%s(%d) data_type = %d, startup ret: %d\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, startup_info.data_type, ret);
	return ret;
}

static void fe_dai_shutdown(struct snd_pcm_substream *substream,
				struct snd_soc_dai *dai)
{
	struct fe_stream_info_t shutdown_info;
	int stream = substream->stream;
	int fe_dai_id = dai->id;
	int ret = 0;
	struct snd_soc_pcm_runtime *fe_rtd = asoc_substream_to_rtd(substream);
	struct snd_soc_component *component;
	int i;

	pr_info("%s dai:%s(%d) stream: %s\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, stream_to_str(stream));

	if (fe_dai_id == FE_DAI_ID_VTS_VIRT) {
		for_each_rtd_components(fe_rtd, i, component) {
			ret = pm_runtime_get_sync(component->dev);
			if (ret < 0 && ret != -EACCES)
				dev_err(component->dev, "%s, pd enable failed, ret=%d!\n",
					__func__, ret);
		}
		pr_info("%s, pd of fe devices get\n", __func__);
	}

	shutdown_info.id = fe_dai_id;
	shutdown_info.stream = stream;
	shutdown_info.channel_id = 0;		/* don't use this param in dsp */

	ret = send_fe_info_to_dsp(FE_CMD_SHUTDOWN,
		fe_dai_id, stream, &shutdown_info, sizeof(shutdown_info));

	pr_info("%s dai:%s(%d) shutdown ret: %d\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, ret);
}

static void fe_normal_dai_shutdown(struct snd_pcm_substream *substream,
				struct snd_soc_dai *dai)
{
	struct fe_stream_info_t shutdown_info;
	int stream = substream->stream;
	int fe_dai_id = dai->id;
	int ret = 0;
	int is_playback = stream == SNDRV_PCM_STREAM_PLAYBACK ? 1 : 0;

	pr_info("%s: dai:%s(%d) stream: %s\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, stream_to_str(stream));

	switch (fe_dai_id) {
	case FE_DAI_ID_NORMAL_AP01:
		if (is_playback)
			hfifo_ap_transfer_clear_ref(HFIFO_AP01);
		else
			hfifo_ap_transfer_clear_ref(HFIFO_AR01);
		break;
	case FE_DAI_ID_NORMAL_AP23:
		if (is_playback)
			hfifo_ap_transfer_clear_ref(HFIFO_AP23);
		else
			hfifo_ap_transfer_clear_ref(HFIFO_AR23);
		break;
	default:
		break;
	}

	hfifo_ap_transfer_clear_total_ref();

	shutdown_info.id = fe_dai_id;
	shutdown_info.stream = stream;
	shutdown_info.channel_id = 0;		/* don't use this param in dsp */

	ret = send_fe_info_to_dsp(FE_CMD_SHUTDOWN,
		fe_dai_id, stream, &shutdown_info, sizeof(shutdown_info));

	pr_info("%s: dai:%s(%d) shutdown ret: %d\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, ret);
}

static int fe_dai_trigger(struct snd_pcm_substream *substream, int cmd,
			      struct snd_soc_dai *dai)
{
	struct fe_stream_info_t stream_info;
	int stream = substream->stream;
	int fe_dai_id = dai->id;
	int ret = 0;

	pr_info("%s dai:%s(%d) stream: %s cmd:%d\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, stream_to_str(stream), cmd);

	stream_info.id = fe_dai_id;
	stream_info.stream = stream;

	ret = aud_send_cmd_no_wait(AMSG_CH_FE_DAI,
		FE_CMD_TRIGGER, fe_dai_id, stream, cmd, 0);

	pr_info("%s dai:%s(%d) trigger ret: %d\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, ret);
	return ret;
}

static int fe_dai_dpbf_hw_params(struct snd_pcm_substream *substream,
		struct snd_pcm_hw_params *params, struct snd_soc_dai *fe_dai)
{
	struct fe_hw_param_t hw_param_info;
	int stream = substream->stream;
	int channel_id = 0;
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct deepbuffer_stream *dp_stream = runtime->private_data;

	int fe_dai_id = fe_dai->id;
	int ret;
	u16 channel;
	u16 data_fmt;
	u32 samplerate;
	u16 period_size;
	u16 period_count;

	pr_info("%s dai:%s(%d) stream: %s\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, stream_to_str(stream));

	if (dp_stream == NULL) {
		pr_err("%s error, no such substream!\n", __func__);
		return -ENODEV;
	}
	channel_id = dp_stream->deepbuffer->channel_seek(dp_stream->deepbuffer, stream, fe_dai_id);
	if (channel_id < 0) {
		pr_err("there is no sblock channel for %s of FE(%d)",
				stream?"capture":"playback", fe_dai_id);
		return -EBUSY;
	}

	switch (params_format(params)) {
	case SNDRV_PCM_FORMAT_S16_LE:
		data_fmt = AUIDO_PCM_16_BIT;
		break;
	case SNDRV_PCM_FORMAT_S24_LE:
		data_fmt = AUIDO_PCM_24_BIT;
		break;
	case SNDRV_PCM_FORMAT_S24_3LE:
		data_fmt = AUIDO_PCM_24_BIT_3LE;
		break;
	case SNDRV_PCM_FORMAT_S32_LE:
		data_fmt = AUIDO_PCM_32_BIT;
		break;
	default:
		data_fmt = AUIDO_PCM_16_BIT;
		pr_err("%s unsupported data format = %d\n", __func__,
			params_format(params));
		break;
	}
	samplerate = params_rate(params);
	channel = params_channels(params);
	period_size = params_period_size(params);
	period_count = params_periods(params);
	pr_info("%s data_fmt = %d, chan = %u, rate = %u, period_size = %u, period_count = %u\n",
		__func__, data_fmt, channel, samplerate, period_size, period_count);

	hw_param_info.stream_info.channel_id = channel_id;
	hw_param_info.stream_info.id = fe_dai_id;
	hw_param_info.stream_info.stream = stream;
	hw_param_info.pcm_info.format = data_fmt;
	hw_param_info.pcm_info.channel = channel;
	hw_param_info.pcm_info.samplerate = samplerate;
	hw_param_info.pcm_info.period_size = period_size;
	hw_param_info.pcm_info.period_count = period_count;

	ret = send_fe_info_to_dsp(FE_CMD_HW_PARAMS,
		fe_dai_id, stream, &hw_param_info, sizeof(hw_param_info));

	pr_info("%s dai:%s(%d) hw_params ret: %d\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, ret);

	return ret;
}

static int fe_dai_dma_hw_params(struct snd_pcm_substream *substream,
		struct snd_pcm_hw_params *params, struct snd_soc_dai *fe_dai)
{
	struct fe_hw_param_t hw_param_info;
	struct sprd_pcm_dma_params *dma_data = NULL;
	int stream = substream->stream;
	int channel_id = 0;
	int fe_dai_id = fe_dai->id;
	int ret;
	u16 channel;
	u16 data_fmt;
	u32 samplerate;
	u16 period_size;
	u16 period_count;

	pr_info("%s dai:%s(%d) stream: %s\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, stream_to_str(stream));

	switch (params_format(params)) {
	case SNDRV_PCM_FORMAT_S16_LE:
		data_fmt = AUIDO_PCM_16_BIT;
		break;
	case SNDRV_PCM_FORMAT_S24_LE:
		data_fmt = AUIDO_PCM_24_BIT;
		break;
	default:
		data_fmt = AUIDO_PCM_16_BIT;
		pr_err("%s unsupported data format = %d\n", __func__,
			params_format(params));
		break;
	}
	samplerate = params_rate(params);
	channel = params_channels(params);
	period_size = params_period_size(params);
	period_count = params_periods(params);
	pr_info("%s data_fmt = %d, chan = %u, rate = %u, period_size = %u, period_count = %u\n",
		__func__, data_fmt, channel, samplerate, period_size, period_count);

	hw_param_info.stream_info.channel_id = channel_id;
	hw_param_info.stream_info.id = fe_dai_id;
	hw_param_info.stream_info.stream = stream;
	hw_param_info.pcm_info.format = data_fmt;
	hw_param_info.pcm_info.channel = channel;
	hw_param_info.pcm_info.samplerate = samplerate;
	hw_param_info.pcm_info.period_size = period_size;
	hw_param_info.pcm_info.period_count = period_count;

	ret = send_fe_info_to_dsp(FE_CMD_HW_PARAMS,
		fe_dai_id, stream, &hw_param_info, sizeof(hw_param_info));

	pr_info("%s dai:%s(%d) hw_params ret: %d\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, ret);

	ret = mcdt_dma_config_init(fe_dai, substream->stream);
	if (ret < 0) {
		pr_err("%s mcdt config init failed\n", __func__);
		return ret;
	}
	sprd_dma_config(substream, params, fe_dai);
	dma_data = get_dma_data_params(fe_dai, substream->stream);
	if (dma_data) {
		if (AUIDO_PCM_24_BIT == data_fmt || 1 == dma_data->use_mcdt)
			dma_data->desc.datawidth = DMA_SLAVE_BUSWIDTH_4_BYTES;
		//else if (data_fmt == AUIDO_PCM_16_BIT)
		//	dma_data->desc.datawidth = DMA_SLAVE_BUSWIDTH_2_BYTES;
	}

	snd_soc_dai_set_dma_data(fe_dai, substream, dma_data);

	return ret;
}

static int fe_dai_dpbf_hw_free(struct snd_pcm_substream *substream,
	struct snd_soc_dai *fe_dai)
{
	struct fe_stream_info_t stream_info;
	int stream = substream->stream;
	int fe_dai_id = fe_dai->id;
	int ret;

	pr_info("%s dai:%s(%d) stream: %s\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, stream_to_str(stream));


	stream_info.id = fe_dai_id;
	stream_info.stream = stream;
	stream_info.channel_id = 0;	/* don't use this param in dsp */

	ret = send_fe_info_to_dsp(FE_CMD_HW_FREE,
		fe_dai_id, stream, &stream_info, sizeof(stream_info));

	pr_info("%s dai:%s(%d) hw_free ret: %d\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, ret);

	return ret;
}

static int fe_dai_dma_hw_free(struct snd_pcm_substream *substream,
	struct snd_soc_dai *fe_dai)
{
	struct fe_stream_info_t stream_info;
	int stream = substream->stream;
	int fe_dai_id = fe_dai->id;
	int ret;

	pr_info("%s dai:%s(%d) stream: %s\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, stream_to_str(stream));


	stream_info.id = fe_dai_id;
	stream_info.stream = stream;
	stream_info.channel_id = 0;	/* don't use this param in dsp */

	ret = send_fe_info_to_dsp(FE_CMD_HW_FREE,
		fe_dai_id, stream, &stream_info, sizeof(stream_info));

	mcdt_dma_deinit(fe_dai, substream->stream);
	pr_info("%s dai:%s(%d) hw_free ret: %d\n", __func__,
		fe_dai_id_to_str(fe_dai_id), fe_dai_id, ret);

	return ret;
}

static int fe_dai_probe(struct snd_soc_dai *fe_dai)
{
	struct snd_soc_dapm_route intercon;
	struct snd_soc_dapm_context *dapm;

	if (!fe_dai || !fe_dai->driver) {
		pr_err("%s invalid params\n", __func__);
		return -EINVAL;
	}
	dapm = snd_soc_component_get_dapm(fe_dai->component);
	memset(&intercon, 0, sizeof(intercon));
	if (fe_dai->driver->playback.stream_name &&
		fe_dai_id_aif_name_playback[fe_dai->driver->id]) {
		dev_dbg(fe_dai->dev, "%s add route for widget %s",
			__func__, fe_dai->driver->playback.stream_name);
		intercon.source = fe_dai->driver->playback.stream_name;
		intercon.sink = fe_dai_id_aif_name_playback[fe_dai->driver->id];
		pr_info("Add route for playback: Src = %s, Sink = %s\n",
				intercon.source, intercon.sink);
		snd_soc_dapm_add_routes(dapm, &intercon, 1);
	}

	if (fe_dai->driver->capture.stream_name &&
		fe_dai_id_aif_name_capture[fe_dai->driver->id]) {
		dev_dbg(fe_dai->dev, "%s add route for widget %s",
			__func__, fe_dai->driver->capture.stream_name);
		intercon.sink = fe_dai->driver->capture.stream_name;
		intercon.source = fe_dai_id_aif_name_capture[fe_dai->driver->id];
		pr_info("Add route for capture:  Src = %s, Sink = %s\n",
				intercon.source, intercon.sink);
		snd_soc_dapm_add_routes(dapm, &intercon, 1);
	}

	return 0;
}

static const struct snd_soc_dai_ops sprd_fe_dai_normal_ops = {
	.probe = fe_dai_probe,
	.startup = fe_dai_startup,
	.shutdown = fe_normal_dai_shutdown,
	.hw_params = fe_dai_dma_hw_params,
	.trigger = fe_dai_trigger,
	.hw_free = fe_dai_dma_hw_free,
};

static const struct snd_soc_dai_ops sprd_fe_dai_dpbf_ops = {
	.probe = fe_dai_probe,
	.startup = fe_dai_startup,
	.shutdown = fe_dai_shutdown,
	.hw_params = fe_dai_dpbf_hw_params,
	.trigger = fe_dai_trigger,
	.hw_free = fe_dai_dpbf_hw_free,
};

static const struct snd_soc_dai_ops sprd_fe_dai_dma_ops = {
	.probe = fe_dai_probe,
	.startup = fe_dai_startup,
	.shutdown = fe_dai_shutdown,
	.hw_params = fe_dai_dma_hw_params,
	.trigger = fe_dai_trigger,
	.hw_free = fe_dai_dma_hw_free,
};

static const struct snd_soc_dai_ops sprd_fe_dai_compress_ops = {
	.probe = fe_dai_probe,
	.startup = fe_dai_startup,
	.shutdown = fe_dai_shutdown,
	.hw_params = fe_dai_dma_hw_params,
	.trigger = fe_dai_trigger,
	.hw_free = fe_dai_dma_hw_free,
	.compress_new = snd_soc_new_compress,
};

static const struct snd_soc_component_driver sprd_fe_dai_component = {
	.name = "sprd-fe-dai-lark",
};

static struct snd_soc_dai_driver sprd_fe_dais[FE_DAI_ID_MAX] = {
	/* 0: FE_DAI_DO_NOT_USE */
	{
		.id = FE_DAI_ID_DO_NOT_USE,
		.name = TO_STRING(FE_DAI_ID_DO_NOT_USE),
		.playback = {
			.stream_name = "FE_DAI_DO_NOT_USE",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 1: FE_DAI_ID_NORMAL_AP01 */
	{
		.id = FE_DAI_ID_NORMAL_AP01,
		.name = TO_STRING(FE_DAI_ID_NORMAL_AP01),
		.playback = {
			.stream_name = "FE_DAI_NORMAL_AP01_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.capture = {
			.stream_name = "FE_DAI_NORMAL_AP01_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_normal_ops,
	},
	/* 2: FE_DAI_ID_NORMAL_AP23 */
	{
		.id = FE_DAI_ID_NORMAL_AP23,
		.name = TO_STRING(FE_DAI_ID_NORMAL_AP23),
		.playback = {
			.stream_name = "FE_DAI_NORMAL_AP23_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.capture = {
			.stream_name = "FE_DAI_NORMAL_AP23_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_normal_ops,
	},
	/* 3: FE_DAI_ID_CAPTURE_DSP */
	{
		.id = FE_DAI_ID_CAPTURE_DSP,
		.name = TO_STRING(FE_DAI_ID_CAPTURE_DSP),
		.capture = {
			.stream_name = "FE_DAI_CAP_DSP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dma_ops,
	},
	/* 4: FE_DAI_ID_FAST_P */
	{
		.id = FE_DAI_ID_FAST_P,
		.name = TO_STRING(FE_DAI_ID_FAST_P),
		.playback = {
			.stream_name = "FE_DAI_FAST_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dma_ops,
	},
	/* 5: FE_DAI_ID_OFFLOAD */
	{
		.id = FE_DAI_ID_OFFLOAD,
		.name = TO_STRING(FE_DAI_ID_OFFLOAD),
		.playback = {
			.stream_name = "FE_DAI_OFFLOAD_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_compress_ops,
	},
	/* 6: FE_DAI_ID_VOICE */
	{
		.id = FE_DAI_ID_VOICE,
		.name = TO_STRING(FE_DAI_ID_VOICE),
		.playback = {
			.stream_name = "FE_DAI_VOICE_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.capture = {
			.stream_name = "FE_DAI_VOICE_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dma_ops,
	},
	/* 7: FE_DAI_ID_VOIP */
	{
		.id = FE_DAI_ID_VOIP,
		.name = TO_STRING(FE_DAI_ID_VOIP),
		.playback = {
			.stream_name = "FE_DAI_VOIP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.capture = {
			.stream_name = "FE_DAI_VOIP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 8: FE_DAI_ID_FM */
	{
		.id = FE_DAI_ID_FM,
		.name = TO_STRING(FE_DAI_ID_FM),
		.playback = {
			.stream_name = "FE_DAI_FM_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 9: FE_DAI_ID_FM_CAPTURE_AP */
	{
		.id = FE_DAI_ID_FM_CAPTURE_AP,
		.name = TO_STRING(FE_DAI_ID_FM_CAPTURE_AP),
		.capture = {
			.stream_name = "FE_DAI_FM_CAP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 10: FE_DAI_ID_VOICE_CAPTURE */
	{
		.id = FE_DAI_ID_VOICE_CAPTURE,
		.name = TO_STRING(FE_DAI_ID_VOICE_CAPTURE),
		.capture = {
			.stream_name = "FE_DAI_VOICE_CAP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 11: FE_DAI_ID_LOOP */
	{
		.id = FE_DAI_ID_LOOP,
		.name = TO_STRING(FE_DAI_ID_LOOP),
		.playback = {
			.stream_name = "FE_DAI_LOOP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.capture = {
			.stream_name = "FE_DAI_LOOP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 12: FE_DAI_ID_A2DP_OFFLOAD */
	{
		.id = FE_DAI_ID_A2DP_OFFLOAD,
		.name = TO_STRING(FE_DAI_ID_A2DP_OFFLOAD),
		.playback = {
			.stream_name = "FE_DAI_A2DP_OFFLOAD_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_compress_ops,
	},
	/* 13: FE_DAI_ID_A2DP_PCM */
	{
		.id = FE_DAI_ID_A2DP_PCM,
		.name = TO_STRING(FE_DAI_ID_A2DP_PCM),
		.playback = {
			.stream_name = "FE_DAI_A2DP_PCM_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 14: FE_DAI_ID_FM_CAP_DSP */
	{
		.id = FE_DAI_ID_FM_CAP_DSP,
		.name = TO_STRING(FE_DAI_ID_FM_CAP_DSP),
		.capture = {
			.stream_name = "FE_DAI_FM_CAP_DSP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 15: FE_DAI_ID_BTSCO_CAP_DSP */
	{
		.id = FE_DAI_ID_BTSCO_CAP_DSP,
		.name = TO_STRING(FE_DAI_ID_BTSCO_CAP_DSP),
		.capture = {
			.stream_name = "FE_DAI_BTSCO_CAP_DSP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 16: FE_DAI_ID_FM_DSP */
	{
		.id = FE_DAI_ID_FM_DSP,
		.name = TO_STRING(FE_DAI_ID_FM_DSP),
		.playback = {
			.stream_name = "FE_DAI_FM_DSP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 17: FE_DAI_ID_DUMP */
	{
		.id = FE_DAI_ID_DUMP,
		.name = TO_STRING(FE_DAI_ID_DUMP),
		.capture = {
			.stream_name = "FE_DAI_DUMP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 18: FE_DAI_ID_BTSCO_CAP_AP */
	{
		.id = FE_DAI_ID_BTSCO_CAP_AP,
		.name = TO_STRING(FE_DAI_ID_BTSCO_CAP_AP),
		.capture = {
			.stream_name = "FE_DAI_BTCAP_AP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 19: FE_DAI_ID_VOICE_PCM_P*/
	{
		.id = FE_DAI_ID_VOICE_PCM_P,
		.name = TO_STRING(FE_DAI_ID_VOICE_PCM_P),
		.playback = {
			.stream_name = "FE_DAI_VOICE_PCM_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 20: FE_DAI_ID_CODEC_TEST */
	{
		.id = FE_DAI_ID_CODEC_TEST,
		.name = TO_STRING(FE_DAI_ID_CODEC_TEST),
		.playback = {
			.stream_name = "FE_DAI_CODEC_TEST_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.capture = {
			.stream_name = "FE_DAI_CODEC_TEST_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = (SNDRV_PCM_FMTBIT_S16_LE |
					SNDRV_PCM_FMTBIT_S24_LE),
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
	},
	/* 21: FE_DAI_ID_HFP */
	{
		.id = FE_DAI_ID_HFP,
		.name = TO_STRING(FE_DAI_ID_HFP),
		.playback = {
			.stream_name = "FE_DAI_HFP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.capture = {
			.stream_name = "FE_DAI_HFP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 22: FE_DAI_ID_RECOGNISE_CAPTURE */
	{
		.id = FE_DAI_ID_RECOGNISE_CAPTURE,
		.name = TO_STRING(FE_DAI_ID_RECOGNISE_CAPTURE),
		.capture = {
			.stream_name = "FE_DAI_RECOGNISE_CAP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 23: FE_DAI_ID_HIFI_P */
	{
		.id = FE_DAI_ID_HIFI_P,
		.name = TO_STRING(FE_DAI_ID_HIFI_P),
		.playback = {
			.stream_name = "FE_DAI_HIFI_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 24: FE_DAI_ID_HIFI_FAST_P */
	{
		.id = FE_DAI_ID_HIFI_FAST_P,
		.name = TO_STRING(FE_DAI_ID_HIFI_FAST_P),
		.playback = {
			.stream_name = "FE_DAI_HIFI_FAST_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 25: FE_DAI_ID_DP_P */
	{
		.id = FE_DAI_ID_DP_P,
		.name = "DisplayPort MultiMedia",
		.playback = {
			.stream_name = "DisplayPort MultiMedia Playback",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = (SNDRV_PCM_FMTBIT_S16_LE |
						SNDRV_PCM_FMTBIT_S24_LE |
						SNDRV_PCM_FMTBIT_S32_LE),
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
	},
	/* 26: FE_DAI_ID_MM_P */
	{
		.id = FE_DAI_ID_MM_P,
		.name = TO_STRING(FE_DAI_ID_MM_P),
		.playback = {
			.stream_name = "FE_DAI_MM_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = (SNDRV_PCM_FMTBIT_S16_LE |
						SNDRV_PCM_FMTBIT_S24_LE |
						SNDRV_PCM_FMTBIT_S32_LE),
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 27: FE_DAI_ID_RECOGNITION */
	{
		.id = FE_DAI_ID_RECOGNITION,
		.name = TO_STRING(FE_DAI_ID_RECOGNITION),
		.capture = {
			.stream_name = "FE_DAI_RECOGNITION_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 28: FE_DAI_ID_VTS_VIRT */
	{
		.id = FE_DAI_ID_VTS_VIRT,
		.name = TO_STRING(FE_DAI_ID_VTS_VIRT),
		.capture = {
			.stream_name = "FE_DAI_VTS_VIRT_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 29: FE_DAI_ID_FAST_DPBF_P */
	{
		.id = FE_DAI_ID_FAST_DPBF_P,
		.name = TO_STRING(FE_DAI_ID_FAST_DPBF_P),
		.playback = {
			.stream_name = "FE_DAI_FAST_DPBF_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 30: FE_DAI_ID_CAPTURE_DPBF */
	{
		.id = FE_DAI_ID_CAPTURE_DPBF,
		.name = TO_STRING(FE_DAI_ID_CAPTURE_DPBF),
		.capture = {
			.stream_name = "FE_DAI_CAPTURE_DPBF_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 31: FE_DAI_ID_TDM0_DSP_P */
	{
		.id = FE_DAI_ID_TDM0_DSP_P,
		.name = TO_STRING(FE_DAI_ID_TDM0_DSP_P),
		.playback = {
			.stream_name = "FE_DAI_TDM0_DSP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 384000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 32: FE_DAI_ID_TDM1_DSP_P */
	{
		.id = FE_DAI_ID_TDM1_DSP_P,
		.name = TO_STRING(FE_DAI_ID_TDM1_DSP_P),
		.playback = {
			.stream_name = "FE_DAI_TDM1_DSP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 384000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 33: FE_DAI_ID_TDM2_DSP_P */
	{
		.id = FE_DAI_ID_TDM2_DSP_P,
		.name = TO_STRING(FE_DAI_ID_TDM2_DSP_P),
		.playback = {
			.stream_name = "FE_DAI_TDM2_DSP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 384000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 34: FE_DAI_ID_TDM3_DSP_P */
	{
		.id = FE_DAI_ID_TDM3_DSP_P,
		.name = TO_STRING(FE_DAI_ID_TDM3_DSP_P),
		.playback = {
			.stream_name = "FE_DAI_TDM3_DSP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 384000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 35: FE_DAI_ID_TDM_DSP_C */
	{
		.id = FE_DAI_ID_TDM_DSP_C,
		.name = TO_STRING(FE_DAI_ID_TDM_DSP_C),
		.capture = {
			.stream_name = "FE_DAI_TDM_DSP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 16,
			.rate_min = 8000,
			.rate_max = 384000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 36: FE_DAI_ID_USS */
	{
		.id = FE_DAI_ID_USS,
		.name = TO_STRING(FE_DAI_ID_USS),
		.playback = {
			.stream_name = "FE_DAI_USS_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.capture = {
			.stream_name = "FE_DAI_USS_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
	/* 37: FE_DAI_ID_HDMI_C */
	{
		.id = FE_DAI_ID_HDMI_C,
		.name = TO_STRING(FE_DAI_ID_HDMI_C),
		.capture = {
			.stream_name = "FE_DAI_HDMI_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_FE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 384000,
		},
		.ops = &sprd_fe_dai_dpbf_ops,
	},
};

static int sprd_fe_dai_dev_probe(struct platform_device *pdev)
{
	int ret;
	struct sprd_fe_dai_t *fe_dai;

	pr_info("Enter into %s()\n", __func__);
	fe_dai = devm_kzalloc(&pdev->dev,
		sizeof(struct sprd_fe_dai_t), GFP_KERNEL);
	if (fe_dai == NULL)
		return -ENOMEM;
	fe_dai->is_openned = false;

	if (!fe_dai->is_openned && !(aud_ipc_ch_open(AMSG_CH_FE_DAI)))
		fe_dai->is_openned = true;

	platform_set_drvdata(pdev, fe_dai);

	dev_dbg(&pdev->dev, "%s: dev name %s\n", __func__,
		dev_name(&pdev->dev));
	ret = snd_soc_register_component(&pdev->dev, &sprd_fe_dai_component,
		sprd_fe_dais, ARRAY_SIZE(sprd_fe_dais));

	pm_runtime_set_active(&pdev->dev);
	pm_runtime_enable(&pdev->dev);
	dev_info(&pdev->dev, "<-- agdsp_pd is enabled for THIS device now\n");

	return ret;
}

static int sprd_fe_dai_dev_remove(struct platform_device *pdev)
{
	snd_soc_unregister_component(&pdev->dev);
	return 0;
}

static const struct of_device_id sprd_dai_fe_dt_match[] = {
	{.compatible = "unisoc,lark-fe-dai"},
	{},
};

struct platform_driver sprd_fe_dai_lark_driver = {
	.probe  = sprd_fe_dai_dev_probe,
	.remove = sprd_fe_dai_dev_remove,
	.driver = {
		.name = "sprd-fe-dai-lark",
		.owner = THIS_MODULE,
		.of_match_table = sprd_dai_fe_dt_match,
	},
};

MODULE_DESCRIPTION("SPRD ASoC FE DAI driver");
MODULE_LICENSE("GPL");
