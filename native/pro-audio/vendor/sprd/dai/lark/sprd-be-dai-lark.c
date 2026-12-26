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
#define pr_fmt(fmt) pr_sprd_fmt(" BE DAI ") ""fmt

#include <linux/device.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/string.h>
#include <sound/core.h>
#include <sound/pcm_params.h>
#include <sound/soc.h>
#include <linux/pm_runtime.h>

#include "audio-dai.h"
#include "hfifo_ap.h"
#include "audio-sipc.h"
#include "sprd-string.h"
#include "sprd-platform-pcm-routing-lark.h"
#include "sprd-be-dai-lark.h"
#include "audio_module_kctr.h"

#define TO_STRING(e) #e
#define SPRD_BE_PCM_FORMATS	(SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_S24_LE | \
				SNDRV_PCM_FMTBIT_S24_3LE | SNDRV_PCM_FMTBIT_S32_LE)

static const char *stream_to_str(int stream)
{
	return (stream == SNDRV_PCM_STREAM_PLAYBACK) ?
		"playback" : "capture";
}

static const char *dai_id_to_str(int dai_id)
{
	const char * const dai_id_str[BE_DAI_ID_MAX] = {
		[BE_DAI_ID_VBC_DA0_CODEC] = TO_STRING(BE_DAI_ID_VBC_DA0_CODEC),
		[BE_DAI_ID_VBC_DA0_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_DA0_NONE_CODEC),
		[BE_DAI_ID_VBC_DA1_CODEC] = TO_STRING(BE_DAI_ID_VBC_DA1_CODEC),
		[BE_DAI_ID_VBC_DA1_BT] = TO_STRING(BE_DAI_ID_VBC_DA1_BT),
		[BE_DAI_ID_VBC_DA2_CODEC] = TO_STRING(BE_DAI_ID_VBC_DA2_CODEC),
		[BE_DAI_ID_VBC_DA2_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_DA2_NONE_CODEC),
		[BE_DAI_ID_VBC_DA3_HIFI_CODEC] = TO_STRING(BE_DAI_ID_VBC_DA3_HIFI_CODEC),
		[BE_DAI_ID_VBC_DA3_HIFI_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_DA3_HIFI_NONE_CODEC),
		[BE_DAI_ID_VBC_AP01_DA0_CODEC] = TO_STRING(BE_DAI_ID_VBC_AP01_DA0_CODEC),
		[BE_DAI_ID_VBC_AP01_DA1_CODEC] = TO_STRING(BE_DAI_ID_VBC_AP01_DA1_CODEC),
		[BE_DAI_ID_VBC_AP01_DA1_BT] = TO_STRING(BE_DAI_ID_VBC_AP01_DA1_BT),
		[BE_DAI_ID_VBC_AP23_DA0_CODEC] = TO_STRING(BE_DAI_ID_VBC_AP23_DA0_CODEC),
		[BE_DAI_ID_VBC_AP23_DA1_CODEC] = TO_STRING(BE_DAI_ID_VBC_AP23_DA1_CODEC),
		[BE_DAI_ID_VBC_AP23_DA1_BT] = TO_STRING(BE_DAI_ID_VBC_AP23_DA1_BT),
		[BE_DAI_ID_VBC_FM_DA0_CODEC] = TO_STRING(BE_DAI_ID_VBC_FM_DA0_CODEC),
		[BE_DAI_ID_VBC_FM_DA0_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_FM_DA0_NONE_CODEC),
		[BE_DAI_ID_VBC_FM_DA1_CODEC] = TO_STRING(BE_DAI_ID_VBC_FM_DA1_CODEC),
		[BE_DAI_ID_VBC_FM_DA1_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_FM_DA1_NONE_CODEC),
		[BE_DAI_ID_VBC_DA7_CODEC] = TO_STRING(BE_DAI_ID_VBC_DA7_CODEC),
		[BE_DAI_ID_VBC_DA7_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_DA7_NONE_CODEC),
		[BE_DAI_ID_VBC_AD0_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD0_CODEC),
		[BE_DAI_ID_VBC_AD0_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD0_NONE_CODEC),
		[BE_DAI_ID_VBC_AD1_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD1_CODEC),
		[BE_DAI_ID_VBC_AD1_BT] = TO_STRING(BE_DAI_ID_VBC_AD1_BT),
		[BE_DAI_ID_VBC_AD2_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD2_CODEC),
		[BE_DAI_ID_VBC_AD2_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD2_NONE_CODEC),
		[BE_DAI_ID_VBC_AD3_FM_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD3_FM_NONE_CODEC),
		[BE_DAI_ID_VBC_AD4_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD4_CODEC),
		[BE_DAI_ID_VBC_AD4_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD4_NONE_CODEC),
		[BE_DAI_ID_VBC_AD5_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD5_CODEC),
		[BE_DAI_ID_VBC_AD5_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD5_NONE_CODEC),
		[BE_DAI_ID_VBC_AD6_AP01_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD6_AP01_CODEC),
		[BE_DAI_ID_VBC_AD6_AP01_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD6_AP01_NONE_CODEC),
		[BE_DAI_ID_VBC_AD7_AP23_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD7_AP23_CODEC),
		[BE_DAI_ID_VBC_AD7_AP23_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD7_AP23_NONE_CODEC),
		[BE_DAI_ID_VBC_AD8_AP01_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD8_AP01_CODEC),
		[BE_DAI_ID_VBC_AD8_AP01_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD8_AP01_NONE_CODEC),
		[BE_DAI_ID_VBC_AD9_AP23_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD9_AP23_CODEC),
		[BE_DAI_ID_VBC_AD9_AP23_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD9_AP23_NONE_CODEC),
		[BE_DAI_ID_VOICE_CAP] = TO_STRING(BE_DAI_ID_VOICE_CAP),
		[BE_DAI_ID_VOICE_PLAY] = TO_STRING(BE_DAI_ID_VOICE_PLAY),
		[BE_DAI_ID_RECOGNITION_VAD] = TO_STRING(BE_DAI_ID_RECOGNITION_VAD),
		[BE_DAI_ID_TDM0_DSP_P] = TO_STRING(BE_DAI_ID_TDM0_DSP_P),
		[BE_DAI_ID_TDM1_DSP_P] = TO_STRING(BE_DAI_ID_TDM1_DSP_P),
		[BE_DAI_ID_TDM2_DSP_P] = TO_STRING(BE_DAI_ID_TDM2_DSP_P),
		[BE_DAI_ID_TDM3_DSP_P] = TO_STRING(BE_DAI_ID_TDM3_DSP_P),
		[BE_DAI_ID_TDM_DSP_C] = TO_STRING(BE_DAI_ID_TDM_DSP_C),
		[BE_DAI_ID_RECOGNITION_INT] = TO_STRING(BE_DAI_ID_RECOGNITION_INT),
		[BE_DAI_ID_VBC_AD0_AD1_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD0_AD1_CODEC),
		[BE_DAI_ID_VTS_VAD] = TO_STRING(BE_DAI_ID_VTS_VAD),
		[BE_DAI_ID_SIM_OUTPUT] = TO_STRING(BE_DAI_ID_SIM_OUTPUT),
		[BE_DAI_ID_SIM_INPUT] = TO_STRING(BE_DAI_ID_SIM_INPUT),
		[BE_DAI_ID_SIM_OUTPUT_LOOP] = TO_STRING(BE_DAI_ID_SIM_OUTPUT_LOOP),
		[BE_DAI_ID_VBC_A2DP_OFFLOAD] = TO_STRING(BE_DAI_ID_VBC_A2DP_OFFLOAD),
		[BE_DAI_ID_VBC_BLE_BROADCAST] = TO_STRING(BE_DAI_ID_VBC_BLE_BROADCAST),
		[BE_DAI_ID_VBC_BLE_IN] = TO_STRING(BE_DAI_ID_VBC_BLE_IN),
		[BE_DAI_ID_USB_OFFLOAD_P] = TO_STRING(BE_DAI_ID_USB_OFFLOAD_P),
		[BE_DAI_ID_USB_OFFLOAD_C] = TO_STRING(BE_DAI_ID_USB_OFFLOAD_C),
		[BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC] = TO_STRING(BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC),
	};

	if (dai_id >= BE_DAI_ID_MAX) {
		pr_err("invalid dai_id %d\n", dai_id);
		return "";
	}
	if (!dai_id_str[dai_id]) {
		pr_err("null dai_id string dai_id=%d\n", dai_id);
		return "";
	}

	return dai_id_str[dai_id];
}

static char *be_dai_id_aif_name_playback[BE_DAI_ID_MAX] = {
	[BE_DAI_ID_VBC_DA0_CODEC] = "BE_IF_VBC_DA0_CODEC",
	[BE_DAI_ID_VBC_DA0_NONE_CODEC] = "BE_IF_VBC_DA0_NONE_CODEC",
	[BE_DAI_ID_VBC_DA1_CODEC] = "BE_IF_VBC_DA1_CODEC",
	[BE_DAI_ID_VBC_DA1_BT] = "BE_IF_VBC_DA1_BT",
	[BE_DAI_ID_VBC_DA2_CODEC] = "BE_IF_VBC_DA2_CODEC",
	[BE_DAI_ID_VBC_DA2_NONE_CODEC] = "BE_IF_VBC_DA2_NONE_CODEC",
	[BE_DAI_ID_VBC_DA3_HIFI_CODEC] = "BE_IF_VBC_DA3_HIFI_CODEC",
	[BE_DAI_ID_VBC_DA3_HIFI_NONE_CODEC] = "BE_IF_VBC_DA3_HIFI_NONE_CODEC",
	[BE_DAI_ID_VBC_AP01_DA0_CODEC] = "BE_IF_VBC_AP01_DA0_CODEC",
	[BE_DAI_ID_VBC_AP01_DA1_CODEC] = "BE_IF_VBC_AP01_DA1_CODEC",
	[BE_DAI_ID_VBC_AP01_DA1_BT] = "BE_IF_VBC_AP01_DA1_BT",
	[BE_DAI_ID_VBC_AP23_DA0_CODEC] = "BE_IF_VBC_AP23_DA0_CODEC",
	[BE_DAI_ID_VBC_AP23_DA1_CODEC] = "BE_IF_VBC_AP23_DA1_CODEC",
	[BE_DAI_ID_VBC_AP23_DA1_BT] = "BE_IF_VBC_AP23_DA1_BT",
	[BE_DAI_ID_VBC_FM_DA0_CODEC] = "BE_IF_VBC_FM_DA0_CODEC",
	[BE_DAI_ID_VBC_FM_DA0_NONE_CODEC] = "BE_IF_VBC_FM_DA0_NONE_CODEC",
	[BE_DAI_ID_VBC_FM_DA1_CODEC] = "BE_IF_VBC_FM_DA1_CODEC",
	[BE_DAI_ID_VBC_FM_DA1_NONE_CODEC] = "BE_IF_VBC_FM_DA1_NONE_CODEC",
	[BE_DAI_ID_VBC_DA7_CODEC] = "BE_IF_VBC_DA7_CODEC",
	[BE_DAI_ID_VBC_DA7_NONE_CODEC] = "BE_IF_VBC_DA7_NONE_CODEC",
	[BE_DAI_ID_VBC_AD0_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD0_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD1_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD1_BT] = NULL,
	[BE_DAI_ID_VBC_AD2_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD2_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD3_FM_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD4_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD4_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD5_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD5_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD6_AP01_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD6_AP01_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD7_AP23_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD7_AP23_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD8_AP01_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD8_AP01_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD9_AP23_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD9_AP23_NONE_CODEC] = NULL,
	[BE_DAI_ID_VOICE_CAP] = NULL,
	[BE_DAI_ID_VOICE_PLAY] = "BE_IF_VOICE_PLAY",
	[BE_DAI_ID_RECOGNITION_VAD] = NULL,
	[BE_DAI_ID_TDM0_DSP_P] = "BE_IF_TDM0_DSP_P",
	[BE_DAI_ID_TDM1_DSP_P] = "BE_IF_TDM1_DSP_P",
	[BE_DAI_ID_TDM2_DSP_P] = "BE_IF_TDM2_DSP_P",
	[BE_DAI_ID_TDM3_DSP_P] = "BE_IF_TDM3_DSP_P",
	[BE_DAI_ID_TDM_DSP_C] = NULL,
	[BE_DAI_ID_RECOGNITION_INT] = NULL,
	[BE_DAI_ID_VBC_AD0_AD1_CODEC] = NULL,
	[BE_DAI_ID_VTS_VAD] = NULL,
	[BE_DAI_ID_SIM_OUTPUT] = NULL,
	[BE_DAI_ID_SIM_INPUT] = NULL,
	[BE_DAI_ID_SIM_OUTPUT_LOOP] = NULL,
	[BE_DAI_ID_VBC_A2DP_OFFLOAD] = "BE_IF_VBC_A2DP_OFFLOAD",
	[BE_DAI_ID_VBC_BLE_BROADCAST] = "BE_IF_VBC_BLE_BROADCAST",
	[BE_DAI_ID_VBC_BLE_IN] = NULL,
	[BE_DAI_ID_USB_OFFLOAD_P] = "BE_IF_USB_OFFLOAD_P",
	[BE_DAI_ID_USB_OFFLOAD_C] = NULL,
	[BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC] = NULL,
};

static char *be_dai_id_aif_name_capture[BE_DAI_ID_MAX] = {
	[BE_DAI_ID_VBC_DA0_CODEC] = NULL,
	[BE_DAI_ID_VBC_DA0_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_DA1_CODEC] = NULL,
	[BE_DAI_ID_VBC_DA1_BT] = NULL,
	[BE_DAI_ID_VBC_DA2_CODEC] = NULL,
	[BE_DAI_ID_VBC_DA2_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_DA3_HIFI_CODEC] = NULL,
	[BE_DAI_ID_VBC_DA3_HIFI_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_AP01_DA0_CODEC] = NULL,
	[BE_DAI_ID_VBC_AP01_DA1_CODEC] = NULL,
	[BE_DAI_ID_VBC_AP01_DA1_BT] = NULL,
	[BE_DAI_ID_VBC_AP23_DA0_CODEC] = NULL,
	[BE_DAI_ID_VBC_AP23_DA1_CODEC] = NULL,
	[BE_DAI_ID_VBC_AP23_DA1_BT] = NULL,
	[BE_DAI_ID_VBC_FM_DA0_CODEC] = NULL,
	[BE_DAI_ID_VBC_FM_DA0_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_FM_DA1_CODEC] = NULL,
	[BE_DAI_ID_VBC_FM_DA1_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_DA7_CODEC] = NULL,
	[BE_DAI_ID_VBC_DA7_NONE_CODEC] = NULL,
	[BE_DAI_ID_VBC_AD0_CODEC] = "BE_IF_VBC_AD0_CODEC",
	[BE_DAI_ID_VBC_AD0_NONE_CODEC] = "BE_IF_VBC_AD0_NONE_CODEC",
	[BE_DAI_ID_VBC_AD1_CODEC] = "BE_IF_VBC_AD1_CODEC",
	[BE_DAI_ID_VBC_AD1_BT] = "BE_IF_VBC_AD1_BT",
	[BE_DAI_ID_VBC_AD2_CODEC] = "BE_IF_VBC_AD2_CODEC",
	[BE_DAI_ID_VBC_AD2_NONE_CODEC] = "BE_IF_VBC_AD2_NONE_CODEC",
	[BE_DAI_ID_VBC_AD3_FM_NONE_CODEC] = "BE_IF_VBC_AD3_FM_NONE_CODEC",
	[BE_DAI_ID_VBC_AD4_CODEC] = "BE_IF_VBC_AD4_CODEC",
	[BE_DAI_ID_VBC_AD4_NONE_CODEC] = "BE_IF_VBC_AD4_NONE_CODEC",
	[BE_DAI_ID_VBC_AD5_CODEC] = "BE_IF_VBC_AD5_CODEC",
	[BE_DAI_ID_VBC_AD5_NONE_CODEC] = "BE_IF_VBC_AD5_NONE_CODEC",
	[BE_DAI_ID_VBC_AD6_AP01_CODEC] = "BE_IF_VBC_AD6_AP01_CODEC",
	[BE_DAI_ID_VBC_AD6_AP01_NONE_CODEC] = "BE_IF_VBC_AD6_AP01_NONE_CODEC",
	[BE_DAI_ID_VBC_AD7_AP23_CODEC] = "BE_IF_VBC_AD7_AP23_CODEC",
	[BE_DAI_ID_VBC_AD7_AP23_NONE_CODEC] = "BE_IF_VBC_AD7_AP23_NONE_CODEC",
	[BE_DAI_ID_VBC_AD8_AP01_CODEC] = "BE_IF_VBC_AD8_AP01_CODEC",
	[BE_DAI_ID_VBC_AD8_AP01_NONE_CODEC] = "BE_IF_VBC_AD8_AP01_NONE_CODEC",
	[BE_DAI_ID_VBC_AD9_AP23_CODEC] = "BE_IF_VBC_AD9_AP23_CODEC",
	[BE_DAI_ID_VBC_AD9_AP23_NONE_CODEC] = "BE_IF_VBC_AD9_AP23_NONE_CODEC",
	[BE_DAI_ID_VOICE_CAP] = "BE_IF_VOICE_CAP",
	[BE_DAI_ID_VOICE_PLAY] = NULL,
	[BE_DAI_ID_RECOGNITION_VAD] = "BE_IF_RECOGNITION_VAD",
	[BE_DAI_ID_TDM0_DSP_P] = NULL,
	[BE_DAI_ID_TDM1_DSP_P] = NULL,
	[BE_DAI_ID_TDM2_DSP_P] = NULL,
	[BE_DAI_ID_TDM3_DSP_P] = NULL,
	[BE_DAI_ID_TDM_DSP_C] = "BE_IF_TDM_DSP_C",
	[BE_DAI_ID_RECOGNITION_INT] = "BE_IF_RECOGNITION_INT",
	[BE_DAI_ID_VBC_AD0_AD1_CODEC] = "BE_IF_VBC_AD0_AD1_CODEC",
	[BE_DAI_ID_VTS_VAD] = "BE_IF_VTS_VAD",
	[BE_DAI_ID_SIM_OUTPUT] = NULL,
	[BE_DAI_ID_SIM_INPUT] = NULL,
	[BE_DAI_ID_SIM_OUTPUT_LOOP] = NULL,
	[BE_DAI_ID_VBC_A2DP_OFFLOAD] = NULL,
	[BE_DAI_ID_VBC_BLE_BROADCAST] = NULL,
	[BE_DAI_ID_VBC_BLE_IN] = "BE_IF_VBC_BLE_IN",
	[BE_DAI_ID_USB_OFFLOAD_P] = NULL,
	[BE_DAI_ID_USB_OFFLOAD_C] = "BE_IF_USB_OFFLOAD_C",
	[BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC] = "BE_IF_VBC_AD2_AD4_NONE_CODEC",
};

static int vbc_get_agdsp_access(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u16 enable;
	struct snd_soc_component *be_dai_component = snd_soc_kcontrol_component(kcontrol);
	struct be_dai_priv *be_dai = snd_soc_component_get_drvdata(be_dai_component);

	enable = ucontrol->value.enumerated.item[0];
	mutex_lock(&be_dai->agcp_access_mutex);
	ucontrol->value.integer.value[0] = be_dai->agcp_access_enable;
	mutex_unlock(&be_dai->agcp_access_mutex);

	return true;
}

static int vbc_put_agdsp_aud_access(struct snd_kcontrol *kcontrol,
				    struct snd_ctl_elem_value *ucontrol)
{
	u16 enable;
	int ret = true;
	struct snd_soc_component *be_dai_component = snd_soc_kcontrol_component(kcontrol);
	struct be_dai_priv *be_dai = snd_soc_component_get_drvdata(be_dai_component);

	enable = ucontrol->value.enumerated.item[0];

	pr_info("%s agcp_access_aud_cnt = %d, agcp_access_a2dp_cnt = %d\n",
		__func__, be_dai->agcp_access_aud_cnt,
		be_dai->agcp_access_a2dp_cnt);
	mutex_lock(&be_dai->agcp_access_mutex);
	if (enable) {
		if (be_dai->agcp_access_aud_cnt == 0 &&
		    be_dai->agcp_access_a2dp_cnt == 0) {
			be_dai->agcp_access_aud_cnt++;
			ret = pm_runtime_get_sync(be_dai_component->dev);
			if (ret < 0)
				pr_err("agdsp_access_enable error:%d\n", ret);
			else
				be_dai->agcp_access_enable = 1;
		}
	} else {
		if (be_dai->agcp_access_aud_cnt != 0) {
			be_dai->agcp_access_aud_cnt = 0;
			if (be_dai->agcp_access_a2dp_cnt == 0) {
				pr_info("audio hal agdsp_access_disable\n");
				pm_runtime_mark_last_busy(be_dai_component->dev);
				pm_runtime_put_autosuspend(be_dai_component->dev);
				be_dai->agcp_access_enable = 0;
			}
		}
	}
	mutex_unlock(&be_dai->agcp_access_mutex);

	return ret;
}

static const struct snd_kcontrol_new be_dai_snd_controls[] = {
	SOC_SINGLE_BOOL_EXT("agdsp_access_en", 0,
			    vbc_get_agdsp_access, vbc_put_agdsp_aud_access),
};

static void be_dai_proc_write(struct snd_info_entry *entry,
			   struct snd_info_buffer *buffer)
{
	char line[64];
	u32  channel, cmd, value0, value1, value2, value3;
	int ret;

	while (!snd_info_get_line(buffer, line, sizeof(line))) {
		ret = audio_sscanf_s(line, "%x %x %x %x %x %x", &channel, &cmd,
			&value0, &value1, &value2, &value3);
		if (ret < 0) {
			pr_err("%s, sscanf error\n", __func__);
			break;
		} else if (ret != 6) {
			continue;
		}

		pr_info("%s, channel:0x%x, cmd:0x%x, value0:0x%x, value1:0x%x, value2:0x%x, value3:0x%x\n",
			__func__, channel, cmd, value0, value1, value2, value3);
		aud_send_cmd_no_param(channel, cmd, value0, value1, value2, value3, 2000);
	}
}

static void be_dai_proc_read(struct snd_info_entry *entry,
			  struct snd_info_buffer *buffer)
{
	pr_info("%s, not supported yet\n", __func__);
}

static void be_dai_proc_init(struct snd_soc_component *codec)
{
	struct snd_info_entry *entry;
	struct snd_card *card = codec->card->snd_card;

	if (!snd_card_proc_new(card, "be_dai", &entry))
		snd_info_set_text_ops(entry, codec, be_dai_proc_read);
	entry->c.text.write = be_dai_proc_write;
	entry->mode |= 0200;
}

static int be_dai_soc_probe(struct snd_soc_component *be_dai_component)
{
	struct be_dai_priv *be_dai = snd_soc_component_get_drvdata(be_dai_component);
	struct snd_soc_dapm_context *dapm = snd_soc_component_get_dapm(be_dai_component);

	pr_info("Enter into %s()\n", __func__);

	be_dai->be_dai_component = be_dai_component;
	be_dai_proc_init(be_dai_component);

	snd_soc_dapm_ignore_suspend(dapm, "BE_DAI_VBC_DA0_CODEC");
	snd_soc_dapm_ignore_suspend(dapm, "BE_DAI_VBC_DA1_CODEC");
	snd_soc_dapm_ignore_suspend(dapm, "BE_DAI_VBC_FM_DA0_CODEC");
	snd_soc_dapm_ignore_suspend(dapm, "BE_DAI_VBC_FM_DA1_CODEC");
	snd_soc_dapm_ignore_suspend(dapm, "BE_DAI_VBC_AD0_CODEC");
	snd_soc_dapm_ignore_suspend(dapm, "BE_DAI_VBC_AD1_CODEC");

	return 0;
}

static void be_dai_soc_remove(struct snd_soc_component *be_dai_component)
{

}

static const struct snd_soc_component_driver be_dai_component = {
	.probe = be_dai_soc_probe,
	.remove = be_dai_soc_remove,
	.controls = be_dai_snd_controls,
	.num_controls = ARRAY_SIZE(be_dai_snd_controls),
};

static int be_dai_probe(struct snd_soc_dai *dai)
{
	struct snd_soc_dapm_route intercon;

	if (!dai || !dai->driver) {
		pr_err("%s Invalid params\n", __func__);
		return -EINVAL;
	}
	memset(&intercon, 0, sizeof(intercon));
	if (dai->driver->playback.stream_name &&
	    be_dai_id_aif_name_playback[dai->driver->id]) {
		dev_dbg(dai->dev, "%s: add route for widget %s",
			__func__, dai->driver->playback.stream_name);
		intercon.source = be_dai_id_aif_name_playback[dai->driver->id];
		intercon.sink = dai->driver->playback.stream_name;
		pr_info("Add route for playback: Src = %s, Sink = %s\n",
				intercon.source, intercon.sink);
		snd_soc_dapm_add_routes(&dai->component->dapm, &intercon, 1);
	}
	if (dai->driver->capture.stream_name &&
	    be_dai_id_aif_name_capture[dai->driver->id]) {
		dev_dbg(dai->dev, "%s: add route for widget %s",
			__func__, dai->driver->capture.stream_name);
		intercon.sink = be_dai_id_aif_name_capture[dai->driver->id];
		intercon.source = dai->driver->capture.stream_name;
		pr_info("Add route for capture:  Src = %s, Sink = %s\n",
				intercon.source, intercon.sink);
		snd_soc_dapm_add_routes(&dai->component->dapm, &intercon, 1);
	}

	return 0;
}

static void set_be_status(struct be_dai_priv *be_dai, int be_dai_id, int value)
{
	switch (be_dai_id) {
	case BE_DAI_ID_VBC_DA0_CODEC:
		atomic_set(&be_dai->be_status[BE_STATUS_DA0_CODEC], value);
		break;
	case BE_DAI_ID_VBC_DA0_NONE_CODEC:
		atomic_set(&be_dai->be_status[BE_STATUS_DA0_NONE_CODEC], value);
		break;
	case BE_DAI_ID_VBC_DA1_CODEC:
		atomic_set(&be_dai->be_status[BE_STATUS_DA1_CODEC], value);
		break;
	case BE_DAI_ID_USB_OFFLOAD_P:
		atomic_set(&be_dai->be_status[BE_STATUS_USB_OFFLOAD_P], value);
		break;
	case BE_DAI_ID_USB_OFFLOAD_C:
		atomic_set(&be_dai->be_status[BE_STATUS_USB_OFFLOAD_C], value);
		break;
	default:
		break;
	}
}

static int read_be_status(struct be_dai_priv *be_dai, int be_dai_id)
{
	int ret = 0;

	switch (be_dai_id) {
	case BE_DAI_ID_VBC_DA0_CODEC:
		ret = atomic_read(&be_dai->be_status[BE_STATUS_DA0_CODEC]);
		break;
	case BE_DAI_ID_VBC_DA0_NONE_CODEC:
		ret = atomic_read(&be_dai->be_status[BE_STATUS_DA0_NONE_CODEC]);
		break;
	case BE_DAI_ID_VBC_DA1_CODEC:
		ret = atomic_read(&be_dai->be_status[BE_STATUS_DA1_CODEC]);
		break;
	case BE_DAI_ID_USB_OFFLOAD_P:
		ret = atomic_read(&be_dai->be_status[BE_STATUS_USB_OFFLOAD_P]);
		break;
	case BE_DAI_ID_USB_OFFLOAD_C:
		ret = atomic_read(&be_dai->be_status[BE_STATUS_USB_OFFLOAD_C]);
		break;
	default:
		break;
	}

	return ret;
}

static int send_be_info_to_dsp(u32 command, int be_dai_id,
		int stream, void *param, size_t param_size)
{
	int ret = 0;

	pr_info("%s, cmd = %d, be_dai_id = %d, stream = %d\n",
		__func__, command, be_dai_id, stream);

	ret = aud_send_cmd(AMSG_CH_BE_DAI, be_dai_id, stream,
		command, param, param_size, BE_CMD_TIMEOUT);

	return ret;
}

static void be_dai_send_usb_disconnect(int stream, int status, void *data)
{
	struct be_usb_disconnect_t be_usb_disconnect;
	struct be_dai_priv *be_dai = (struct be_dai_priv *)data;
	int be_dai_id;
	int ret;

	if (stream == SNDRV_PCM_STREAM_PLAYBACK)
		be_dai_id = BE_DAI_ID_USB_OFFLOAD_P;
	else
		be_dai_id = BE_DAI_ID_USB_OFFLOAD_C;

	if (!be_dai) {
		pr_err("%s: be dai priv data is NULL!\n", __func__);
		return;
	}

	be_usb_disconnect.stream_info.id = be_dai_id;
	be_usb_disconnect.stream_info.stream = stream;
	be_usb_disconnect.disconnect = status;

	pr_info("%s, stream = %d, status = %d\n",
		__func__, stream, status);

	ret = send_be_info_to_dsp(BE_CMD_USB_OFFLOAD_CTRL, be_dai_id,
		stream, &be_usb_disconnect, sizeof(be_usb_disconnect));
	if (ret)
		pr_err("%s: send to dsp failed(%d)\n", __func__, ret);

	if (read_be_status(be_dai, be_dai_id)) {
		pr_info("%s send a trigger off for %s\n", __func__, dai_id_to_str(be_dai_id));
		aud_send_cmd_no_wait(AMSG_CH_BE_DAI, BE_CMD_TRIGGER,
			be_dai_id, stream, SNDRV_PCM_TRIGGER_STOP, 0);
		/* wait for dsp to do trigger off action */
		mdelay(5);
		/* allow the next trigger on cmd sned to dsp */
		set_be_status(be_dai, be_dai_id, 0);
	}
}

static int be_dai_send_usb_hw_params(int stream,
		struct usb_offload_hw_param_t *offload_params,
		struct usb_pcm_info_t *usb_pcm_info)
{
	struct be_usb_hw_param_t be_usb_hw_param;
	u16 data_fmt;
	u16 period_size;
	u16 period_count;
	int be_dai_id;
	int ret = 0;

	if (stream == SNDRV_PCM_STREAM_PLAYBACK)
		be_dai_id = BE_DAI_ID_USB_OFFLOAD_P;
	else
		be_dai_id = BE_DAI_ID_USB_OFFLOAD_C;

	memset(&be_usb_hw_param, 0, sizeof(be_usb_hw_param));

	switch (usb_pcm_info->format) {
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
		pr_err("%s, ERR: not support data fmt = %d", __func__,
			usb_pcm_info->format);
		break;
	}
	period_size = usb_pcm_info->period_size;
	period_count = usb_pcm_info->period_count;
	pr_info("%s fmt = %d, chan = %u, rate = %u, period_size = %u, period_cnt = %u\n",
		__func__, data_fmt, usb_pcm_info->channel,
		usb_pcm_info->samplerate, period_size, period_count);

	be_usb_hw_param.stream_info.id = be_dai_id;
	be_usb_hw_param.stream_info.stream = stream;
	be_usb_hw_param.pcm_info.channel = usb_pcm_info->channel;
	be_usb_hw_param.pcm_info.format = data_fmt;
	be_usb_hw_param.pcm_info.samplerate = usb_pcm_info->samplerate;
	be_usb_hw_param.pcm_info.period_size = usb_pcm_info->period_size;
	be_usb_hw_param.pcm_info.period_count = usb_pcm_info->period_count;

	be_usb_hw_param.usb_params.data_hw_ep = offload_params->data_hw_ep;
	be_usb_hw_param.usb_params.sync_hw_ep = offload_params->sync_hw_ep;
	be_usb_hw_param.usb_params.speed = offload_params->speed;
	be_usb_hw_param.usb_params.sync_type = offload_params->sync_type;
	be_usb_hw_param.usb_params.sync_packet_size = offload_params->sync_packet_size;
	be_usb_hw_param.usb_params.max_packet_size = offload_params->max_packet_size;

	ret = send_be_info_to_dsp(BE_CMD_HW_PARAMS, be_dai_id, stream,
		&be_usb_hw_param,  sizeof(be_usb_hw_param));

	pr_info("%s dai:%s(%d) hw_params ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	return ret;
}

static int be_dai_common_startup(struct snd_pcm_substream *substream,
			      struct snd_soc_dai *dai)
{
	struct be_stream_info_t startup_stream_info;
	int stream = substream->stream;
	int be_dai_id = dai->id;
	int ret = 0;
	struct snd_soc_pcm_runtime *be_rtd = asoc_substream_to_rtd(substream);
	struct snd_soc_component *component;
	int i;

	pr_info("%s dai:%s(%d) %s\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream));

	startup_stream_info.id = be_dai_id;
	startup_stream_info.stream = stream;

	ret = send_be_info_to_dsp(BE_CMD_STARTUP, be_dai_id, stream,
		&startup_stream_info, sizeof(startup_stream_info));

	if (be_dai_id == BE_DAI_ID_VTS_VAD) {
		for_each_rtd_components(be_rtd, i, component) {
			pm_runtime_mark_last_busy(component->dev);
			pm_runtime_put_autosuspend(component->dev);
		}
		pr_info("%s, pd of be devices put\n", __func__);
	}

	pr_info("%s dai:%s(%d) startup ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	return ret;
}

static void be_dai_common_shutdown(struct snd_pcm_substream *substream,
			      struct snd_soc_dai *dai)
{
	struct be_stream_info_t shutdown_stream_info;
	int stream = substream->stream;
	int be_dai_id = dai->id;
	int ret = 0;
	struct snd_soc_pcm_runtime *be_rtd = asoc_substream_to_rtd(substream);
	struct snd_soc_component *component;
	int i;

	pr_info("%s dai:%s(%d) %s\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream));

	if (be_dai_id == BE_DAI_ID_VTS_VAD) {
		for_each_rtd_components(be_rtd, i, component) {
			ret = pm_runtime_get_sync(component->dev);
			if (ret < 0 && ret != -EACCES)
				dev_err(component->dev, "%s, pd enable failed, ret=%d!\n",
					__func__, ret);
		}
		pr_info("%s, pd of be devices get\n", __func__);
	}

	shutdown_stream_info.id = be_dai_id;
	shutdown_stream_info.stream = stream;

	ret = send_be_info_to_dsp(BE_CMD_SHUTDOWN, be_dai_id, stream,
		&shutdown_stream_info, sizeof(shutdown_stream_info));

	pr_info("%s dai:%s(%d) shutdown ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

}

static int be_dai_common_trigger(struct snd_pcm_substream *substream,
				int cmd, struct snd_soc_dai *dai)
{
	struct be_stream_info_t trigger_info;
	struct be_dai_priv *be_dai = dev_get_drvdata(dai->dev);
	struct snd_soc_pcm_runtime *be_rtd = asoc_substream_to_rtd(substream);
	struct snd_soc_dpcm *dpcm;
	int stream = substream->stream;
	int be_dai_id = dai->id;
	int ret = 0;
	int fe_cnt = 0;

	pr_info("%s dai:%s(%d) %s cmd:%d\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream), cmd);

	trigger_info.id = be_dai_id;
	trigger_info.stream = stream;

	if (stream == SNDRV_PCM_STREAM_PLAYBACK) {
		if (cmd == SNDRV_PCM_TRIGGER_START ||
		cmd == SNDRV_PCM_TRIGGER_PAUSE_RELEASE ||
		cmd == SNDRV_PCM_TRIGGER_RESUME) {
			if (read_be_status(be_dai, be_dai_id)) {
				pr_info("%s ignore trigger on\n", __func__);
				return 0;
			}
			set_be_status(be_dai, be_dai_id, 1);
		} else {
			for_each_dpcm_fe(be_rtd, stream, dpcm) {
				fe_cnt++;
			}
			if (fe_cnt > 1) {
				pr_info("%s fe_cnt = %d, ignore trigger off\n", __func__, fe_cnt);
				return 0;
			}
			set_be_status(be_dai, be_dai_id, 0);
		}
	}

	ret = aud_send_cmd_no_wait(AMSG_CH_BE_DAI,
		BE_CMD_TRIGGER, be_dai_id, stream, cmd, 0);

	pr_info("%s dai:%s(%d) trigger ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	return ret;
}

static int be_dai_common_hw_free(struct snd_pcm_substream *substream,
			struct snd_soc_dai *dai)
{
	struct be_stream_info_t hw_free_info;
	struct be_dai_priv *be_dai = dev_get_drvdata(dai->dev);
	int stream = substream->stream;
	int be_dai_id = dai->id;
	int ret = 0;

	pr_info("%s dai:%s(%d) %s\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream));

	hw_free_info.id = be_dai_id;
	hw_free_info.stream = stream;

	ret = send_be_info_to_dsp(BE_CMD_HW_FREE, be_dai_id, stream,
		&hw_free_info, sizeof(hw_free_info));

	set_be_status(be_dai, be_dai_id, 0);

	pr_info("%s dai:%s(%d) hw_free ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	return ret;
}

static int be_dai_common_params(struct snd_pcm_substream *substream,
			struct snd_pcm_hw_params *params, struct snd_soc_dai *dai)
{
	struct be_dummy_hw_param_t be_dummy_hw_param;
	int stream = substream->stream;
	int be_dai_id = dai->id;
	int ret = 0;
	u16 channel;
	u16 data_fmt;
	u32 samplerate;
	u16 period_size;
	u16 period_count;

	pr_info("%s dai:%s(%d) %s\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream));

	memset(&be_dummy_hw_param, 0, sizeof(be_dummy_hw_param));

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
		pr_err("%s, ERR: not support data fmt = %d", __func__,
			params_format(params));
		break;
	}
	samplerate = params_rate(params);
	channel = params_channels(params);
	period_size = params_period_size(params);
	period_count = params_periods(params);
	pr_info("%s data_fmt = %d, chan = %u, rate = %u, period_size = %u, period_count = %u\n",
		__func__, data_fmt, channel, samplerate, period_size, period_count);

	be_dummy_hw_param.stream_info.id = be_dai_id;
	be_dummy_hw_param.stream_info.stream = stream;
	be_dummy_hw_param.pcm_info.channel = channel;
	be_dummy_hw_param.pcm_info.format = data_fmt;
	be_dummy_hw_param.pcm_info.samplerate = samplerate;
	be_dummy_hw_param.pcm_info.period_size = period_size;
	be_dummy_hw_param.pcm_info.period_count = period_count;

	ret = send_be_info_to_dsp(BE_CMD_HW_PARAMS, be_dai_id, stream,
		&be_dummy_hw_param,  sizeof(be_dummy_hw_param));
	pr_info("%s dai:%s(%d) hw_params ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	return ret;
}

static void set_vbc_iis_params(struct vbc_da_hw_param_t *param, int be_dai_id)
{
	const struct audio_module_priv *p_audio_mode = get_audio_module_private_data();

	memcpy(param->vbc_iis_cfg, p_audio_mode->vbc_iis_cfg,
		sizeof(p_audio_mode->vbc_iis_cfg));
	memcpy(param->vbc_iis_tx_cfg, p_audio_mode->vbc_iis_tx_cfg,
		sizeof(p_audio_mode->vbc_iis_tx_cfg));
	memcpy(param->vbc_iis_rx_cfg, p_audio_mode->vbc_iis_rx_cfg,
		sizeof(p_audio_mode->vbc_iis_rx_cfg));
	memcpy(param->vbc_iis_rtx_enable_cfg, p_audio_mode->vbc_iis_rtx_enable_cfg,
		sizeof(p_audio_mode->vbc_iis_rtx_enable_cfg));
	memcpy(param->vbc_iis_tx_sel, p_audio_mode->vbc_iis_tx_sel,
		sizeof(p_audio_mode->vbc_iis_tx_sel));
	memcpy(param->vbc_iis_rx_sel, p_audio_mode->vbc_iis_rx_sel,
		sizeof(p_audio_mode->vbc_iis_rx_sel));
}

static void set_da_params(struct vbc_da_hw_param_t *param, int be_dai_id)
{
	const struct audio_module_priv *p_audio_mode = get_audio_module_private_data();

	param->empty_watermark = 16;

	switch (be_dai_id) {
	case BE_DAI_ID_VBC_DA0_CODEC:
	case BE_DAI_ID_VBC_DA0_NONE_CODEC:
		memcpy(param->vbc_da_mutedg_param, &p_audio_mode->vbc_mdg[VBC_DA0_MDG1],
			4 * sizeof(struct vbc_mdg_params));
		memcpy(&param->vbc_dg_param, &p_audio_mode->vbc_dg[VBC_DA0_DG],
			sizeof(struct vbc_dg_params));
		memcpy(param->vbc_da_mixer_param, &p_audio_mode->vbc_mixer[VBC_DA0_MIXER0],
			2 * sizeof(struct vbc_mixer_params));
		memcpy(&param->vbc_da_path_mux_param, &p_audio_mode->vbc_da_out_sel[VBC_DA0],
			sizeof(struct vbc_da_out_sel_t));
		memcpy(&param->vbc_da_src_param, &p_audio_mode->vbc_src[VBC_DA0_SRC],
			sizeof(struct vbc_src_params));
		memcpy(&param->hfvt_tx_src_param, &p_audio_mode->hfvt_tx_src_sel[TX_SRC0],
			sizeof(struct hfvt_tx_src_para_t));
		break;
	case BE_DAI_ID_VBC_DA1_CODEC:
	case BE_DAI_ID_VBC_DA1_BT:
		memcpy(param->vbc_da_mutedg_param, &p_audio_mode->vbc_mdg[VBC_DA1_MDG1],
			4 * sizeof(struct vbc_mdg_params));
		memcpy(&param->vbc_dg_param, &p_audio_mode->vbc_dg[VBC_DA1_DG],
			sizeof(struct vbc_dg_params));
		memcpy(param->vbc_da_mixer_param, &p_audio_mode->vbc_mixer[VBC_DA1_MIXER0],
			2 * sizeof(struct vbc_mixer_params));
		memcpy(&param->vbc_da_path_mux_param, &p_audio_mode->vbc_da_out_sel[VBC_DA1],
			sizeof(struct vbc_da_out_sel_t));
		memcpy(&param->vbc_da_src_param, &p_audio_mode->vbc_src[VBC_DA1_SRC],
			sizeof(struct vbc_src_params));
		memcpy(&param->hfvt_tx_src_param, &p_audio_mode->hfvt_tx_src_sel[TX_SRC1],
			sizeof(struct hfvt_tx_src_para_t));
		break;
	case BE_DAI_ID_VBC_DA2_CODEC:
	case BE_DAI_ID_VBC_DA2_NONE_CODEC:
		memcpy(param->vbc_da_mutedg_param, &p_audio_mode->vbc_mdg[VBC_ULTRASOUND_MDG],
			sizeof(struct vbc_mdg_params));
		memcpy(&param->vbc_da_path_mux_param, &p_audio_mode->vbc_da_out_sel[VBC_DA2],
			sizeof(struct vbc_da_out_sel_t));
		break;
	case BE_DAI_ID_VBC_DA3_HIFI_CODEC:
	case BE_DAI_ID_VBC_DA3_HIFI_NONE_CODEC:
		memcpy(param->vbc_da_mutedg_param, &p_audio_mode->vbc_mdg[VBC_HIFI_MDG],
			sizeof(struct vbc_mdg_params));
		memcpy(&param->vbc_da_path_mux_param, &p_audio_mode->vbc_da_out_sel[VBC_DA3],
			sizeof(struct vbc_da_out_sel_t));
		memcpy(&param->vbc_da_src_param, &p_audio_mode->vbc_src[VBC_DA3_SRC],
			sizeof(struct vbc_src_params));
		break;
	case BE_DAI_ID_VBC_AP01_DA0_CODEC:
	case BE_DAI_ID_VBC_AP01_DA1_CODEC:
	case BE_DAI_ID_VBC_AP01_DA1_BT:
		memcpy(param->vbc_da_mutedg_param, &p_audio_mode->vbc_mdg[VBC_AP01_MDG],
			sizeof(struct vbc_mdg_params));
		memcpy(&param->vbc_da_path_mux_param, &p_audio_mode->vbc_da_out_sel[VBC_DA4],
			sizeof(struct vbc_da_out_sel_t));
		break;
	case BE_DAI_ID_VBC_AP23_DA0_CODEC:
	case BE_DAI_ID_VBC_AP23_DA1_CODEC:
	case BE_DAI_ID_VBC_AP23_DA1_BT:
		memcpy(param->vbc_da_mutedg_param, &p_audio_mode->vbc_mdg[VBC_AP23_MDG],
			sizeof(struct vbc_mdg_params));
		memcpy(&param->vbc_da_path_mux_param, &p_audio_mode->vbc_da_out_sel[VBC_DA5],
			sizeof(struct vbc_da_out_sel_t));
		break;
	case BE_DAI_ID_VBC_FM_DA0_CODEC:
	case BE_DAI_ID_VBC_FM_DA0_NONE_CODEC:
	case BE_DAI_ID_VBC_FM_DA1_CODEC:
	case BE_DAI_ID_VBC_FM_DA1_NONE_CODEC:
		memcpy(param->vbc_da_mutedg_param, &p_audio_mode->vbc_mdg[VBC_FM_MDG],
			sizeof(struct vbc_mdg_params));
		memcpy(&param->vbc_dg_param, &p_audio_mode->vbc_dg[VBC_DA6_FM_DG],
			sizeof(struct vbc_dg_params));
		memcpy(param->vbc_da_mixer_param, &p_audio_mode->vbc_mixer[VBC_FM_MIXER],
			sizeof(struct vbc_mixer_params));
		memcpy(&param->vbc_da_path_mux_param, &p_audio_mode->vbc_da_out_sel[VBC_DA6],
			sizeof(struct vbc_da_out_sel_t));
		break;
	case BE_DAI_ID_VBC_DA7_CODEC:
	case BE_DAI_ID_VBC_DA7_NONE_CODEC:
		memcpy(param->vbc_da_mutedg_param, &p_audio_mode->vbc_mdg[VBC_ST_MDG],
			sizeof(struct vbc_mdg_params));
		memcpy(&param->vbc_dg_param, &p_audio_mode->vbc_dg[VBC_DA7_ST_DG],
			sizeof(struct vbc_dg_params));
		memcpy(param->vbc_da_mixer_param, &p_audio_mode->vbc_mixer[VBC_ST_MIXER],
			sizeof(struct vbc_mixer_params));
		memcpy(&param->vbc_da_path_mux_param, &p_audio_mode->vbc_da_out_sel[VBC_DA7],
			sizeof(struct vbc_da_out_sel_t));
		memcpy(&param->vbc_da_src_param, &p_audio_mode->vbc_src[VBC_DA7_SRC],
			sizeof(struct vbc_src_params));
		break;
	default:
		break;
	}

}

static int be_dai_vbc_da_hw_params(struct snd_pcm_substream *substream,
			struct snd_pcm_hw_params *params, struct snd_soc_dai *dai)
{
	struct vbc_da_hw_param_t vbc_da_hw_param;
	struct be_dummy_hw_param_t *be_hw_param = &vbc_da_hw_param.be_hw_param;

	int stream = substream->stream;
	int be_dai_id = dai->id;
	int ret = 0;
	u16 channel;
	u16 data_fmt;
	u32 samplerate;
	u16 period_size;
	u16 period_count;

	pr_info("%s dai:%s(%d) %s\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream));

	memset(&vbc_da_hw_param, 0, sizeof(vbc_da_hw_param));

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
		pr_err("%s, ERR: not support data fmt = %d", __func__,
			params_format(params));
		break;
	}
	samplerate = params_rate(params);
	channel = params_channels(params);
	period_size = params_period_size(params);
	period_count = params_periods(params);
	pr_info("%s data_fmt = %d, chan = %u, rate = %u, period_size = %u, period_count = %u\n",
		__func__, data_fmt, channel, samplerate, period_size, period_count);

	be_hw_param->stream_info.id = be_dai_id;
	be_hw_param->stream_info.stream = stream;
	be_hw_param->pcm_info.channel = channel;
	be_hw_param->pcm_info.format = data_fmt;
	be_hw_param->pcm_info.samplerate = samplerate;
	be_hw_param->pcm_info.period_size = period_size;
	be_hw_param->pcm_info.period_count = period_count;

	set_da_params(&vbc_da_hw_param, be_dai_id);
	set_vbc_iis_params(&vbc_da_hw_param, be_dai_id);

	ret = send_be_info_to_dsp(BE_CMD_HW_PARAMS, be_dai_id, stream,
		&vbc_da_hw_param,  sizeof(vbc_da_hw_param));
	pr_info("%s dai:%s(%d) hw_params ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	return ret;
}

static void set_ad_params(struct vbc_ad_hw_param_t *param, int be_dai_id)
{
	const struct audio_module_priv *p_audio_mode = get_audio_module_private_data();

	param->full_watermark = 240;

	switch (be_dai_id) {
	case BE_DAI_ID_VBC_AD0_CODEC:
	case BE_DAI_ID_VBC_AD0_NONE_CODEC:
		memcpy(&param->vbc_dg_param, &p_audio_mode->vbc_dg[VBC_AD0_DG],
			sizeof(struct vbc_dg_params));
		memcpy(&param->vbc_ad_path_mux_param, &p_audio_mode->vbc_ad_in_sel[VBC_AD0],
			sizeof(struct vbc_ad_in_sel_t));
		memcpy(&param->hfvt_rx_src_param, &p_audio_mode->hfvt_rx_src[VBC_AD0],
			sizeof(struct hfvt_rx_src_para_t));
		break;
	case BE_DAI_ID_VBC_AD1_CODEC:
	case BE_DAI_ID_VBC_AD1_BT:
		memcpy(&param->vbc_dg_param, &p_audio_mode->vbc_dg[VBC_AD1_DG],
			sizeof(struct vbc_dg_params));
		memcpy(&param->vbc_ad_path_mux_param, &p_audio_mode->vbc_ad_in_sel[VBC_AD1],
			sizeof(struct vbc_ad_in_sel_t));
		memcpy(&param->hfvt_rx_src_param, &p_audio_mode->hfvt_rx_src[VBC_AD1],
			sizeof(struct hfvt_rx_src_para_t));
		break;
	case BE_DAI_ID_VBC_AD2_CODEC:
	case BE_DAI_ID_VBC_AD2_NONE_CODEC:
		memcpy(&param->vbc_dg_param, &p_audio_mode->vbc_dg[VBC_AD2_DG],
			sizeof(struct vbc_dg_params));
		memcpy(&param->vbc_ad_path_mux_param, &p_audio_mode->vbc_ad_in_sel[VBC_AD2],
			sizeof(struct vbc_ad_in_sel_t));
		memcpy(&param->hfvt_rx_src_param, &p_audio_mode->hfvt_rx_src[VBC_AD2],
			sizeof(struct hfvt_rx_src_para_t));
		break;
	case BE_DAI_ID_VBC_AD3_FM_NONE_CODEC:
		memcpy(&param->vbc_dg_param, &p_audio_mode->vbc_dg[VBC_AD3_DG],
			sizeof(struct vbc_dg_params));
		memcpy(&param->vbc_ad_path_mux_param, &p_audio_mode->vbc_ad_in_sel[VBC_AD3],
			sizeof(struct vbc_ad_in_sel_t));
		memcpy(&param->hfvt_rx_src_param, &p_audio_mode->hfvt_rx_src[VBC_AD3],
			sizeof(struct hfvt_rx_src_para_t));
		break;
	case BE_DAI_ID_VBC_AD4_CODEC:
	case BE_DAI_ID_VBC_AD4_NONE_CODEC:
		memcpy(&param->vbc_dg_param, &p_audio_mode->vbc_dg[VBC_AD4_DG],
			sizeof(struct vbc_dg_params));
		memcpy(&param->vbc_ad_path_mux_param, &p_audio_mode->vbc_ad_in_sel[VBC_AD4],
			sizeof(struct vbc_ad_in_sel_t));
		memcpy(&param->hfvt_rx_src_param, &p_audio_mode->hfvt_rx_src[VBC_AD4],
			sizeof(struct hfvt_rx_src_para_t));
		break;
	case BE_DAI_ID_VBC_AD5_CODEC:
	case BE_DAI_ID_VBC_AD5_NONE_CODEC:
		memcpy(&param->vbc_dg_param, &p_audio_mode->vbc_dg[VBC_AD5_DG],
			sizeof(struct vbc_dg_params));
		memcpy(&param->vbc_ad_path_mux_param, &p_audio_mode->vbc_ad_in_sel[VBC_AD5],
			sizeof(struct vbc_ad_in_sel_t));
		memcpy(&param->hfvt_rx_src_param, &p_audio_mode->hfvt_rx_src[VBC_AD5],
			sizeof(struct hfvt_rx_src_para_t));
		break;
	case BE_DAI_ID_VBC_AD6_AP01_CODEC:
	case BE_DAI_ID_VBC_AD6_AP01_NONE_CODEC:
		memcpy(&param->vbc_ad_path_mux_param, &p_audio_mode->vbc_ad_in_sel[VBC_AD6],
			sizeof(struct vbc_ad_in_sel_t));
		memcpy(&param->hfvt_rx_src_param, &p_audio_mode->hfvt_rx_src[VBC_AD6],
			sizeof(struct hfvt_rx_src_para_t));
		break;
	case BE_DAI_ID_VBC_AD7_AP23_CODEC:
	case BE_DAI_ID_VBC_AD7_AP23_NONE_CODEC:
		memcpy(&param->vbc_ad_path_mux_param, &p_audio_mode->vbc_ad_in_sel[VBC_AD7],
			sizeof(struct vbc_ad_in_sel_t));
		memcpy(&param->hfvt_rx_src_param, &p_audio_mode->hfvt_rx_src[VBC_AD7],
			sizeof(struct hfvt_rx_src_para_t));
		break;
	case BE_DAI_ID_VBC_AD8_AP01_CODEC:
	case BE_DAI_ID_VBC_AD8_AP01_NONE_CODEC:
		memcpy(&param->vbc_ad_path_mux_param, &p_audio_mode->vbc_ad_in_sel[VBC_AD8],
			sizeof(struct vbc_ad_in_sel_t));
		memcpy(&param->hfvt_rx_src_param, &p_audio_mode->hfvt_rx_src[VBC_AD8],
			sizeof(struct hfvt_rx_src_para_t));
		break;
	case BE_DAI_ID_VBC_AD9_AP23_CODEC:
	case BE_DAI_ID_VBC_AD9_AP23_NONE_CODEC:
		memcpy(&param->vbc_ad_path_mux_param, &p_audio_mode->vbc_ad_in_sel[VBC_AD9],
			sizeof(struct vbc_ad_in_sel_t));
		memcpy(&param->hfvt_rx_src_param, &p_audio_mode->hfvt_rx_src[VBC_AD9],
			sizeof(struct hfvt_rx_src_para_t));
		break;
	case BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC:
		param->hfvt_ch_type = p_audio_mode->ch_type_sel;
		pr_info("%s hfvt_ch_type: %d\n", __func__, param->hfvt_ch_type);
		break;
	default:
		break;
	}
}

static int be_dai_vbc_ad_hw_params(struct snd_pcm_substream *substream,
			struct snd_pcm_hw_params *params, struct snd_soc_dai *dai)
{
	struct vbc_ad_hw_param_t vbc_ad_hw_param;
	struct be_dummy_hw_param_t *be_hw_param = &vbc_ad_hw_param.be_hw_param;

	int stream = substream->stream;
	int be_dai_id = dai->id;
	int ret = 0;
	u16 channel;
	u16 data_fmt;
	u32 samplerate;
	u16 period_size;
	u16 period_count;

	pr_info("%s dai:%s(%d) %s\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream));

	memset(&vbc_ad_hw_param, 0, sizeof(vbc_ad_hw_param));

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
		pr_err("%s, ERR: not support data fmt = %d", __func__,
			params_format(params));
		break;
	}
	samplerate = params_rate(params);
	channel = params_channels(params);
	period_size = params_period_size(params);
	period_count = params_periods(params);
	pr_info("%s data_fmt = %d, chan = %u, rate = %u, period_size = %u, period_count = %u\n",
		__func__, data_fmt, channel, samplerate, period_size, period_count);

	be_hw_param->stream_info.id = be_dai_id;
	be_hw_param->stream_info.stream = stream;
	be_hw_param->pcm_info.channel = channel;
	be_hw_param->pcm_info.format = data_fmt;
	be_hw_param->pcm_info.samplerate = samplerate;
	be_hw_param->pcm_info.period_size = period_size;
	be_hw_param->pcm_info.period_count = period_count;

	set_ad_params(&vbc_ad_hw_param, be_dai_id);

	ret = send_be_info_to_dsp(BE_CMD_HW_PARAMS, be_dai_id, stream,
		&vbc_ad_hw_param,  sizeof(vbc_ad_hw_param));
	pr_info("%s dai:%s(%d) hw_params ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	return ret;
}

static int be_dai_bt_offload_hw_params(struct snd_pcm_substream *substream,
		struct snd_pcm_hw_params *params, struct snd_soc_dai *dai)
{
	struct bt_offload_hw_param_t bt_offload_hw_params;
	const struct audio_module_priv *p_audio_mode = get_audio_module_private_data();
	int stream = substream->stream;
	int be_dai_id = dai->id;
	int ret = 0;

	pr_info("%s dai:%s(%d) %s\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream));

	memset(&bt_offload_hw_params, 0, sizeof(struct bt_offload_hw_param_t));

	bt_offload_hw_params.stream_info.id = be_dai_id;
	bt_offload_hw_params.stream_info.stream = stream;
	memcpy(&bt_offload_hw_params.btenc_para,
		&p_audio_mode->btenc_para, sizeof(struct btenc_param_t));
	if (bt_offload_hw_params.btenc_para.enc_format == TYPE_BT_ENC_SBC)
		pr_info("%s sbc para %u, %u, %u, %u, %u, %u, %u\n", __func__,
			bt_offload_hw_params.btenc_para.enc_param.sbcenc_param.SBCENC_Mode,
			bt_offload_hw_params.btenc_para.enc_param.sbcenc_param.SBCENC_Blocks,
			bt_offload_hw_params.btenc_para.enc_param.sbcenc_param.SBCENC_SubBands,
			bt_offload_hw_params.btenc_para.enc_param.sbcenc_param.SBCENC_SamplingFreq,
			bt_offload_hw_params.btenc_para.enc_param.sbcenc_param.SBCENC_AllocMethod,
			bt_offload_hw_params.btenc_para.enc_param.sbcenc_param.SBCENC_min_Bitpool,
			bt_offload_hw_params.btenc_para.enc_param.sbcenc_param.SBCENC_max_Bitpool);
	else if (bt_offload_hw_params.btenc_para.enc_format == TYPE_BT_ENC_AAC)
		pr_info("%s aac para %u, %u, %u, %u, %u\n", __func__,
			bt_offload_hw_params.btenc_para.enc_param.aacenc_param.AACENC_SamplingFreq,
			bt_offload_hw_params.btenc_para.enc_param.aacenc_param.AACENC_numOfChan,
			bt_offload_hw_params.btenc_para.enc_param.aacenc_param.AACENC_ENCODE_MODE,
			bt_offload_hw_params.btenc_para.enc_param.aacenc_param.AACENC_output_format,
			bt_offload_hw_params.btenc_para.enc_param.aacenc_param.AACENC_bEncodeMono);
	else if (bt_offload_hw_params.btenc_para.enc_format == TYPE_BT_ENC_LC3)
		pr_info("%s lc3 para[0~3] bytes = %u %u %u %u\n", __func__,
			bt_offload_hw_params.btenc_para.enc_param.lc3enc_param.param[0],
			bt_offload_hw_params.btenc_para.enc_param.lc3enc_param.param[1],
			bt_offload_hw_params.btenc_para.enc_param.lc3enc_param.param[2],
			bt_offload_hw_params.btenc_para.enc_param.lc3enc_param.param[3]);
	else
		pr_info("%s NOT support btenc format %d\n", __func__,
			bt_offload_hw_params.btenc_para.enc_format);

	ret = send_be_info_to_dsp(BE_CMD_HW_PARAMS, be_dai_id, stream,
		&bt_offload_hw_params, sizeof(struct bt_offload_hw_param_t));

	pr_info("%s dai:%s(%d) hw_params ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	return ret;
}

static const struct snd_soc_dai_ops be_dai_dummy_ops = {
	.probe = be_dai_probe,
	.startup = be_dai_common_startup,
	.shutdown = be_dai_common_shutdown,
	.hw_params = be_dai_common_params,
	.trigger = be_dai_common_trigger,
	.hw_free = be_dai_common_hw_free,
};

static const struct snd_soc_dai_ops be_dai_tdm_dsp_ops = {
	.probe = be_dai_probe,
	.startup = be_dai_common_startup,
	.shutdown = be_dai_common_shutdown,
	.hw_params = be_dai_common_params,
	.trigger = be_dai_common_trigger,
	.hw_free = be_dai_common_hw_free,
};

static const struct snd_soc_dai_ops be_dai_vbc_ap_ops = {
	.probe = be_dai_probe,
	.startup = be_dai_common_startup,
	.shutdown = be_dai_common_shutdown,
	.hw_params = be_dai_common_params,
	.trigger = be_dai_common_trigger,
	.hw_free = be_dai_common_hw_free,
};

static const struct snd_soc_dai_ops be_dai_vbc_da_ops = {
	.probe = be_dai_probe,
	.startup = be_dai_common_startup,
	.shutdown = be_dai_common_shutdown,
	.hw_params = be_dai_vbc_da_hw_params,
	.trigger = be_dai_common_trigger,
	.hw_free = be_dai_common_hw_free,
};

static const struct snd_soc_dai_ops be_dai_vbc_ad_ops = {
	.probe = be_dai_probe,
	.startup = be_dai_common_startup,
	.shutdown = be_dai_common_shutdown,
	.hw_params = be_dai_vbc_ad_hw_params,
	.trigger = be_dai_common_trigger,
	.hw_free = be_dai_common_hw_free,
};

static const struct snd_soc_dai_ops be_dai_bt_offload_ops = {
	.probe = be_dai_probe,
	.startup = be_dai_common_startup,
	.shutdown = be_dai_common_shutdown,
	.hw_params = be_dai_bt_offload_hw_params,
	.trigger = be_dai_common_trigger,
	.hw_free = be_dai_common_hw_free,
};

static enum vbc_tx_chan_sr to_hfifo_ap_sample_rate(u32 samplerate)
{
	enum vbc_tx_chan_sr sample_rate;

	switch (samplerate) {
	case 48000:
		sample_rate = VBC_48K;
		break;
	case 96000:
		sample_rate = VBC_96K;
		break;
	case 192000:
		sample_rate = VBC_192K;
		break;
	default:
		sample_rate = VBC_TREAT_48K;
		break;
	}

	return sample_rate;
}

static void hfifo_ap_set_tx_format(int be_dai_id, u16 data_fmt, u16 channel)
{
	enum vbc_tx_chan_t channel0, channel1;

	switch (be_dai_id) {
	case BE_DAI_ID_VBC_AP01_DA0_CODEC:
	case BE_DAI_ID_VBC_AP01_DA1_CODEC:
	case BE_DAI_ID_VBC_AP01_DA1_BT:
		channel0 = VBC_TX_CH0;
		channel1 = VBC_TX_CH1;
		break;
	case BE_DAI_ID_VBC_AP23_DA0_CODEC:
	case BE_DAI_ID_VBC_AP23_DA1_CODEC:
	case BE_DAI_ID_VBC_AP23_DA1_BT:
		channel0 = VBC_TX_CH2;
		channel1 = VBC_TX_CH3;
		break;
	default:
		return;
	}

	if (data_fmt == AUIDO_PCM_16_BIT) {
		hfifo_ap_set_tx_data_format(channel1, VBC_DAT_H16);
		if (channel == 1)
			hfifo_ap_set_tx_data_format(channel0, VBC_L16_H16);
		else
			hfifo_ap_set_tx_data_format(channel0, VBC_DAT_L16);
	}

	if (data_fmt == AUIDO_PCM_24_BIT) {
		hfifo_ap_set_tx_data_format(channel0, VBC_DAT_L24);
		hfifo_ap_set_tx_data_format(channel1, VBC_DAT_L24);
	}
}

static void hfifo_ap_set_rx_format(int be_dai_id, u16 data_fmt, u16 channel)
{
	enum vbc_rx_chan_t channel0, channel1;

	switch (be_dai_id) {
	case BE_DAI_ID_VBC_AD6_AP01_CODEC:
		channel0 = VBC_RX_CH0;
		channel1 = VBC_RX_CH1;
		break;
	case BE_DAI_ID_VBC_AD7_AP23_CODEC:
		channel0 = VBC_RX_CH2;
		channel1 = VBC_RX_CH3;
		break;
	default:
		return;
	}

	if (data_fmt == AUIDO_PCM_16_BIT) {
		hfifo_ap_set_rx_data_format(channel1, VBC_DAT_L16);
		if (channel == 1)
			hfifo_ap_set_rx_data_format(channel0, VBC_L16_H16);
		else
			hfifo_ap_set_rx_data_format(channel0, VBC_DAT_H16);
	}

	if (data_fmt == AUIDO_PCM_24_BIT) {
		hfifo_ap_set_rx_data_format(channel0, VBC_DAT_L24);
		hfifo_ap_set_rx_data_format(channel1, VBC_DAT_L24);
	}
}

static void hfifo_ap_write_data(int be_dai_id)
{
	switch (be_dai_id) {
	case BE_DAI_ID_VBC_AP01_DA0_CODEC:
	case BE_DAI_ID_VBC_AP01_DA1_CODEC:
	case BE_DAI_ID_VBC_AP01_DA1_BT:
		hfifo_ap_tx_write_data(HFIFO_AP01);
		break;
	case BE_DAI_ID_VBC_AP23_DA0_CODEC:
	case BE_DAI_ID_VBC_AP23_DA1_CODEC:
	case BE_DAI_ID_VBC_AP23_DA1_BT:
		hfifo_ap_tx_write_data(HFIFO_AP23);
		break;
	default:
		break;
	}
}

static void hfifo_ap_mdg_set(int be_dai_id, int mdg_en)
{
	const struct audio_module_priv *p_audio_mode = get_audio_module_private_data();
	int ret = 0;
	u16 mdg_ctl;
	u32 mdg_step;

	switch (be_dai_id) {
	case BE_DAI_ID_VBC_AP01_DA0_CODEC:
	case BE_DAI_ID_VBC_AP01_DA1_CODEC:
	case BE_DAI_ID_VBC_AP01_DA1_BT:
		mdg_ctl = p_audio_mode->vbc_mdg[VBC_AP01_MDG].vbc_mdg_ctrl.mdg_ctl;
		mdg_step = p_audio_mode->vbc_mdg[VBC_AP01_MDG].vbc_mdg_ctrl.mdg_step;
		if (mdg_ctl != 1)
			return;

		ret = dsp_audio_vbc_mdg_enable_set(VBC_AP01_MDG, mdg_en, mdg_step);
		break;
	case BE_DAI_ID_VBC_AP23_DA0_CODEC:
	case BE_DAI_ID_VBC_AP23_DA1_CODEC:
	case BE_DAI_ID_VBC_AP23_DA1_BT:
		mdg_ctl = p_audio_mode->vbc_mdg[VBC_AP23_MDG].vbc_mdg_ctrl.mdg_ctl;
		mdg_step = p_audio_mode->vbc_mdg[VBC_AP23_MDG].vbc_mdg_ctrl.mdg_step;
		if (mdg_ctl != 1)
			return;

		ret = dsp_audio_vbc_mdg_enable_set(VBC_AP23_MDG, mdg_en, mdg_step);
		break;
	default:
		break;
	}

	if (ret != 0)
		pr_err("%s set ap01_mdg failed %d\n", __func__, ret);
}

static int be_dai_normal_params(struct snd_pcm_substream *substream,
			struct snd_pcm_hw_params *params, struct snd_soc_dai *dai)
{
	struct vbc_da_hw_param_t vbc_da_hw_param;
	struct be_dummy_hw_param_t *be_dummy_hw_param = &vbc_da_hw_param.be_hw_param;

	int stream = substream->stream;
	int be_dai_id = dai->id;
	int ret = 0;
	u16 channel;
	u16 data_fmt;
	u32 samplerate;
	u16 period_size;
	u16 period_count;

	pr_info("%s dai:%s(%d) %s\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream));

	memset(&vbc_da_hw_param, 0, sizeof(vbc_da_hw_param));

	switch (params_format(params)) {
	case SNDRV_PCM_FORMAT_S16_LE:
		data_fmt = AUIDO_PCM_16_BIT;
		break;
	case SNDRV_PCM_FORMAT_S24_LE:
		data_fmt = AUIDO_PCM_24_BIT;
		break;
	default:
		data_fmt = AUIDO_PCM_16_BIT;
		pr_err("%s, ERR: not support data fmt = %d", __func__,
			params_format(params));
		break;
	}
	samplerate = params_rate(params);
	channel = params_channels(params);
	period_size = params_period_size(params);
	period_count = params_periods(params);
	pr_info("%s data_fmt = %d, chan = %u, rate = %u, period_size = %u, period_count = %u\n",
		__func__, data_fmt, channel, samplerate, period_size, period_count);

	be_dummy_hw_param->stream_info.id = be_dai_id;
	be_dummy_hw_param->stream_info.stream = stream;
	be_dummy_hw_param->pcm_info.channel = channel;
	be_dummy_hw_param->pcm_info.format = data_fmt;
	be_dummy_hw_param->pcm_info.samplerate = samplerate;
	be_dummy_hw_param->pcm_info.period_size = period_size;
	be_dummy_hw_param->pcm_info.period_count = period_count;

	set_da_params(&vbc_da_hw_param, be_dai_id);
	set_vbc_iis_params(&vbc_da_hw_param, be_dai_id);

	ret = send_be_info_to_dsp(BE_CMD_HW_PARAMS, be_dai_id, stream,
		&vbc_da_hw_param,  sizeof(vbc_da_hw_param));

	pr_info("%s dai:%s(%d) hw_params ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	/* need to wait for DSP enable the clock of hfifo_ap */
	switch (be_dai_id) {
	case BE_DAI_ID_VBC_AP01_DA0_CODEC:
	case BE_DAI_ID_VBC_AP01_DA1_CODEC:
	case BE_DAI_ID_VBC_AP01_DA1_BT:
		hfifo_ap_set_tx_sample_rate(VBC_TX_CH0, to_hfifo_ap_sample_rate(samplerate));
		hfifo_ap_set_tx_sample_rate(VBC_TX_CH1, to_hfifo_ap_sample_rate(samplerate));
		hfifo_ap_set_tx_format(be_dai_id, data_fmt, channel);
		hfifo_ap_set_tx_fifo_depth(VBC_TX_CH0, get_tx_mem_size(VBC_TX_CH0));
		hfifo_ap_set_tx_fifo_depth(VBC_TX_CH1, get_tx_mem_size(VBC_TX_CH1));
		hfifo_ap_set_tx_start_address(VBC_TX_CH0, get_tx_phy_base(VBC_TX_CH0));
		hfifo_ap_set_tx_start_address(VBC_TX_CH1, get_tx_phy_base(VBC_TX_CH1));
		hfifo_ap_set_tx_fifo_ae_lvl(VBC_TX_CH0, HFIFO_AP_TX_EMPTY_WATERMARK);
		hfifo_ap_set_tx_fifo_ae_lvl(VBC_TX_CH1, HFIFO_AP_TX_EMPTY_WATERMARK);
		hfifo_ap_set_tx_fifo_af_lvl(VBC_TX_CH0, HFIFO_AP_TX_FULL_WATERMARK);
		hfifo_ap_set_tx_fifo_af_lvl(VBC_TX_CH1, HFIFO_AP_TX_FULL_WATERMARK);
		break;
	case BE_DAI_ID_VBC_AP23_DA0_CODEC:
	case BE_DAI_ID_VBC_AP23_DA1_CODEC:
	case BE_DAI_ID_VBC_AP23_DA1_BT:
		hfifo_ap_set_tx_sample_rate(VBC_TX_CH2, to_hfifo_ap_sample_rate(samplerate));
		hfifo_ap_set_tx_sample_rate(VBC_TX_CH3, to_hfifo_ap_sample_rate(samplerate));
		hfifo_ap_set_tx_format(be_dai_id, data_fmt, channel);
		hfifo_ap_set_tx_fifo_depth(VBC_TX_CH2, get_tx_mem_size(VBC_TX_CH2));
		hfifo_ap_set_tx_fifo_depth(VBC_TX_CH3, get_tx_mem_size(VBC_TX_CH3));
		hfifo_ap_set_tx_start_address(VBC_TX_CH2, get_tx_phy_base(VBC_TX_CH2));
		hfifo_ap_set_tx_start_address(VBC_TX_CH3, get_tx_phy_base(VBC_TX_CH3));
		hfifo_ap_set_tx_fifo_ae_lvl(VBC_TX_CH2, HFIFO_AP_TX_EMPTY_WATERMARK);
		hfifo_ap_set_tx_fifo_ae_lvl(VBC_TX_CH3, HFIFO_AP_TX_EMPTY_WATERMARK);
		hfifo_ap_set_tx_fifo_af_lvl(VBC_TX_CH2, HFIFO_AP_TX_FULL_WATERMARK);
		hfifo_ap_set_tx_fifo_af_lvl(VBC_TX_CH3, HFIFO_AP_TX_FULL_WATERMARK);
		break;
	case BE_DAI_ID_VBC_AD6_AP01_CODEC:
		hfifo_ap_set_rx_format(be_dai_id, data_fmt, channel);
		hfifo_ap_set_rx_fifo_depth(VBC_RX_CH0, get_rx_mem_size(VBC_RX_CH0));
		hfifo_ap_set_rx_fifo_depth(VBC_RX_CH1, get_rx_mem_size(VBC_RX_CH1));
		hfifo_ap_set_rx_start_address(VBC_RX_CH0, get_rx_phy_base(VBC_RX_CH0));
		hfifo_ap_set_rx_start_address(VBC_RX_CH1, get_rx_phy_base(VBC_RX_CH1));
		hfifo_ap_set_rx_fifo_ae_lvl(VBC_RX_CH0, HFIFO_AP_RX_EMPTY_WATERMARK);
		hfifo_ap_set_rx_fifo_ae_lvl(VBC_RX_CH1, HFIFO_AP_RX_EMPTY_WATERMARK);
		hfifo_ap_set_rx_fifo_af_lvl(VBC_RX_CH0, HFIFO_AP_RX_FULL_WATERMARK);
		hfifo_ap_set_rx_fifo_af_lvl(VBC_RX_CH1, HFIFO_AP_RX_FULL_WATERMARK);
		break;
	case BE_DAI_ID_VBC_AD7_AP23_CODEC:
		hfifo_ap_set_rx_format(be_dai_id, data_fmt, channel);
		hfifo_ap_set_rx_fifo_depth(VBC_RX_CH2, get_rx_mem_size(VBC_RX_CH2));
		hfifo_ap_set_rx_fifo_depth(VBC_RX_CH3, get_rx_mem_size(VBC_RX_CH3));
		hfifo_ap_set_rx_start_address(VBC_RX_CH2, get_rx_phy_base(VBC_RX_CH2));
		hfifo_ap_set_rx_start_address(VBC_RX_CH3, get_rx_phy_base(VBC_RX_CH3));
		hfifo_ap_set_rx_fifo_ae_lvl(VBC_RX_CH2, HFIFO_AP_RX_EMPTY_WATERMARK);
		hfifo_ap_set_rx_fifo_ae_lvl(VBC_RX_CH3, HFIFO_AP_RX_EMPTY_WATERMARK);
		hfifo_ap_set_rx_fifo_af_lvl(VBC_RX_CH2, HFIFO_AP_RX_FULL_WATERMARK);
		hfifo_ap_set_rx_fifo_af_lvl(VBC_RX_CH3, HFIFO_AP_RX_FULL_WATERMARK);
		break;
	default:
		break;
	}

	hfifo_ap_mdg_set(be_dai_id, 0);
	hfifo_ap_write_data(be_dai_id);
	hfifo_ap_mdg_set(be_dai_id, 1);

	return ret;
}

static int triggered_flag(int cmd)
{
	int32_t trigger_flag = false;

	switch (cmd) {
	case SNDRV_PCM_TRIGGER_START:
	case SNDRV_PCM_TRIGGER_RESUME:
	case SNDRV_PCM_TRIGGER_PAUSE_RELEASE:
		trigger_flag = true;
		break;
	case SNDRV_PCM_TRIGGER_STOP:
	case SNDRV_PCM_TRIGGER_SUSPEND:
	case SNDRV_PCM_TRIGGER_PAUSE_PUSH:
		trigger_flag = false;
		break;
	default:
		trigger_flag = false;
	}

	return trigger_flag;
}

static int be_dai_normal_trigger(struct snd_pcm_substream *substream,
				int cmd, struct snd_soc_dai *dai)
{
	struct be_stream_info_t trigger_info;
	int stream = substream->stream;
	int be_dai_id = dai->id;
	int up_down = 0;
	int ret = 0;

	pr_info("%s dai:%s(%d) %s cmd:%d\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream), cmd);

	trigger_info.id = be_dai_id;
	trigger_info.stream = stream;

	ret = aud_send_cmd_no_wait(AMSG_CH_BE_DAI,
		BE_CMD_TRIGGER, be_dai_id, stream, cmd, 0);

	pr_info("%s dai:%s(%d) trigger ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	up_down = triggered_flag(cmd);

	if (up_down == true) {
		switch (be_dai_id) {
		case BE_DAI_ID_VBC_AP01_DA0_CODEC:
		case BE_DAI_ID_VBC_AP01_DA1_CODEC:
		case BE_DAI_ID_VBC_AP01_DA1_BT:
			hfifo_ap_trigger_on(HFIFO_AP01);
			break;
		case BE_DAI_ID_VBC_AP23_DA0_CODEC:
		case BE_DAI_ID_VBC_AP23_DA1_CODEC:
		case BE_DAI_ID_VBC_AP23_DA1_BT:
			hfifo_ap_trigger_on(HFIFO_AP23);
			break;
		case BE_DAI_ID_VBC_AD6_AP01_CODEC:
			hfifo_ap_trigger_on(HFIFO_AR01);
			break;
		case BE_DAI_ID_VBC_AD7_AP23_CODEC:
			hfifo_ap_trigger_on(HFIFO_AR23);
			break;
		default:
			break;
		}

		hfifo_ap_add_ref();
		if (hfifo_ap_get_ref() == 1) {
			hfifo_ap_set_soft_reset(0);
			hfifo_ap_set_enable(1);
		}
	} else {
		switch (be_dai_id) {
		case BE_DAI_ID_VBC_AP01_DA0_CODEC:
		case BE_DAI_ID_VBC_AP01_DA1_CODEC:
		case BE_DAI_ID_VBC_AP01_DA1_BT:
			hfifo_ap_trigger_off(HFIFO_AP01);
			break;
		case BE_DAI_ID_VBC_AP23_DA0_CODEC:
		case BE_DAI_ID_VBC_AP23_DA1_CODEC:
		case BE_DAI_ID_VBC_AP23_DA1_BT:
			hfifo_ap_trigger_off(HFIFO_AP23);
			break;
		case BE_DAI_ID_VBC_AD6_AP01_CODEC:
			hfifo_ap_trigger_off(HFIFO_AR01);
			break;
		case BE_DAI_ID_VBC_AD7_AP23_CODEC:
			hfifo_ap_trigger_off(HFIFO_AR23);
			break;
		default:
			break;
		}

		hfifo_ap_dec_ref();
		if (hfifo_ap_get_ref() == 0) {
			hfifo_ap_set_soft_reset(1);
			hfifo_ap_set_enable(0);
		}
	}

	return ret;
}

static const struct snd_soc_dai_ops be_dai_vbc_ap_normal_ops = {
	.probe = be_dai_probe,
	.startup = be_dai_common_startup,
	.shutdown = be_dai_common_shutdown,
	.hw_params = be_dai_normal_params,
	.trigger = be_dai_normal_trigger,
	.hw_free = be_dai_common_hw_free,
};

static int be_dai_usb_offload_trigger(struct snd_pcm_substream *substream,
				int cmd, struct snd_soc_dai *dai)
{
	struct be_stream_info_t trigger_info;
	struct be_dai_priv *be_dai = dev_get_drvdata(dai->dev);
	struct snd_soc_pcm_runtime *be_rtd = asoc_substream_to_rtd(substream);
	struct snd_soc_dpcm *dpcm;
	int stream = substream->stream;
	int be_dai_id = dai->id;
	int ret = 0;
	int fe_cnt = 0;

	pr_info("%s dai:%s(%d) %s cmd:%d\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream), cmd);

	trigger_info.id = be_dai_id;
	trigger_info.stream = stream;

	if (be_dai_id == BE_DAI_ID_USB_OFFLOAD_P) {
		if (cmd == SNDRV_PCM_TRIGGER_START ||
		cmd == SNDRV_PCM_TRIGGER_PAUSE_RELEASE ||
		cmd == SNDRV_PCM_TRIGGER_RESUME) {
			if (read_be_status(be_dai, be_dai_id)) {
				pr_info("%s ignore trigger on\n", __func__);
				return 0;
			}
		} else {
			if (!read_be_status(be_dai, be_dai_id)) {
				pr_info("%s ignore trigger off\n", __func__);
				return 0;
			}
			for_each_dpcm_fe(be_rtd, stream, dpcm)
				fe_cnt++;
			if (fe_cnt > 1) {
				pr_info("%s fe_cnt = %d, ignore trigger off\n", __func__, fe_cnt);
				return 0;
			}
		}
	}

	/* should enable usb before dsp start to output data */
	ret = sprd_usb_offload_trigger(stream, cmd);
	if (ret) {
		pr_err("%s: sprd_usb_offload_trigger failed! ret: %d\n", __func__, ret);
		return (ret == -ENODEV ? 0 : ret);
	}

	ret = aud_send_cmd_no_wait(AMSG_CH_BE_DAI,
		BE_CMD_TRIGGER, be_dai_id, stream, cmd, 0);

	pr_info("%s dai:%s(%d) trigger ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	/* record the final be status */
	if (cmd == SNDRV_PCM_TRIGGER_START ||
		cmd == SNDRV_PCM_TRIGGER_PAUSE_RELEASE ||
		cmd == SNDRV_PCM_TRIGGER_RESUME)
		set_be_status(be_dai, be_dai_id, 1);
	else
		set_be_status(be_dai, be_dai_id, 0);

	return ret;
}

static int be_dai_usb_offload_hw_free(struct snd_pcm_substream *substream,
			struct snd_soc_dai *dai)
{
	struct be_stream_info_t hw_free_info;
	struct be_dai_priv *be_dai = dev_get_drvdata(dai->dev);
	int stream = substream->stream;
	int be_dai_id = dai->id;
	int ret = 0;

	pr_info("%s dai:%s(%d) %s\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream));

	hw_free_info.id = be_dai_id;
	hw_free_info.stream = stream;

	ret = send_be_info_to_dsp(BE_CMD_HW_FREE, be_dai_id, stream,
		&hw_free_info, sizeof(hw_free_info));

	set_be_status(be_dai, be_dai_id, 0);

	pr_info("%s dai:%s(%d) hw_free ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);

	sprd_usb_offload_hw_free(stream);

	return ret;
}

static int be_dai_usb_offload_params(struct snd_pcm_substream *substream,
			struct snd_pcm_hw_params *params, struct snd_soc_dai *dai)
{
	struct be_usb_hw_param_t be_usb_hw_param;
	struct usb_pcm_info_t usb_pcm_info;
	int stream = substream->stream;
	int be_dai_id = dai->id;
	u16 data_fmt;
	u16 period_size;
	u16 period_count;
	int ret = 0;

	pr_info("%s dai:%s(%d) %s\n", __func__, dai_id_to_str(be_dai_id),
		be_dai_id, stream_to_str(stream));

	memset(&be_usb_hw_param, 0, sizeof(be_usb_hw_param));

	ret = sprd_usb_offload_hw_params(stream, params,
		&be_usb_hw_param.usb_params, &usb_pcm_info);
	if (ret) {
		pr_err("%s: usb_offload_hw_params error (%d)\n", __func__, ret);
		return ret;
	}

	switch (usb_pcm_info.format) {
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
		pr_err("%s, ERR: not support data fmt = %d", __func__,
			usb_pcm_info.format);
		break;
	}
	period_size = usb_pcm_info.period_size;
	period_count = usb_pcm_info.period_count;
	pr_info("%s fmt = %d, chan = %u, rate = %u, period_size = %u, period_cnt = %u\n", __func__,
		data_fmt, usb_pcm_info.channel, usb_pcm_info.samplerate, period_size, period_count);

	be_usb_hw_param.stream_info.id = be_dai_id;
	be_usb_hw_param.stream_info.stream = stream;
	be_usb_hw_param.pcm_info.channel = usb_pcm_info.channel;
	be_usb_hw_param.pcm_info.format = data_fmt;
	be_usb_hw_param.pcm_info.samplerate = usb_pcm_info.samplerate;
	be_usb_hw_param.pcm_info.period_size = usb_pcm_info.period_size;
	be_usb_hw_param.pcm_info.period_count = usb_pcm_info.period_count;

	ret = send_be_info_to_dsp(BE_CMD_HW_PARAMS, be_dai_id, stream,
		&be_usb_hw_param,  sizeof(be_usb_hw_param));

	pr_info("%s dai:%s(%d) hw_params ret: %d\n", __func__,
		dai_id_to_str(be_dai_id), be_dai_id, ret);
	return ret;
}

static const struct snd_soc_dai_ops be_dai_usb_ops = {
	.probe = be_dai_probe,
	.startup = be_dai_common_startup,
	.shutdown = be_dai_common_shutdown,
	.hw_params = be_dai_usb_offload_params,
	.trigger = be_dai_usb_offload_trigger,
	.hw_free = be_dai_usb_offload_hw_free,
};

static struct snd_soc_dai_driver be_dais[BE_DAI_ID_MAX] = {
	/* 0: BE_DAI_ID_VBC_DA0_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_DA0_CODEC),
		.id = BE_DAI_ID_VBC_DA0_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_DA0_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 1: BE_DAI_ID_VBC_DA0_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_DA0_NONE_CODEC),
		.id = BE_DAI_ID_VBC_DA0_NONE_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_DA0_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 2: BE_DAI_ID_VBC_DA1_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_DA1_CODEC),
		.id = BE_DAI_ID_VBC_DA1_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_DA1_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 3: BE_DAI_ID_VBC_DA1_BT */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_DA1_BT),
		.id = BE_DAI_ID_VBC_DA1_BT,
		.playback = {
			.stream_name = "BE_DAI_VBC_DA1_BT",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 4: BE_DAI_ID_VBC_DA1_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_DA2_CODEC),
		.id = BE_DAI_ID_VBC_DA2_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_DA2_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 5: BE_DAI_ID_VBC_DA2_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_DA2_NONE_CODEC),
		.id = BE_DAI_ID_VBC_DA2_NONE_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_DA2_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 6: BE_DAI_ID_VBC_DA3_HIFI_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_DA3_HIFI_CODEC),
		.id = BE_DAI_ID_VBC_DA3_HIFI_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_DA3_HIFI_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 7: BE_DAI_ID_VBC_DA3_HIFI_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_DA3_HIFI_NONE_CODEC),
		.id = BE_DAI_ID_VBC_DA3_HIFI_NONE_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_DA3_HIFI_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 8: BE_DAI_ID_VBC_AP01_DA0_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AP01_DA0_CODEC),
		.id = BE_DAI_ID_VBC_AP01_DA0_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_AP01_DA0_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ap_normal_ops,
	},
	/* 9: BE_DAI_ID_VBC_AP01_DA1_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AP01_DA1_CODEC),
		.id = BE_DAI_ID_VBC_AP01_DA1_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_AP01_DA1_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ap_normal_ops,
	},
	/* 10: BE_DAI_ID_VBC_AP01_DA1_BT */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AP01_DA1_BT),
		.id = BE_DAI_ID_VBC_AP01_DA1_BT,
		.playback = {
			.stream_name = "BE_DAI_VBC_AP01_DA1_BT",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ap_normal_ops,
	},
	/* 11: BE_DAI_ID_VBC_AP23_DA0_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AP23_DA0_CODEC),
		.id = BE_DAI_ID_VBC_AP23_DA0_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_AP23_DA0_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ap_normal_ops,
	},
	/* 12: BE_DAI_ID_VBC_AP23_DA1_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AP23_DA1_CODEC),
		.id = BE_DAI_ID_VBC_AP23_DA1_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_AP23_DA1_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ap_normal_ops,
	},
	/* 13: BE_DAI_ID_VBC_AP23_DA1_BT */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AP23_DA1_BT),
		.id = BE_DAI_ID_VBC_AP23_DA1_BT,
		.playback = {
			.stream_name = "BE_DAI_VBC_AP23_DA1_BT",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ap_normal_ops,
	},
	/* 14: BE_DAI_ID_VBC_FM_DA0_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_FM_DA0_CODEC),
		.id = BE_DAI_ID_VBC_FM_DA0_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_FM_DA0_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 15: BE_DAI_ID_VBC_FM_DA0_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_FM_DA0_NONE_CODEC),
		.id = BE_DAI_ID_VBC_FM_DA0_NONE_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_FM_DA0_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 16: BE_DAI_ID_VBC_FM_DA1_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_FM_DA1_CODEC),
		.id = BE_DAI_ID_VBC_FM_DA1_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_FM_DA1_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 17: BE_DAI_ID_VBC_FM_DA1_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_FM_DA1_NONE_CODEC),
		.id = BE_DAI_ID_VBC_FM_DA1_NONE_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_FM_DA1_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 18: BE_DAI_ID_VBC_DA7_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_DA7_CODEC),
		.id = BE_DAI_ID_VBC_DA7_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_DA7_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 19: BE_DAI_ID_VBC_DA7_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_DA7_NONE_CODEC),
		.id = BE_DAI_ID_VBC_DA7_NONE_CODEC,
		.playback = {
			.stream_name = "BE_DAI_VBC_DA7_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 20: BE_DAI_ID_VBC_AD0_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD0_CODEC),
		.id = BE_DAI_ID_VBC_AD0_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD0_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 21: BE_DAI_ID_VBC_AD0_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD0_NONE_CODEC),
		.id = BE_DAI_ID_VBC_AD0_NONE_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD0_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 22: BE_DAI_ID_VBC_AD1_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD1_CODEC),
		.id = BE_DAI_ID_VBC_AD1_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD1_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 23: BE_DAI_ID_VBC_AD1_BT */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD1_BT),
		.id = BE_DAI_ID_VBC_AD1_BT,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD1_BT",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 24: BE_DAI_ID_VBC_AD2_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD2_CODEC),
		.id = BE_DAI_ID_VBC_AD2_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD2_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 25: BE_DAI_ID_VBC_AD2_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD2_NONE_CODEC),
		.id = BE_DAI_ID_VBC_AD2_NONE_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD2_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 26: BE_DAI_ID_VBC_AD3_FM_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD3_FM_NONE_CODEC),
		.id = BE_DAI_ID_VBC_AD3_FM_NONE_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD3_FM_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 27: BE_DAI_ID_VBC_AD4_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD4_CODEC),
		.id = BE_DAI_ID_VBC_AD4_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD4_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 28: BE_DAI_ID_VBC_AD4_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD4_NONE_CODEC),
		.id = BE_DAI_ID_VBC_AD4_NONE_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD4_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 29: BE_DAI_ID_VBC_AD5_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD5_CODEC),
		.id = BE_DAI_ID_VBC_AD5_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD5_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 30: BE_DAI_ID_VBC_AD5_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD5_NONE_CODEC),
		.id = BE_DAI_ID_VBC_AD5_NONE_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD5_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 31: BE_DAI_ID_VBC_AD6_AP01_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD6_AP01_CODEC),
		.id = BE_DAI_ID_VBC_AD6_AP01_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD6_AP01_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ap_normal_ops,
	},
	/* 32: BE_DAI_ID_VBC_AD6_AP01_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD6_AP01_NONE_CODEC),
		.id = BE_DAI_ID_VBC_AD6_AP01_NONE_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD6_AP01_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ap_normal_ops,
	},
	/* 33: BE_DAI_ID_VBC_AD7_AP23_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD7_AP23_CODEC),
		.id = BE_DAI_ID_VBC_AD7_AP23_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD7_AP23_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ap_normal_ops,
	},
	/* 34: BE_DAI_ID_VBC_AD7_AP23_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD7_AP23_NONE_CODEC),
		.id = BE_DAI_ID_VBC_AD7_AP23_NONE_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD7_AP23_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ap_normal_ops,
	},
	/* 35: BE_DAI_ID_VBC_AD8_AP01_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD8_AP01_CODEC),
		.id = BE_DAI_ID_VBC_AD8_AP01_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD8_AP01_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 36: BE_DAI_ID_VBC_AD8_AP01_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD8_AP01_NONE_CODEC),
		.id = BE_DAI_ID_VBC_AD8_AP01_NONE_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD8_AP01_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 37: BE_DAI_ID_VBC_AD9_AP23_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD9_AP23_CODEC),
		.id = BE_DAI_ID_VBC_AD9_AP23_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD9_AP23_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 38: BE_DAI_ID_VBC_AD9_AP23_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD9_AP23_NONE_CODEC),
		.id = BE_DAI_ID_VBC_AD9_AP23_NONE_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD9_AP23_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 39: BE_DAI_ID_VOICE_CAP */
	{
		.name = TO_STRING(BE_DAI_ID_VOICE_CAP),
		.id = BE_DAI_ID_VOICE_CAP,
		.capture = {
			.stream_name = "BE_DAI_VOICE_CAP",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 40: BE_DAI_ID_VOICE_PLAY */
	{
		.name = TO_STRING(BE_DAI_ID_VOICE_PLAY),
		.id = BE_DAI_ID_VOICE_PLAY,
		.playback = {
			.stream_name = "BE_DAI_VOICE_PLAY",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 41: BE_DAI_ID_RECOGNITION_VAD */
	{
		.name = TO_STRING(BE_DAI_ID_RECOGNITION_VAD),
		.id = BE_DAI_ID_RECOGNITION_VAD,
		.capture = {
			.stream_name = "BE_DAI_RECOGNITION_VAD",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 42: BE_DAI_ID_TDM0_DSP_P */
	{
		.name = TO_STRING(BE_DAI_ID_TDM0_DSP_P),
		.id = BE_DAI_ID_TDM0_DSP_P,
		.playback = {
			.stream_name = "BE_DAI_TDM0_DSP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 384000,
		},
		.ops = &be_dai_tdm_dsp_ops,
	},
	/* 43: BE_DAI_ID_TDM1_DSP_P */
	{
		.name = TO_STRING(BE_DAI_ID_TDM1_DSP_P),
		.id = BE_DAI_ID_TDM1_DSP_P,
		.playback = {
			.stream_name = "BE_DAI_TDM1_DSP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 384000,
		},
		.ops = &be_dai_tdm_dsp_ops,
	},
	/* 44: BE_DAI_ID_TDM2_DSP_P */
	{
		.name = TO_STRING(BE_DAI_ID_TDM2_DSP_P),
		.id = BE_DAI_ID_TDM2_DSP_P,
		.playback = {
			.stream_name = "BE_DAI_TDM2_DSP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 384000,
		},
		.ops = &be_dai_tdm_dsp_ops,
	},
	/* 45: BE_DAI_ID_TDM3_DSP_P */
	{
		.name = TO_STRING(BE_DAI_ID_TDM3_DSP_P),
		.id = BE_DAI_ID_TDM3_DSP_P,
		.playback = {
			.stream_name = "BE_DAI_TDM3_DSP_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 2,
			.rate_min = 8000,
			.rate_max = 384000,
		},
		.ops = &be_dai_tdm_dsp_ops,
	},
	/* 46: BE_DAI_ID_TDM_DSP_C */
	{
		.name = TO_STRING(BE_DAI_ID_TDM_DSP_C),
		.id = BE_DAI_ID_TDM_DSP_C,
		.capture = {
			.stream_name = "BE_DAI_TDM_DSP_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 16,
			.rate_min = 8000,
			.rate_max = 384000,
		},
		.ops = &be_dai_tdm_dsp_ops,
	},
	/*
	 * 47. DUMMY CPU DAI NOT BE(no stream, no be dai)
	 * only dais with stream that can play as BE DAI.
	 */
	{
		.name = TO_STRING(BE_DAI_ID_DUMMY_VBC_DAI_NOTBE),
		.id = BE_DAI_ID_DUMMY_VBC_DAI_NOTBE,
		.playback = {
			.channels_min = 1,
			.channels_max = 2,
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.rate_max = 192000,
			.formats = SPRD_BE_PCM_FORMATS,
		},
		.capture = {
			.channels_min = 1,
			.channels_max = 2,
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.rate_max = 192000,
			.formats = SPRD_BE_PCM_FORMATS,
		},
	},
	/* 48: BE_DAI_ID_RECOGNITION_INT */
	{
		.name = TO_STRING(BE_DAI_ID_RECOGNITION_INT),
		.id = BE_DAI_ID_RECOGNITION_INT,
		.capture = {
			.stream_name = "BE_DAI_RECOGNITION_INT",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ap_ops,
	},
	/* 49: BE_DAI_ID_VBC_AD0_AD1_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD0_AD1_CODEC),
		.id = BE_DAI_ID_VBC_AD0_AD1_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD0_AD1_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* 50: BE_DAI_ID_VTS_VAD */
	{
		.name = TO_STRING(BE_DAI_ID_VTS_VAD),
		.id = BE_DAI_ID_VTS_VAD,
		.capture = {
			.stream_name = "BE_DAI_VTS_VAD",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
	/* BE DAI 51 ~ 53 only used for dsp test, not for alsa */
	/* 51: BE_DAI_ID_SIM_OUTPUT */
	{
		.id = BE_DAI_ID_SIM_OUTPUT,
		.name = TO_STRING(BE_DAI_ID_SIM_OUTPUT),
		.playback = {
			.stream_name = "BE_DAI_ID_SIM_OUTPUT",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 52: BE_DAI_ID_SIM_INPUT */
	{
		.id = BE_DAI_ID_SIM_INPUT,
		.name = TO_STRING(BE_DAI_ID_SIM_INPUT),
		.playback = {
			.stream_name = "BE_DAI_ID_SIM_INPUT",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 53: BE_DAI_ID_SIM_OUTPUT_LOOP */
	{
		.id = BE_DAI_ID_SIM_OUTPUT_LOOP,
		.name = TO_STRING(BE_DAI_ID_SIM_OUTPUT_LOOP),
		.playback = {
			.stream_name = "BE_DAI_ID_SIM_OUTPUT_LOOP",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
		},
		.ops = &be_dai_vbc_da_ops,
	},
	/* 54: BE_DAI_ID_VBC_A2DP_OFFLOAD */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_A2DP_OFFLOAD),
		.id = BE_DAI_ID_VBC_A2DP_OFFLOAD,
		.playback = {
			.stream_name = "BE_DAI_VBC_A2DP_OFFLOAD",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_bt_offload_ops,
	},
	/* 55: BE_DAI_ID_VBC_BLE_BROADCAST */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_BLE_BROADCAST),
		.id = BE_DAI_ID_VBC_BLE_BROADCAST,
		.playback = {
			.stream_name = "BE_DAI_VBC_BLE_BROADCAST",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_bt_offload_ops,
	},
	/* 56: BE_DAI_ID_VBC_BLE_IN */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_BLE_IN),
		.id = BE_DAI_ID_VBC_BLE_IN,
		.capture = {
			.stream_name = "BE_DAI_VBC_BLE_IN",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_bt_offload_ops,

	},
	/* 57: BE_DAI_ID_USB_OFFLOAD_P */
	{
		.name = TO_STRING(BE_DAI_ID_USB_OFFLOAD_P),
		.id = BE_DAI_ID_USB_OFFLOAD_P,
		.playback = {
			.stream_name = "BE_DAI_USB_OFFLOAD_P",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_usb_ops,
	},
	/* 58: BE_DAI_ID_USB_OFFLOAD_C */
	{
		.name = TO_STRING(BE_DAI_ID_USB_OFFLOAD_C),
		.id = BE_DAI_ID_USB_OFFLOAD_C,
		.capture = {
			.stream_name = "BE_DAI_USB_OFFLOAD_C",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_usb_ops,
	},
	/* 59: BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC */
	{
		.name = TO_STRING(BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC),
		.id = BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC,
		.capture = {
			.stream_name = "BE_DAI_VBC_AD2_AD4_NONE_CODEC",
			.rates = SNDRV_PCM_RATE_CONTINUOUS,
			.formats = SPRD_BE_PCM_FORMATS,
			.channels_min = 1,
			.channels_max = 8,
			.rate_min = 8000,
			.rate_max = 192000,
		},
		.ops = &be_dai_vbc_ad_ops,
	},
};

static int sprd_be_dai_dev_probe(struct platform_device *pdev)
{
	int ret;
	struct be_dai_priv *be_dai = NULL;
	int i;

	pr_info("Enter into %s()\n", __func__);

	be_dai = devm_kzalloc(&pdev->dev, sizeof(struct be_dai_priv), GFP_KERNEL);
	if (be_dai == NULL)
		return -ENOMEM;

	platform_set_drvdata(pdev, be_dai);
	mutex_init(&be_dai->agcp_access_mutex);

	for (i = 0; i < BE_STATUS_MAX; i++)
		atomic_set(&be_dai->be_status[i], 0);

	ret = aud_ipc_ch_open(AMSG_CH_BE_DAI);
	if (ret < 0)
		pr_err("%s, aud_ipc_ch_open failed, ret = %d\n", __func__, ret);

	ret = snd_soc_register_component(&pdev->dev, &be_dai_component,
			be_dais, ARRAY_SIZE(be_dais));
	if (ret < 0)
		pr_err("%s, Register BE DAIS Failed!\n", __func__);

	pm_runtime_set_active(&pdev->dev);
	pm_runtime_enable(&pdev->dev);
	device_set_wakeup_path(&pdev->dev);
	dev_info(&pdev->dev, "<-- agdsp_pd is enabled for THIS device now\n");

	usb_offload_register_send_disconnect(&be_dai_send_usb_disconnect, be_dai);
	usb_offload_register_send_hw_params(&be_dai_send_usb_hw_params);

	return ret;
}

static int sprd_be_dai_dev_remove(struct platform_device *pdev)
{
	snd_soc_unregister_component(&pdev->dev);

	aud_ipc_ch_close(AMSG_CH_BE_DAI);

	return 0;
}

#ifdef CONFIG_OF
static const struct of_device_id be_dai_of_match[] = {
	{.compatible = "unisoc,lark-be-dai",},
	{},
};

MODULE_DEVICE_TABLE(of, be_dai_of_match);
#endif

struct platform_driver sprd_be_dai_lark_driver = {
	.driver = {
		.name = "sprd-be-dai-lark",
		.owner = THIS_MODULE,
		.of_match_table = be_dai_of_match,
	},
	.probe = sprd_be_dai_dev_probe,
	.remove = sprd_be_dai_dev_remove,
};

MODULE_DESCRIPTION("SPRD ASoC FE DAI driver");
MODULE_LICENSE("GPL");
