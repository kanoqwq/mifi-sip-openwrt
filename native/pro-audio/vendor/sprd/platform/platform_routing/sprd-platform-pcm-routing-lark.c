// SPDX-License-Identifier: GPL-2.0-only
/*
 * audio/sprd/platform/
 *
 * SpreadTrum pcm routing
 *
 * SPDX-FileCopyrightText: 2018 Unisoc (Shanghai) Technologies Co., Ltd
 *
 */

#include <linux/device.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/string.h>
#include <sound/core.h>
#include <sound/soc.h>
#include <sound/soc-dapm.h>
#include <sound/pcm.h>
#include <sound/pcm_params.h>
#include "audio-platform.h"
#include "sprd-platform-pcm-routing-lark.h"
#include "audio-sipc.h"

static struct mutex pcm_routing_mutex;
struct sprd_be_routing_info_t sprd_be_dai_info[BE_DAI_ID_MAX];

void sprd_routing_info_lock(void)
{
	mutex_lock(&pcm_routing_mutex);
}

void sprd_routing_info_unlock(void)
{
	mutex_unlock(&pcm_routing_mutex);
}

static int send_routing_info_to_dsp(u32 command, int scene_id,
			int stream, void *param, size_t param_size)
{
	int ret = 0;

	ret = aud_send_cmd(AMSG_CH_BE_DAI, scene_id, stream,
		command, param, param_size, CMD_FE_BE_ROUTE_TIMEOUT);

	return ret;
}

static void sprd_routing_process(u16 be_id, u16 fe_id, int set)
{
	struct route_info_t route_info;

	if (fe_id > FE_DAI_ID_MAX) {
		pr_err("%s: fe id %d is out of range\n", __func__, fe_id);
		return;
	}

	if (be_id >= BE_DAI_ID_MAX) {
		pr_err("%s: be id %d is out of range\n", __func__, be_id);
		return;
	}
	if (test_bit(fe_id, (unsigned long *)&(sprd_be_dai_info[be_id].fe_dai_id_in_bits)) && set) {
		pr_err("%s: be_id = %d, fe_id = %d, has already bind!", __func__, be_id, fe_id);
		return;
	}
	if (!test_bit(fe_id, (unsigned long *)&(sprd_be_dai_info[be_id].fe_dai_id_in_bits))
		&& !set) {
		pr_err("%s: be_id = %d, fe_id = %d, has already unbind!", __func__, be_id, fe_id);
		return;
	}
	route_info.fe_id = fe_id;
	route_info.be_id = be_id;
	route_info.state = set;

	sprd_routing_info_lock();
	if (set)
		set_bit(fe_id, (unsigned long *)&sprd_be_dai_info[be_id].fe_dai_id_in_bits);
	else
		clear_bit(fe_id, (unsigned long *)&sprd_be_dai_info[be_id].fe_dai_id_in_bits);

	send_routing_info_to_dsp(CMD_FE_BE_ROUTE, 0, 0, &route_info, sizeof(route_info));

	sprd_routing_info_unlock();

	pr_info("%s: be_id = %d, fe_id = %d, set = %x\n", __func__, be_id, fe_id, set);
}

static int sprd_routing_get_mixer(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
	(struct soc_mixer_control *)kcontrol->private_value;

	sprd_routing_info_lock();

	if (test_bit(mc->shift, (unsigned long *)&(sprd_be_dai_info[mc->reg].fe_dai_id_in_bits)))
		ucontrol->value.integer.value[0] = 1;
	else
		ucontrol->value.integer.value[0] = 0;

	sprd_routing_info_unlock();

	pr_debug("%s: reg 0x%x shift 0x%x val %ld\n", __func__, mc->reg, mc->shift,
			ucontrol->value.integer.value[0]);

	return 0;
}

static int sprd_routing_put_mixer(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_dapm_context *dapm = snd_soc_dapm_kcontrol_dapm(kcontrol);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;

	/* BE DAI will open channel AMSG_CH_BE_DAI. */

	if (ucontrol->value.integer.value[0]) {
		sprd_routing_process(mc->reg, mc->shift, 1);
		snd_soc_dapm_mixer_update_power(dapm, kcontrol, 1, NULL);
	} else {
		sprd_routing_process(mc->reg, mc->shift, 0);
		snd_soc_dapm_mixer_update_power(dapm, kcontrol, 0, NULL);
	}

	return 1;
}

/* mixer: vbc da0 */
static const struct snd_kcontrol_new sprd_mixer_controls_vbc_da0_codec[] = {
	SOC_SINGLE_EXT("FAST_DA0_CODEC", BE_DAI_ID_VBC_DA0_CODEC,
	FE_DAI_ID_FAST_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("FAST_DPBF_DA0_CODEC", BE_DAI_ID_VBC_DA0_CODEC,
	FE_DAI_ID_FAST_DPBF_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("OFFLOAD_DA0_CODEC", BE_DAI_ID_VBC_DA0_CODEC,
	FE_DAI_ID_OFFLOAD, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_DA0_CODEC", BE_DAI_ID_VBC_DA0_CODEC,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_DA0_CODEC", BE_DAI_ID_VBC_DA0_CODEC,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("LOOP_DA0_CODEC", BE_DAI_ID_VBC_DA0_CODEC,
	FE_DAI_ID_LOOP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("MM_DA0_CODEC", BE_DAI_ID_VBC_DA0_CODEC,
	FE_DAI_ID_MM_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("FM_DSP_DA0_CODEC", BE_DAI_ID_VBC_DA0_CODEC,
	FE_DAI_ID_FM, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_da0_none_codec[] = {
	SOC_SINGLE_EXT("FAST_DA0_NONE_CODEC", BE_DAI_ID_VBC_DA0_NONE_CODEC,
	FE_DAI_ID_FAST_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("FAST_DPBF_DA0_NONE_CODEC", BE_DAI_ID_VBC_DA0_NONE_CODEC,
	FE_DAI_ID_FAST_DPBF_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("OFFLOAD_DA0_NONE_CODEC", BE_DAI_ID_VBC_DA0_NONE_CODEC,
	FE_DAI_ID_OFFLOAD, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_DA0_NONE_CODEC", BE_DAI_ID_VBC_DA0_NONE_CODEC,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_DA0_NONE_CODEC", BE_DAI_ID_VBC_DA0_NONE_CODEC,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("LOOP_DA0_NONE_CODEC", BE_DAI_ID_VBC_DA0_NONE_CODEC,
	FE_DAI_ID_LOOP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("MM_DA0_NONE_CODEC", BE_DAI_ID_VBC_DA0_NONE_CODEC,
	FE_DAI_ID_MM_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("FM_DSP_DA0_NONE_CODEC", BE_DAI_ID_VBC_DA0_NONE_CODEC,
	FE_DAI_ID_FM, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

/* mixer: vbc da1 */
static const struct snd_kcontrol_new sprd_mixer_controls_vbc_da1_codec[] = {
	SOC_SINGLE_EXT("FAST_DA1_CODEC", BE_DAI_ID_VBC_DA1_CODEC,
	FE_DAI_ID_FAST_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("FAST_DPBF_DA1_CODEC", BE_DAI_ID_VBC_DA1_CODEC,
	FE_DAI_ID_FAST_DPBF_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("OFFLOAD_DA1_CODEC", BE_DAI_ID_VBC_DA1_CODEC,
	FE_DAI_ID_OFFLOAD, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_DA1_CODEC", BE_DAI_ID_VBC_DA1_CODEC,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_DA1_CODEC", BE_DAI_ID_VBC_DA1_CODEC,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("LOOP_DA1_CODEC", BE_DAI_ID_VBC_DA1_CODEC,
	FE_DAI_ID_LOOP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("MM_DA1_CODEC", BE_DAI_ID_VBC_DA1_CODEC,
	FE_DAI_ID_MM_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("FM_DSP_DA1_CODEC", BE_DAI_ID_VBC_DA1_CODEC,
	FE_DAI_ID_FM, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_da1_bt[] = {
	SOC_SINGLE_EXT("FAST_DA1_BT", BE_DAI_ID_VBC_DA1_BT,
	FE_DAI_ID_FAST_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("FAST_DPBF_DA1_BT", BE_DAI_ID_VBC_DA1_BT,
	FE_DAI_ID_FAST_DPBF_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_DA1_BT", BE_DAI_ID_VBC_DA1_BT,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_DA1_BT", BE_DAI_ID_VBC_DA1_BT,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("MM_DA1_BT", BE_DAI_ID_VBC_DA1_BT,
	FE_DAI_ID_MM_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_da2_codec[] = {
	SOC_SINGLE_EXT("USS_DA2_CODEC", BE_DAI_ID_VBC_DA2_CODEC,
	FE_DAI_ID_USS, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_da2_none_codec[] = {
	SOC_SINGLE_EXT("USS_DA2_NONE_CODEC", BE_DAI_ID_VBC_DA2_NONE_CODEC,
	FE_DAI_ID_USS, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

/* vbc da3 for hifi playback */
static const struct snd_kcontrol_new sprd_mixer_controls_vbc_da3_hifi_codec[] = {
	SOC_SINGLE_EXT("HIFI_FAST_DA3_CODEC", BE_DAI_ID_VBC_DA3_HIFI_CODEC,
	FE_DAI_ID_HIFI_FAST_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_da3_hifi_none_codec[] = {
	SOC_SINGLE_EXT("HIFI_FAST_NONE_CODEC", BE_DAI_ID_VBC_DA3_HIFI_NONE_CODEC,
	FE_DAI_ID_HIFI_FAST_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

/* mixer: vbc ap01*/
static const struct snd_kcontrol_new sprd_mixer_controls_vbc_ap01_da0_codec[] = {
	SOC_SINGLE_EXT("AP01_DA0_CODEC", BE_DAI_ID_VBC_AP01_DA0_CODEC,
	FE_DAI_ID_NORMAL_AP01, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_ap01_da1_codec[] = {
	SOC_SINGLE_EXT("AP01_DA1_CODEC", BE_DAI_ID_VBC_AP01_DA1_CODEC,
	FE_DAI_ID_NORMAL_AP01, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_ap01_da1_bt[] = {
	SOC_SINGLE_EXT("AP01_DA1_BT", BE_DAI_ID_VBC_AP01_DA1_BT,
	FE_DAI_ID_NORMAL_AP01, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

/* mixer: vbc ap23*/
static const struct snd_kcontrol_new sprd_mixer_controls_vbc_ap23_da0_codec[] = {
	SOC_SINGLE_EXT("AP23_DA0_CODEC", BE_DAI_ID_VBC_AP23_DA0_CODEC,
	FE_DAI_ID_NORMAL_AP23, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_ap23_da1_codec[] = {
	SOC_SINGLE_EXT("AP23_DA1_CODEC", BE_DAI_ID_VBC_AP23_DA1_CODEC,
	FE_DAI_ID_NORMAL_AP23, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_ap23_da1_bt[] = {
	SOC_SINGLE_EXT("AP23_DA1_BT", BE_DAI_ID_VBC_AP23_DA1_BT,
	FE_DAI_ID_NORMAL_AP23, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

/* mixer: vbc fm*/
static const struct snd_kcontrol_new sprd_mixer_controls_vbc_fm_da0_codec[] = {
	SOC_SINGLE_EXT("FM_DA0_CODEC", BE_DAI_ID_VBC_FM_DA0_CODEC,
	FE_DAI_ID_FM, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_fm_da0_none_codec[] = {
	SOC_SINGLE_EXT("FM_DA0_NONE_CODEC", BE_DAI_ID_VBC_FM_DA0_NONE_CODEC,
	FE_DAI_ID_FM, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_fm_da1_codec[] = {
	SOC_SINGLE_EXT("FM_DA1_CODEC", BE_DAI_ID_VBC_FM_DA1_CODEC,
	FE_DAI_ID_FM, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_fm_da1_none_codec[] = {
	SOC_SINGLE_EXT("FM_DA1_NONE_CODEC", BE_DAI_ID_VBC_FM_DA1_NONE_CODEC,
	FE_DAI_ID_FM, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

/* capture */
static const struct snd_kcontrol_new sprd_mixer_controls_vbc_ad6_ap01_capture[] = {
	SOC_SINGLE_EXT("AP01_AD6_CODEC", BE_DAI_ID_VBC_AD6_AP01_CODEC,
	FE_DAI_ID_NORMAL_AP01, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("AP01_AD6_NONE_CODEC", BE_DAI_ID_VBC_AD6_AP01_NONE_CODEC,
	FE_DAI_ID_NORMAL_AP01, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_ad7_ap23_capture[] = {
	SOC_SINGLE_EXT("AP23_AD7_CODEC", BE_DAI_ID_VBC_AD7_AP23_CODEC,
	FE_DAI_ID_NORMAL_AP23, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("AP23_AD7_NONE_CODEC", BE_DAI_ID_VBC_AD7_AP23_NONE_CODEC,
	FE_DAI_ID_NORMAL_AP23, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_capture_dsp[] = {
	SOC_SINGLE_EXT("CAPTURE_AD0_CODEC", BE_DAI_ID_VBC_AD0_CODEC,
	FE_DAI_ID_CAPTURE_DSP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAPTURE_AD0_NONE_CODEC", BE_DAI_ID_VBC_AD0_NONE_CODEC,
	FE_DAI_ID_CAPTURE_DSP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAPTURE_AD1_CODEC", BE_DAI_ID_VBC_AD1_CODEC,
	FE_DAI_ID_CAPTURE_DSP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAPTURE_AD1_BT", BE_DAI_ID_VBC_AD1_BT,
	FE_DAI_ID_CAPTURE_DSP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAPTURE_AD0_AD1_CODEC", BE_DAI_ID_VBC_AD0_AD1_CODEC,
	FE_DAI_ID_CAPTURE_DSP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAPTURE_BLE_IN", BE_DAI_ID_VBC_BLE_IN,
	FE_DAI_ID_CAPTURE_DSP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAPTURE_USB_C", BE_DAI_ID_USB_OFFLOAD_C,
	FE_DAI_ID_CAPTURE_DSP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAPTURE_AD2_AD4_NONE_CODEC", BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC,
	FE_DAI_ID_CAPTURE_DSP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_tdm0_dsp_playback[] = {
	SOC_SINGLE_EXT("FE_TDM0_P", BE_DAI_ID_TDM0_DSP_P,
	FE_DAI_ID_TDM0_DSP_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_tdm1_dsp_playback[] = {
	SOC_SINGLE_EXT("FE_TDM1_P", BE_DAI_ID_TDM1_DSP_P,
	FE_DAI_ID_TDM1_DSP_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_tdm2_dsp_playback[] = {
	SOC_SINGLE_EXT("FE_TDM2_P", BE_DAI_ID_TDM2_DSP_P,
	FE_DAI_ID_TDM2_DSP_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_tdm3_dsp_playback[] = {
	SOC_SINGLE_EXT("FE_TDM3_P", BE_DAI_ID_TDM3_DSP_P,
	FE_DAI_ID_TDM3_DSP_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_tdm_dsp_capture[] = {
	SOC_SINGLE_EXT("FE_TDM_C", BE_DAI_ID_TDM_DSP_C,
	FE_DAI_ID_TDM_DSP_C, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_hdmi_capture[] = {
	SOC_SINGLE_EXT("FE_HDMI_C", BE_DAI_ID_TDM_DSP_C,
	FE_DAI_ID_HDMI_C, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

 static const struct snd_kcontrol_new sprd_mixer_controls_voice[] = {
	SOC_SINGLE_EXT("VOICE_AD0_CODEC", BE_DAI_ID_VBC_AD0_CODEC,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_AD0_NONE_CODEC", BE_DAI_ID_VBC_AD0_NONE_CODEC,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_AD1_CODEC", BE_DAI_ID_VBC_AD1_CODEC,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_AD1_BT", BE_DAI_ID_VBC_AD1_BT,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_AD4_NONE_CODEC", BE_DAI_ID_VBC_AD4_NONE_CODEC,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_AD5_NONE_CODEC", BE_DAI_ID_VBC_AD5_NONE_CODEC,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_AD0_AD1_CODEC", BE_DAI_ID_VBC_AD0_AD1_CODEC,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_BLE_IN", BE_DAI_ID_VBC_BLE_IN,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_USB_C", BE_DAI_ID_USB_OFFLOAD_C,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_AD2_AD4_NONE_CODEC", BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

 static const struct snd_kcontrol_new sprd_mixer_controls_voip[] = {
	SOC_SINGLE_EXT("VOIP_AD0_CODEC", BE_DAI_ID_VBC_AD0_CODEC,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_AD0_NONE_CODEC", BE_DAI_ID_VBC_AD0_NONE_CODEC,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_AD1_CODEC", BE_DAI_ID_VBC_AD1_CODEC,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_AD1_BT", BE_DAI_ID_VBC_AD1_BT,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_AD4_NONE_CODEC", BE_DAI_ID_VBC_AD4_NONE_CODEC,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_AD5_NONE_CODEC", BE_DAI_ID_VBC_AD5_NONE_CODEC,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_AD0_AD1_CODEC", BE_DAI_ID_VBC_AD0_AD1_CODEC,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_BLE_IN", BE_DAI_ID_VBC_BLE_IN,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_USB_C", BE_DAI_ID_USB_OFFLOAD_C,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_AD2_AD4_NONE_CODEC", BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_voice_capture[] = {
	SOC_SINGLE_EXT("VOICE_CAP", BE_DAI_ID_VOICE_CAP,
	FE_DAI_ID_VOICE_CAPTURE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_loop[] = {
	SOC_SINGLE_EXT("LOOP_AD0_CODEC", BE_DAI_ID_VBC_AD0_CODEC,
	FE_DAI_ID_LOOP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("LOOP_AD0_NONE_CODEC", BE_DAI_ID_VBC_AD0_NONE_CODEC,
	FE_DAI_ID_LOOP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("LOOP_AD1_CODEC", BE_DAI_ID_VBC_AD1_CODEC,
	FE_DAI_ID_LOOP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("LOOP_AD0_AD1_CODEC", BE_DAI_ID_VBC_AD0_AD1_CODEC,
	FE_DAI_ID_LOOP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("LOOP_BLE_IN", BE_DAI_ID_VBC_BLE_IN,
	FE_DAI_ID_LOOP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("LOOP_AD2_AD4_NONE_CODEC", BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC,
	FE_DAI_ID_LOOP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_fm_cap[] = {
	SOC_SINGLE_EXT("FM_CAP_AD3_NONE_CODEC", BE_DAI_ID_VBC_AD3_FM_NONE_CODEC,
	FE_DAI_ID_FM_CAP_DSP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_dump[] = {
	SOC_SINGLE_EXT("DUMP_AD4_NONE_CODEC", BE_DAI_ID_VBC_AD4_NONE_CODEC,
	FE_DAI_ID_DUMP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("DUMP_AD5_NONE_CODEC", BE_DAI_ID_VBC_AD5_NONE_CODEC,
	FE_DAI_ID_DUMP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_voice_playback[] = {
	SOC_SINGLE_EXT("VOICE_PLAY", BE_DAI_ID_VOICE_PLAY,
	FE_DAI_ID_VOICE_PCM_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_recognition[] = {
	SOC_SINGLE_EXT("RECOGNITION_VAD", BE_DAI_ID_RECOGNITION_VAD,
	FE_DAI_ID_RECOGNITION, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("RECOGNITION_INT", BE_DAI_ID_RECOGNITION_INT,
	FE_DAI_ID_RECOGNITION, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vts_virt[] = {
	SOC_SINGLE_EXT("VTS_VIRT_AD0_CODEC", BE_DAI_ID_VBC_AD0_CODEC,
	FE_DAI_ID_VTS_VIRT, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VTS_VIRT_AD1_CODEC", BE_DAI_ID_VBC_AD1_CODEC,
	FE_DAI_ID_VTS_VIRT, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VTS_VIRT_AD0_AD1_CODEC", BE_DAI_ID_VBC_AD0_AD1_CODEC,
	FE_DAI_ID_VTS_VIRT, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VTS_VIRT_VAD", BE_DAI_ID_VTS_VAD,
	FE_DAI_ID_VTS_VIRT, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VTS_VIRT_AD2_AD4_NONE_CODEC", BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC,
	FE_DAI_ID_VTS_VIRT, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_capture_dpbf[] = {
	SOC_SINGLE_EXT("CAP_DPBF_AD0_CODEC", BE_DAI_ID_VBC_AD0_CODEC,
	FE_DAI_ID_CAPTURE_DPBF, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAP_DPBF_AD0_NONE_CODEC", BE_DAI_ID_VBC_AD0_NONE_CODEC,
	FE_DAI_ID_CAPTURE_DPBF, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAP_DPBF_AD1_CODEC", BE_DAI_ID_VBC_AD1_CODEC,
	FE_DAI_ID_CAPTURE_DPBF, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAP_DPBF_AD1_BT", BE_DAI_ID_VBC_AD1_BT,
	FE_DAI_ID_CAPTURE_DPBF, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAP_DPBF_AD0_AD1_CODEC", BE_DAI_ID_VBC_AD0_AD1_CODEC,
	FE_DAI_ID_CAPTURE_DPBF, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAP_DPBF_USB_C", BE_DAI_ID_USB_OFFLOAD_C,
	FE_DAI_ID_CAPTURE_DPBF, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("CAP_AD2_AD4_NONE_CODEC", BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC,
	FE_DAI_ID_CAPTURE_DPBF, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_uss[] = {
	SOC_SINGLE_EXT("USS_AD0_CODEC", BE_DAI_ID_VBC_AD0_CODEC,
	FE_DAI_ID_USS, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("USS_AD0_NONE_CODEC", BE_DAI_ID_VBC_AD0_NONE_CODEC,
	FE_DAI_ID_USS, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("USS_AD0_AD1_CODEC", BE_DAI_ID_VBC_AD0_AD1_CODEC,
	FE_DAI_ID_USS, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("USS_AD2_AD4_NONE_CODEC", BE_DAI_ID_VBC_AD2_AD4_NONE_CODEC,
	FE_DAI_ID_USS, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_a2dp_offload_playback[] = {
	SOC_SINGLE_EXT("FAST_A2DP_OFFLOAD", BE_DAI_ID_VBC_A2DP_OFFLOAD,
	FE_DAI_ID_FAST_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("MM_A2DP_OFFLOAD", BE_DAI_ID_VBC_A2DP_OFFLOAD,
	FE_DAI_ID_MM_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("OFFLOAD_A2DP_OFFLOAD", BE_DAI_ID_VBC_A2DP_OFFLOAD,
	FE_DAI_ID_OFFLOAD, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("FAST_DPBF_A2DP_OFFLOAD", BE_DAI_ID_VBC_A2DP_OFFLOAD,
	FE_DAI_ID_FAST_DPBF_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_A2DP_OFFLOAD", BE_DAI_ID_VBC_A2DP_OFFLOAD,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_A2DP_OFFLOAD", BE_DAI_ID_VBC_A2DP_OFFLOAD,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("LOOP_A2DP_OFFLOAD", BE_DAI_ID_VBC_A2DP_OFFLOAD,
	FE_DAI_ID_LOOP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_vbc_ble_broadcast_playback[] = {
	SOC_SINGLE_EXT("FAST_BLE_BROADCAST", BE_DAI_ID_VBC_BLE_BROADCAST,
	FE_DAI_ID_FAST_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("MM_BLE_BROADCAST", BE_DAI_ID_VBC_BLE_BROADCAST,
	FE_DAI_ID_MM_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("OFFLOAD_BLE_BROADCAST", BE_DAI_ID_VBC_BLE_BROADCAST,
	FE_DAI_ID_OFFLOAD, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("FAST_DPBF_BLE_BROADCAST", BE_DAI_ID_VBC_BLE_BROADCAST,
	FE_DAI_ID_FAST_DPBF_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_BLE_BROADCAST", BE_DAI_ID_VBC_BLE_BROADCAST,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_BLE_BROADCAST", BE_DAI_ID_VBC_BLE_BROADCAST,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("LOOP_BLE_BROADCAST", BE_DAI_ID_VBC_BLE_BROADCAST,
	FE_DAI_ID_LOOP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_kcontrol_new sprd_mixer_controls_usb_offload_playback[] = {
	SOC_SINGLE_EXT("FAST_USB_P", BE_DAI_ID_USB_OFFLOAD_P,
	FE_DAI_ID_FAST_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("FAST_DPBF_USB_P", BE_DAI_ID_USB_OFFLOAD_P,
	FE_DAI_ID_FAST_DPBF_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("OFFLOAD_USB_P", BE_DAI_ID_USB_OFFLOAD_P,
	FE_DAI_ID_OFFLOAD, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOICE_USB_P", BE_DAI_ID_USB_OFFLOAD_P,
	FE_DAI_ID_VOICE, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("VOIP_USB_P", BE_DAI_ID_USB_OFFLOAD_P,
	FE_DAI_ID_VOIP, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("MM_USB_P", BE_DAI_ID_USB_OFFLOAD_P,
	FE_DAI_ID_MM_P, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),

	SOC_SINGLE_EXT("FM_DSP_USB_P", BE_DAI_ID_USB_OFFLOAD_P,
	FE_DAI_ID_FM, 1, 0, sprd_routing_get_mixer,
	sprd_routing_put_mixer),
};

static const struct snd_soc_dapm_widget sprd_pcm_routing_widgets[] = {
	/* FE AIF */
	SND_SOC_DAPM_AIF_IN("FE_IF_NORMAL_AP01_P", "FE_DAI_NORMAL_AP01_P",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_NORMAL_AP01_C", "FE_DAI_NORMAL_AP01_C",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_NORMAL_AP23_P", "FE_DAI_NORMAL_AP23_P",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_NORMAL_AP23_C", "FE_DAI_NORMAL_AP23_C",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_CAP_DSP_C", "FE_DAI_CAP_DSP_C", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_FAST_P", "FE_DAI_FAST_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_OFFLOAD_P", "FE_DAI_OFFLOAD_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_VOICE_P", "FE_DAI_VOICE_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_VOICE_C", "FE_DAI_VOICE_C", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_VOIP_P", "FE_DAI_VOIP_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_VOIP_C", "FE_DAI_VOIP_C", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_FM_P", "FE_DAI_FM_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_FM_DSP_P", "FE_DAI_FM_DSP_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_FM_CAP_C", "FE_DAI_FM_CAP_C", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_FM_CAP_DSP_C", "FE_DAI_FM_CAP_DSP_C",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_VOICE_CAP_C", "FE_DAI_VOICE_CAP_C",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_LOOP_P", "FE_DAI_LOOP_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_LOOP_C", "FE_DAI_LOOP_C", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_A2DP_OFFLOAD_P", "FE_DAI_A2DP_OFFLOAD_P",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_A2DP_PCM_P", "FE_DAI_A2DP_PCM_P",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_BTSCO_CAP_DSP_C", "FE_DAI_BTSCO_CAP_DSP_C",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_DUMP_C", "FE_DAI_DUMP_C", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_BTCAP_AP_C", "FE_DAI_BTCAP_AP_C",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_HFP_P", "FE_DAI_HFP_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_HFP_C", "FE_DAI_HFP_C", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_RECOGNISE_CAP_C", "FE_DAI_RECOGNISE_CAP_C",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_VOICE_PCM_P", "FE_DAI_VOICE_PCM_P",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_HIFI_P", "FE_DAI_HIFI_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_HIFI_FAST_P", "FE_DAI_ID_HIFI_FAST_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("DP_DL",
			"DisplayPort MultiMedia Playback", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_MM_P", "FE_DAI_MM_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_RECOGNITION_C", "FE_DAI_RECOGNITION_C",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_VTS_VIRT_C", "FE_DAI_VTS_VIRT_C",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_FAST_DPBF_P", "FE_DAI_FAST_DPBF_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_CAPTURE_DPBF_C", "FE_DAI_CAPTURE_DPBF_C",
		0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_TDM0_DSP_P", "FE_DAI_TDM0_DSP_P", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_TDM1_DSP_P", "FE_DAI_TDM1_DSP_P", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_TDM2_DSP_P", "FE_DAI_TDM2_DSP_P", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_TDM3_DSP_P", "FE_DAI_TDM3_DSP_P", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_TDM_DSP_C", "FE_DAI_TDM_DSP_C", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("FE_IF_USS_P", "FE_DAI_USS_P", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_USS_C", "FE_DAI_USS_C", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("FE_IF_HDMI_C", "FE_DAI_HDMI_C", 0, 0, 0, 0),

	/* BE AIF */
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_DA0_CODEC", "BE_DAI_VBC_DA0_CODEC", -1, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_DA0_NONE_CODEC", "BE_DAI_VBC_DA0_NONE_CODEC", -1, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_DA1_CODEC", "BE_DAI_VBC_DA1_CODEC", -1, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_DA1_BT", "BE_DAI_VBC_DA1_BT", -1, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_DA2_CODEC", "BE_DAI_VBC_DA2_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_DA2_NONE_CODEC", "BE_DAI_VBC_DA2_NONE_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_DA3_HIFI_CODEC", "BE_DAI_VBC_DA3_HIFI_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_DA3_HIFI_NONE_CODEC", "BE_DAI_VBC_DA3_HIFI_NONE_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_AP01_DA0_CODEC", "BE_DAI_VBC_AP01_DA0_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_AP01_DA1_CODEC", "BE_DAI_VBC_AP01_DA1_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_AP01_DA1_BT", "BE_DAI_VBC_AP01_DA1_BT", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_AP23_DA0_CODEC", "BE_DAI_VBC_AP23_DA0_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_AP23_DA1_CODEC", "BE_DAI_VBC_AP23_DA1_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_AP23_DA1_BT", "BE_DAI_VBC_AP23_DA1_BT", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_FM_DA0_CODEC", "BE_DAI_VBC_FM_DA0_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_FM_DA0_NONE_CODEC", "BE_DAI_VBC_FM_DA0_NONE_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_FM_DA1_CODEC", "BE_DAI_VBC_FM_DA1_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_FM_DA1_NONE_CODEC", "BE_DAI_VBC_FM_DA1_NONE_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_DA7_CODEC", "BE_DAI_VBC_DA7_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_DA7_NONE_CODEC", "BE_DAI_VBC_DA7_NONE_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VOICE_PLAY", "BE_DAI_VOICE_PLAY", 0, 0, 0, 0),

	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD0_CODEC", "BE_DAI_VBC_AD0_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD0_NONE_CODEC", "BE_DAI_VBC_AD0_NONE_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD1_CODEC", "BE_DAI_VBC_AD1_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD1_BT", "BE_DAI_VBC_AD1_BT", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD2_CODEC", "BE_DAI_VBC_AD2_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD2_NONE_CODEC", "BE_DAI_VBC_AD2_NONE_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD3_FM_NONE_CODEC", "BE_DAI_VBC_AD3_FM_NONE_CODEC",
		0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD4_CODEC", "BE_DAI_VBC_AD4_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD4_NONE_CODEC", "BE_DAI_VBC_AD4_NONE_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD5_CODEC", "BE_DAI_VBC_AD5_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD5_NONE_CODEC", "BE_DAI_VBC_AD5_NONE_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD6_AP01_CODEC", "BE_DAI_VBC_AD6_AP01_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD6_AP01_NONE_CODEC", "BE_DAI_VBC_AD6_AP01_NONE_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD7_AP23_CODEC", "BE_DAI_VBC_AD7_AP23_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD7_AP23_NONE_CODEC", "BE_DAI_VBC_AD7_AP23_NONE_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD8_AP01_CODEC", "BE_DAI_VBC_AD8_AP01_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD8_AP01_NONE_CODEC", "BE_DAI_VBC_AD8_AP01_NONE_CODEC",
		0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD9_AP23_CODEC", "BE_DAI_VBC_AD9_AP23_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD9_AP23_NONE_CODEC", "BE_DAI_VBC_AD9_AP23_NONE_CODEC",
		0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VOICE_CAP", "BE_DAI_VOICE_CAP", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_RECOGNITION_VAD", "BE_DAI_RECOGNITION_VAD", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_TDM0_DSP_P", "BE_DAI_TDM0_DSP_P", -1, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_TDM1_DSP_P", "BE_DAI_TDM1_DSP_P", -1, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_TDM2_DSP_P", "BE_DAI_TDM2_DSP_P", -1, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_TDM3_DSP_P", "BE_DAI_TDM3_DSP_P", -1, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_TDM_DSP_C", "BE_DAI_TDM_DSP_C", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_RECOGNITION_INT", "BE_DAI_RECOGNITION_INT", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD0_AD1_CODEC", "BE_DAI_VBC_AD0_AD1_CODEC", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VTS_VAD", "BE_DAI_VTS_VAD", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_USB_OFFLOAD_P", "BE_DAI_USB_OFFLOAD_P", -1, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_USB_OFFLOAD_C", "BE_DAI_USB_OFFLOAD_C", 0, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_AD2_AD4_NONE_CODEC",
			"BE_DAI_VBC_AD2_AD4_NONE_CODEC", 0, 0, 0, 0),

	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_A2DP_OFFLOAD", "BE_DAI_VBC_A2DP_OFFLOAD",
		-1, 0, 0, 0),
	SND_SOC_DAPM_AIF_IN("BE_IF_VBC_BLE_BROADCAST", "BE_DAI_VBC_BLE_BROADCAST",
		-1, 0, 0, 0),
	SND_SOC_DAPM_AIF_OUT("BE_IF_VBC_BLE_IN", "BE_DAI_VBC_BLE_IN",
		0, 0, 0, 0),

	/* Switch widget */
	SND_SOC_DAPM_MIXER("VBC_DA0_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_da0_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_da0_codec)),

	SND_SOC_DAPM_MIXER("VBC_DA0_NONE_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_da0_none_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_da0_none_codec)),

	SND_SOC_DAPM_MIXER("VBC_DA1_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_da1_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_da1_codec)),

	SND_SOC_DAPM_MIXER("VBC_DA1_BT", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_da1_bt,
		ARRAY_SIZE(sprd_mixer_controls_vbc_da1_bt)),

	SND_SOC_DAPM_MIXER("VBC_DA2_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_da2_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_da2_codec)),

	SND_SOC_DAPM_MIXER("VBC_DA2_NONE_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_da2_none_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_da2_none_codec)),

	SND_SOC_DAPM_MIXER("VBC_HIFI_DA3_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_da3_hifi_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_da3_hifi_codec)),

	SND_SOC_DAPM_MIXER("VBC_HIFI_NONE_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_da3_hifi_none_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_da3_hifi_none_codec)),

	SND_SOC_DAPM_MIXER("VBC_AP01_DA0_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_ap01_da0_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_ap01_da0_codec)),

	SND_SOC_DAPM_MIXER("VBC_AP01_DA1_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_ap01_da1_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_ap01_da1_codec)),

	SND_SOC_DAPM_MIXER("VBC_AP01_DA1_BT", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_ap01_da1_bt,
		ARRAY_SIZE(sprd_mixer_controls_vbc_ap01_da1_bt)),

	SND_SOC_DAPM_MIXER("VBC_AP23_DA0_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_ap23_da0_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_ap23_da0_codec)),

	SND_SOC_DAPM_MIXER("VBC_AP23_DA1_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_ap23_da1_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_ap23_da1_codec)),

	SND_SOC_DAPM_MIXER("VBC_AP23_DA1_BT", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_ap23_da1_bt,
		ARRAY_SIZE(sprd_mixer_controls_vbc_ap23_da1_bt)),

	SND_SOC_DAPM_MIXER("VBC_FM_DA0_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_fm_da0_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_fm_da0_codec)),

	SND_SOC_DAPM_MIXER("VBC_FM_DA0_NONE_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_fm_da0_none_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_fm_da0_none_codec)),

	SND_SOC_DAPM_MIXER("VBC_FM_DA1_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_fm_da1_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_fm_da1_codec)),

	SND_SOC_DAPM_MIXER("VBC_FM_DA1_NONE_CODEC", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_fm_da1_none_codec,
		ARRAY_SIZE(sprd_mixer_controls_vbc_fm_da1_none_codec)),

	SND_SOC_DAPM_MIXER("VBC_AP01_CAPTURE", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_ad6_ap01_capture,
		ARRAY_SIZE(sprd_mixer_controls_vbc_ad6_ap01_capture)),

	SND_SOC_DAPM_MIXER("VBC_AP23_CAPTURE", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_ad7_ap23_capture,
		ARRAY_SIZE(sprd_mixer_controls_vbc_ad7_ap23_capture)),

	SND_SOC_DAPM_MIXER("VBC_CAPTURE_DSP", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_capture_dsp,
		ARRAY_SIZE(sprd_mixer_controls_capture_dsp)),

	SND_SOC_DAPM_MIXER("VOICE", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_voice,
		ARRAY_SIZE(sprd_mixer_controls_voice)),

	SND_SOC_DAPM_MIXER("VOIP", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_voip,
		ARRAY_SIZE(sprd_mixer_controls_voip)),

	SND_SOC_DAPM_MIXER("DSP_VOICE_CAP", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_voice_capture,
		ARRAY_SIZE(sprd_mixer_controls_voice_capture)),

	SND_SOC_DAPM_MIXER("LOOP", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_loop,
		ARRAY_SIZE(sprd_mixer_controls_loop)),

	SND_SOC_DAPM_MIXER("VBC_FM_CAPTURE", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_fm_cap,
		ARRAY_SIZE(sprd_mixer_controls_fm_cap)),

	SND_SOC_DAPM_MIXER("VBC_DUMP", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_dump,
		ARRAY_SIZE(sprd_mixer_controls_vbc_dump)),

	SND_SOC_DAPM_MIXER("DSP_VOICE_PLAY", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_voice_playback,
		ARRAY_SIZE(sprd_mixer_controls_voice_playback)),

	SND_SOC_DAPM_MIXER("RECOGNITION", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_recognition,
		ARRAY_SIZE(sprd_mixer_controls_recognition)),

	SND_SOC_DAPM_MIXER("VTS", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vts_virt,
		ARRAY_SIZE(sprd_mixer_controls_vts_virt)),

	SND_SOC_DAPM_MIXER("VBC_CAPTURE_DPBF", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_capture_dpbf,
		ARRAY_SIZE(sprd_mixer_controls_capture_dpbf)),

	SND_SOC_DAPM_MIXER("TDM0_PLAYBACK", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_tdm0_dsp_playback,
		ARRAY_SIZE(sprd_mixer_controls_tdm0_dsp_playback)),
	SND_SOC_DAPM_MIXER("TDM1_PLAYBACK", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_tdm1_dsp_playback,
		ARRAY_SIZE(sprd_mixer_controls_tdm1_dsp_playback)),
	SND_SOC_DAPM_MIXER("TDM2_PLAYBACK", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_tdm2_dsp_playback,
		ARRAY_SIZE(sprd_mixer_controls_tdm2_dsp_playback)),
	SND_SOC_DAPM_MIXER("TDM3_PLAYBACK", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_tdm3_dsp_playback,
		ARRAY_SIZE(sprd_mixer_controls_tdm3_dsp_playback)),
	SND_SOC_DAPM_MIXER("TDM_CAPTURE", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_tdm_dsp_capture,
		ARRAY_SIZE(sprd_mixer_controls_tdm_dsp_capture)),

	SND_SOC_DAPM_MIXER("USS", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_uss,
		ARRAY_SIZE(sprd_mixer_controls_uss)),

	SND_SOC_DAPM_MIXER("A2DP_OFFLOAD", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_a2dp_offload_playback,
		ARRAY_SIZE(sprd_mixer_controls_vbc_a2dp_offload_playback)),

	SND_SOC_DAPM_MIXER("BLE_BROADCAST", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_vbc_ble_broadcast_playback,
		ARRAY_SIZE(sprd_mixer_controls_vbc_ble_broadcast_playback)),

	SND_SOC_DAPM_MIXER("USB_OFFLOAD", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_usb_offload_playback,
		ARRAY_SIZE(sprd_mixer_controls_usb_offload_playback)),

	SND_SOC_DAPM_MIXER("HDMI_CAPTURE", SND_SOC_NOPM,
		0, 0, sprd_mixer_controls_hdmi_capture,
		ARRAY_SIZE(sprd_mixer_controls_hdmi_capture)),
};

static const struct snd_soc_dapm_route sprd_pcm_routing_intercon[] = {
	/* AP01 Playback */
	{"VBC_AP01_DA0_CODEC", "AP01_DA0_CODEC", "FE_IF_NORMAL_AP01_P"},
	{"BE_IF_VBC_AP01_DA0_CODEC", NULL, "VBC_AP01_DA0_CODEC"},

	{"VBC_AP01_DA1_CODEC", "AP01_DA1_CODEC", "FE_IF_NORMAL_AP01_P"},
	{"BE_IF_VBC_AP01_DA1_CODEC", NULL, "VBC_AP01_DA1_CODEC"},

	{"VBC_AP01_DA1_BT", "AP01_DA1_BT", "FE_IF_NORMAL_AP01_P"},
	{"BE_IF_VBC_AP01_DA1_BT", NULL, "VBC_AP01_DA1_BT"},

	/* AP01 Capture */
	{"VBC_AP01_CAPTURE", "AP01_AD6_CODEC", "BE_IF_VBC_AD6_AP01_CODEC"},
	{"FE_IF_NORMAL_AP01_C", NULL, "VBC_AP01_CAPTURE"},

	{"VBC_AP01_CAPTURE", "AP01_AD6_NONE_CODEC", "BE_IF_VBC_AD6_AP01_NONE_CODEC"},
	{"FE_IF_NORMAL_AP01_C", NULL, "VBC_AP01_CAPTURE"},

	/* AP23 Playback */
	{"VBC_AP23_DA0_CODEC", "AP23_DA0_CODEC", "FE_IF_NORMAL_AP23_P"},
	{"BE_IF_VBC_AP23_DA0_CODEC", NULL, "VBC_AP23_DA0_CODEC"},

	{"VBC_AP23_DA1_CODEC", "AP23_DA1_CODEC", "FE_IF_NORMAL_AP23_P"},
	{"BE_IF_VBC_AP23_DA1_CODEC", NULL, "VBC_AP23_DA1_CODEC"},

	{"VBC_AP23_DA1_BT", "AP23_DA1_BT", "FE_IF_NORMAL_AP23_P"},
	{"BE_IF_VBC_AP23_DA1_BT", NULL, "VBC_AP23_DA1_BT"},

	/* AP23 Capture: AD7 to AP, AD0/AD1 for input */
	{"VBC_AP23_CAPTURE", "AP23_AD7_CODEC", "BE_IF_VBC_AD7_AP23_CODEC"},
	{"FE_IF_NORMAL_AP23_C", NULL, "VBC_AP23_CAPTURE"},

	{"VBC_AP23_CAPTURE", "AP23_AD7_NONE_CODEC", "BE_IF_VBC_AD7_AP23_NONE_CODEC"},
	{"FE_IF_NORMAL_AP23_C", NULL, "VBC_AP23_CAPTURE"},

	/* DSP Capture */
	{"VBC_CAPTURE_DSP", "CAPTURE_AD0_CODEC", "BE_IF_VBC_AD0_CODEC"},
	{"FE_IF_CAP_DSP_C", NULL, "VBC_CAPTURE_DSP"},

	{"VBC_CAPTURE_DSP", "CAPTURE_AD0_NONE_CODEC", "BE_IF_VBC_AD0_NONE_CODEC"},
	{"FE_IF_CAP_DSP_C", NULL, "VBC_CAPTURE_DSP"},

	{"VBC_CAPTURE_DSP", "CAPTURE_AD1_CODEC", "BE_IF_VBC_AD1_CODEC"},
	{"FE_IF_CAP_DSP_C", NULL, "VBC_CAPTURE_DSP"},

	{"VBC_CAPTURE_DSP", "CAPTURE_AD1_BT", "BE_IF_VBC_AD1_BT"},
	{"FE_IF_CAP_DSP_C", NULL, "VBC_CAPTURE_DSP"},

	{"VBC_CAPTURE_DSP", "CAPTURE_AD0_AD1_CODEC", "BE_IF_VBC_AD0_AD1_CODEC"},
	{"FE_IF_CAP_DSP_C", NULL, "VBC_CAPTURE_DSP"},

	{"VBC_CAPTURE_DSP", "CAPTURE_BLE_IN", "BE_IF_VBC_BLE_IN"},
	{"FE_IF_CAP_DSP_C", NULL, "VBC_CAPTURE_DSP"},

	{"VBC_CAPTURE_DSP", "CAPTURE_USB_C", "BE_IF_USB_OFFLOAD_C"},
	{"FE_IF_CAP_DSP_C", NULL, "VBC_CAPTURE_DSP"},

	{"VBC_CAPTURE_DSP", "CAPTURE_AD2_AD4_NONE_CODEC", "BE_IF_VBC_AD2_AD4_NONE_CODEC"},
	{"FE_IF_CAP_DSP_C", NULL, "VBC_CAPTURE_DSP"},

	/* FAST Playback */
	{"VBC_DA0_CODEC", "FAST_DA0_CODEC", "FE_IF_FAST_P"},
	{"BE_IF_VBC_DA0_CODEC", NULL, "VBC_DA0_CODEC"},

	{"VBC_DA0_NONE_CODEC", "FAST_DA0_NONE_CODEC", "FE_IF_FAST_P"},
	{"BE_IF_VBC_DA0_NONE_CODEC", NULL, "VBC_DA0_NONE_CODEC"},

	{"VBC_DA1_CODEC", "FAST_DA1_CODEC", "FE_IF_FAST_P"},
	{"BE_IF_VBC_DA1_CODEC", NULL, "VBC_DA1_CODEC"},

	{"VBC_DA1_BT", "FAST_DA1_BT", "FE_IF_FAST_P"},
	{"BE_IF_VBC_DA1_BT", NULL, "VBC_DA1_BT"},

	{"A2DP_OFFLOAD", "FAST_A2DP_OFFLOAD", "FE_IF_FAST_P"},
	{"BE_IF_VBC_A2DP_OFFLOAD", NULL, "A2DP_OFFLOAD"},

	{"BLE_BROADCAST", "FAST_BLE_BROADCAST", "FE_IF_FAST_P"},
	{"BE_IF_VBC_BLE_BROADCAST", NULL, "BLE_BROADCAST"},

	{"USB_OFFLOAD", "FAST_USB_P", "FE_IF_FAST_P"},
	{"BE_IF_USB_OFFLOAD_P", NULL, "USB_OFFLOAD"},

	/* OFFLOAD Playback */
	{"VBC_DA0_CODEC", "OFFLOAD_DA0_CODEC", "FE_IF_OFFLOAD_P"},
	{"BE_IF_VBC_DA0_CODEC", NULL, "VBC_DA0_CODEC"},

	{"VBC_DA0_NONE_CODEC", "OFFLOAD_DA0_NONE_CODEC", "FE_IF_OFFLOAD_P"},
	{"BE_IF_VBC_DA0_NONE_CODEC", NULL, "VBC_DA0_NONE_CODEC"},

	{"VBC_DA1_CODEC", "OFFLOAD_DA1_CODEC", "FE_IF_OFFLOAD_P"},
	{"BE_IF_VBC_DA1_CODEC", NULL, "VBC_DA1_CODEC"},

	{"A2DP_OFFLOAD", "OFFLOAD_A2DP_OFFLOAD", "FE_IF_OFFLOAD_P"},
	{"BE_IF_VBC_A2DP_OFFLOAD", NULL, "A2DP_OFFLOAD"},

	{"BLE_BROADCAST", "OFFLOAD_BLE_BROADCAST", "FE_IF_OFFLOAD_P"},
	{"BE_IF_VBC_BLE_BROADCAST", NULL, "BLE_BROADCAST"},

	{"USB_OFFLOAD", "OFFLOAD_USB_P", "FE_IF_OFFLOAD_P"},
	{"BE_IF_USB_OFFLOAD_P", NULL, "USB_OFFLOAD"},

	/* VOICE Downlink & Uplink */
	{"VBC_DA0_CODEC", "VOICE_DA0_CODEC", "FE_IF_VOICE_P"},
	{"BE_IF_VBC_DA0_CODEC", NULL, "VBC_DA0_CODEC"},

	{"VBC_DA0_NONE_CODEC", "VOICE_DA0_NONE_CODEC", "FE_IF_VOICE_P"},
	{"BE_IF_VBC_DA0_NONE_CODEC", NULL, "VBC_DA0_NONE_CODEC"},

	{"VBC_DA1_CODEC", "VOICE_DA1_CODEC", "FE_IF_VOICE_P"},
	{"BE_IF_VBC_DA1_CODEC", NULL, "VBC_DA1_CODEC"},

	{"VBC_DA1_BT", "VOICE_DA1_BT", "FE_IF_VOICE_P"},
	{"BE_IF_VBC_DA1_BT", NULL, "VBC_DA1_BT"},

	{"A2DP_OFFLOAD", "VOICE_A2DP_OFFLOAD", "FE_IF_VOICE_P"},
	{"BE_IF_VBC_A2DP_OFFLOAD", NULL, "A2DP_OFFLOAD"},

	{"BLE_BROADCAST", "VOICE_BLE_BROADCAST", "FE_IF_VOICE_P"},
	{"BE_IF_VBC_BLE_BROADCAST", NULL, "BLE_BROADCAST"},

	{"USB_OFFLOAD", "VOICE_USB_P", "FE_IF_VOICE_P"},
	{"BE_IF_USB_OFFLOAD_P", NULL, "USB_OFFLOAD"},

	{"VOICE", "VOICE_AD0_CODEC", "BE_IF_VBC_AD0_CODEC"},
	{"FE_IF_VOICE_C", NULL, "VOICE"},

	{"VOICE", "VOICE_AD0_NONE_CODEC", "BE_IF_VBC_AD0_NONE_CODEC"},
	{"FE_IF_VOICE_C", NULL, "VOICE"},

	{"VOICE", "VOICE_AD1_CODEC", "BE_IF_VBC_AD1_CODEC"},
	{"FE_IF_VOICE_C", NULL, "VOICE"},

	{"VOICE", "VOICE_AD1_BT", "BE_IF_VBC_AD1_BT"},
	{"FE_IF_VOICE_C", NULL, "VOICE"},

	{"VOICE", "VOICE_AD4_NONE_CODEC", "BE_IF_VBC_AD4_NONE_CODEC"},
	{"FE_IF_VOICE_C", NULL, "VOICE"},

	{"VOICE", "VOICE_AD5_NONE_CODEC", "BE_IF_VBC_AD5_NONE_CODEC"},
	{"FE_IF_VOICE_C", NULL, "VOICE"},

	{"VOICE", "VOICE_AD0_AD1_CODEC", "BE_IF_VBC_AD0_AD1_CODEC"},
	{"FE_IF_VOICE_C", NULL, "VOICE"},

	{"VOICE", "VOICE_BLE_IN", "BE_IF_VBC_BLE_IN"},
	{"FE_IF_VOICE_C", NULL, "VOICE"},

	{"VOICE", "VOICE_USB_C", "BE_IF_USB_OFFLOAD_C"},
	{"FE_IF_VOICE_C", NULL, "VOICE"},

	{"VOICE", "VOICE_AD2_AD4_NONE_CODEC", "BE_IF_VBC_AD2_AD4_NONE_CODEC"},
	{"FE_IF_VOICE_C", NULL, "VOICE"},

	/* VOIP Downlink & Uplink */
	{"VBC_DA0_CODEC", "VOIP_DA0_CODEC", "FE_IF_VOIP_P"},
	{"BE_IF_VBC_DA0_CODEC", NULL, "VBC_DA0_CODEC"},

	{"VBC_DA0_NONE_CODEC", "VOIP_DA0_NONE_CODEC", "FE_IF_VOIP_P"},
	{"BE_IF_VBC_DA0_NONE_CODEC", NULL, "VBC_DA0_NONE_CODEC"},

	{"VBC_DA1_CODEC", "VOIP_DA1_CODEC", "FE_IF_VOIP_P"},
	{"BE_IF_VBC_DA1_CODEC", NULL, "VBC_DA1_CODEC"},

	{"VBC_DA1_BT", "VOIP_DA1_BT", "FE_IF_VOIP_P"},
	{"BE_IF_VBC_DA1_BT", NULL, "VBC_DA1_BT"},

	{"A2DP_OFFLOAD", "VOIP_A2DP_OFFLOAD", "FE_IF_VOIP_P"},
	{"BE_IF_VBC_A2DP_OFFLOAD", NULL, "A2DP_OFFLOAD"},

	{"BLE_BROADCAST", "VOIP_BLE_BROADCAST", "FE_IF_VOIP_P"},
	{"BE_IF_VBC_BLE_BROADCAST", NULL, "BLE_BROADCAST"},

	{"USB_OFFLOAD", "VOIP_USB_P", "FE_IF_VOIP_P"},
	{"BE_IF_USB_OFFLOAD_P", NULL, "USB_OFFLOAD"},

	{"VOIP", "VOIP_AD0_CODEC", "BE_IF_VBC_AD0_CODEC"},
	{"FE_IF_VOIP_C", NULL, "VOIP"},

	{"VOIP", "VOIP_AD0_NONE_CODEC", "BE_IF_VBC_AD0_NONE_CODEC"},
	{"FE_IF_VOIP_C", NULL, "VOIP"},

	{"VOIP", "VOIP_AD1_CODEC", "BE_IF_VBC_AD1_CODEC"},
	{"FE_IF_VOIP_C", NULL, "VOIP"},

	{"VOIP", "VOIP_AD1_BT", "BE_IF_VBC_AD1_BT"},
	{"FE_IF_VOIP_C", NULL, "VOIP"},

	{"VOIP", "VOIP_AD4_NONE_CODEC", "BE_IF_VBC_AD4_NONE_CODEC"},
	{"FE_IF_VOIP_C", NULL, "VOIP"},

	{"VOIP", "VOIP_AD5_NONE_CODEC", "BE_IF_VBC_AD5_NONE_CODEC"},
	{"FE_IF_VOIP_C", NULL, "VOIP"},

	{"VOIP", "VOIP_AD0_AD1_CODEC", "BE_IF_VBC_AD0_AD1_CODEC"},
	{"FE_IF_VOIP_C", NULL, "VOIP"},

	{"VOIP", "VOIP_BLE_IN", "BE_IF_VBC_BLE_IN"},
	{"FE_IF_VOIP_C", NULL, "VOIP"},

	{"VOIP", "VOIP_USB_C", "BE_IF_USB_OFFLOAD_C"},
	{"FE_IF_VOIP_C", NULL, "VOIP"},

	{"VOIP", "VOIP_AD2_AD4_NONE_CODEC", "BE_IF_VBC_AD2_AD4_NONE_CODEC"},
	{"FE_IF_VOIP_C", NULL, "VOIP"},

	/* FM Playback */
	{"VBC_DA0_CODEC", "FM_DSP_DA0_CODEC", "FE_IF_FM_P"},
	{"BE_IF_VBC_DA0_CODEC", NULL, "VBC_DA0_CODEC"},

	{"VBC_DA0_NONE_CODEC", "FM_DSP_DA0_NONE_CODEC", "FE_IF_FM_P"},
	{"BE_IF_VBC_DA0_NONE_CODEC", NULL, "VBC_DA0_NONE_CODEC"},

	{"VBC_DA0_NONE_CODEC", "FM_DSP_DA0_NONE_CODEC", "FE_IF_FM_P"},
	{"BE_IF_VBC_DA0_NONE_CODEC", NULL, "VBC_DA0_NONE_CODEC"},

	{"VBC_DA1_CODEC", "FM_DSP_DA1_CODEC", "FE_IF_FM_P"},
	{"BE_IF_VBC_DA1_CODEC", NULL, "VBC_DA1_CODEC"},

	{"VBC_FM_DA0_CODEC", "FM_DA0_CODEC", "FE_IF_FM_P"},
	{"BE_IF_VBC_FM_DA0_CODEC", NULL, "VBC_FM_DA0_CODEC"},

	{"VBC_FM_DA0_NONE_CODEC", "FM_DA0_NONE_CODEC", "FE_IF_FM_P"},
	{"BE_IF_VBC_FM_DA0_NONE_CODEC", NULL, "VBC_FM_DA0_NONE_CODEC"},

	{"VBC_FM_DA1_CODEC", "FM_DA1_CODEC", "FE_IF_FM_P"},
	{"BE_IF_VBC_FM_DA1_CODEC", NULL, "VBC_FM_DA1_CODEC"},

	{"VBC_FM_DA1_NONE_CODEC", "FM_DA1_NONE_CODEC", "FE_IF_FM_P"},
	{"BE_IF_VBC_FM_DA1_NONE_CODEC", NULL, "VBC_FM_DA1_NONE_CODEC"},

	{"USB_OFFLOAD", "FM_DSP_USB_P", "FE_IF_FM_P"},
	{"BE_IF_USB_OFFLOAD_P", NULL, "USB_OFFLOAD"},

	/* VOICE Capture */
	{"DSP_VOICE_CAP", "VOICE_CAP", "BE_IF_VOICE_CAP"},
	{"FE_IF_VOICE_CAP_C", NULL, "DSP_VOICE_CAP"},

	/* LOOPBACK Playback & Capture */
	{"VBC_DA0_CODEC", "LOOP_DA0_CODEC", "FE_IF_LOOP_P"},
	{"BE_IF_VBC_DA0_CODEC", NULL, "VBC_DA0_CODEC"},

	{"VBC_DA0_NONE_CODEC", "LOOP_DA0_NONE_CODEC", "FE_IF_LOOP_P"},
	{"BE_IF_VBC_DA0_NONE_CODEC", NULL, "VBC_DA0_NONE_CODEC"},

	{"VBC_DA1_CODEC", "LOOP_DA1_CODEC", "FE_IF_LOOP_P"},
	{"BE_IF_VBC_DA1_CODEC", NULL, "VBC_DA1_CODEC"},

	{"A2DP_OFFLOAD", "LOOP_A2DP_OFFLOAD", "FE_IF_LOOP_P"},
	{"BE_IF_VBC_A2DP_OFFLOAD", NULL, "A2DP_OFFLOAD"},

	{"BLE_BROADCAST", "LOOP_BLE_BROADCAST", "FE_IF_LOOP_P"},
	{"BE_IF_VBC_BLE_BROADCAST", NULL, "BLE_BROADCAST"},

	{"LOOP", "LOOP_AD0_CODEC", "BE_IF_VBC_AD0_CODEC"},
	{"FE_IF_LOOP_C", NULL, "LOOP"},

	{"LOOP", "LOOP_AD0_NONE_CODEC", "BE_IF_VBC_AD0_NONE_CODEC"},
	{"FE_IF_LOOP_C", NULL, "LOOP"},

	{"LOOP", "LOOP_AD1_CODEC", "BE_IF_VBC_AD1_CODEC"},
	{"FE_IF_LOOP_C", NULL, "LOOP"},

	{"LOOP", "LOOP_AD0_AD1_CODEC", "BE_IF_VBC_AD0_AD1_CODEC"},
	{"FE_IF_LOOP_C", NULL, "LOOP"},

	{"LOOP", "LOOP_BLE_IN", "BE_IF_VBC_BLE_IN"},
	{"FE_IF_LOOP_C", NULL, "LOOP"},

	{"LOOP", "LOOP_AD2_AD4_NONE_CODEC", "BE_IF_VBC_AD2_AD4_NONE_CODEC"},
	{"FE_IF_LOOP_C", NULL, "LOOP"},

	/* FM Capture */
	{"VBC_FM_CAPTURE", "FM_CAP_AD3_NONE_CODEC", "BE_IF_VBC_AD3_FM_NONE_CODEC"},
	{"FE_IF_FM_CAP_DSP_C", NULL, "VBC_FM_CAPTURE"},

	/* VBC DUMP */
	{"VBC_DUMP", "DUMP_AD4_NONE_CODEC", "BE_IF_VBC_AD4_NONE_CODEC"},
	{"FE_IF_DUMP_C", NULL, "VBC_DUMP"},

	{"VBC_DUMP", "DUMP_AD5_NONE_CODEC", "BE_IF_VBC_AD5_NONE_CODEC"},
	{"FE_IF_DUMP_C", NULL, "VBC_DUMP"},

	/* VOICE Playback(callscreen) */
	{"DSP_VOICE_PLAY", "VOICE_PLAY", "FE_IF_VOICE_PCM_P"},
	{"BE_IF_VOICE_PLAY", NULL, "DSP_VOICE_PLAY"},

	/* HIFI Playback from DA3 */
	{"VBC_HIFI_DA3_CODEC", "HIFI_FAST_DA3_CODEC", "FE_IF_HIFI_FAST_P"},
	{"BE_IF_VBC_DA3_HIFI_CODEC", NULL, "VBC_HIFI_DA3_CODEC"},

	{"VBC_HIFI_NONE_CODEC", "HIFI_FAST_NONE_CODEC", "FE_IF_HIFI_FAST_P"},
	{"BE_IF_VBC_DA3_HIFI_NONE_CODEC", NULL, "VBC_HIFI_NONE_CODEC"},

	/* MM Playback */
	{"VBC_DA0_CODEC", "MM_DA0_CODEC", "FE_IF_MM_P"},
	{"BE_IF_VBC_DA0_CODEC", NULL, "VBC_DA0_CODEC"},

	{"VBC_DA0_NONE_CODEC", "MM_DA0_NONE_CODEC", "FE_IF_MM_P"},
	{"BE_IF_VBC_DA0_NONE_CODEC", NULL, "VBC_DA0_NONE_CODEC"},

	{"VBC_DA1_CODEC", "MM_DA1_CODEC", "FE_IF_MM_P"},
	{"BE_IF_VBC_DA1_CODEC", NULL, "VBC_DA1_CODEC"},

	{"VBC_DA1_BT", "MM_DA1_BT", "FE_IF_MM_P"},
	{"BE_IF_VBC_DA1_BT", NULL, "VBC_DA1_BT"},

	{"A2DP_OFFLOAD", "MM_A2DP_OFFLOAD", "FE_IF_MM_P"},
	{"BE_IF_VBC_A2DP_OFFLOAD", NULL, "A2DP_OFFLOAD"},

	{"BLE_BROADCAST", "MM_BLE_BROADCAST", "FE_IF_MM_P"},
	{"BE_IF_VBC_BLE_BROADCAST", NULL, "BLE_BROADCAST"},

	{"USB_OFFLOAD", "MM_USB_P", "FE_IF_MM_P"},
	{"BE_IF_USB_OFFLOAD_P", NULL, "USB_OFFLOAD"},

	/* RECOGNITION Capture */
	{"RECOGNITION", "RECOGNITION_VAD", "BE_IF_RECOGNITION_VAD"},
	{"FE_IF_RECOGNITION_C", NULL, "RECOGNITION"},

	{"RECOGNITION", "RECOGNITION_INT", "BE_IF_RECOGNITION_INT"},
	{"FE_IF_RECOGNITION_C", NULL, "RECOGNITION"},

	/* VTS Virt Capture */
	{"VTS", "VTS_VIRT_AD0_CODEC", "BE_IF_VBC_AD0_CODEC"},
	{"FE_IF_VTS_VIRT_C", NULL, "VTS"},

	{"VTS", "VTS_VIRT_AD1_CODEC", "BE_IF_VBC_AD1_CODEC"},
	{"FE_IF_VTS_VIRT_C", NULL, "VTS"},

	{"VTS", "VTS_VIRT_AD0_AD1_CODEC", "BE_IF_VBC_AD0_AD1_CODEC"},
	{"FE_IF_VTS_VIRT_C", NULL, "VTS"},

	{"VTS", "VTS_VIRT_AD2_AD4_NONE_CODEC", "BE_IF_VBC_AD2_AD4_NONE_CODEC"},
	{"FE_IF_VTS_VIRT_C", NULL, "VTS"},

	{"VTS", "VTS_VIRT_VAD", "BE_IF_VTS_VAD"},
	{"FE_IF_VTS_VIRT_C", NULL, "VTS"},

	/* DPBF Playback */
	{"VBC_DA0_CODEC", "FAST_DPBF_DA0_CODEC", "FE_IF_FAST_DPBF_P"},
	{"BE_IF_VBC_DA0_CODEC", NULL, "VBC_DA0_CODEC"},

	{"VBC_DA1_CODEC", "FAST_DPBF_DA1_CODEC", "FE_IF_FAST_DPBF_P"},
	{"BE_IF_VBC_DA1_CODEC", NULL, "VBC_DA1_CODEC"},

	{"VBC_DA0_NONE_CODEC", "FAST_DPBF_DA0_NONE_CODEC", "FE_IF_FAST_DPBF_P"},
	{"BE_IF_VBC_DA0_NONE_CODEC", NULL, "VBC_DA0_NONE_CODEC"},

	{"VBC_DA1_BT", "FAST_DPBF_DA1_BT", "FE_IF_FAST_DPBF_P"},
	{"BE_IF_VBC_DA1_BT", NULL, "VBC_DA1_BT"},

	{"A2DP_OFFLOAD", "FAST_DPBF_A2DP_OFFLOAD", "FE_IF_FAST_DPBF_P"},
	{"BE_IF_VBC_A2DP_OFFLOAD", NULL, "A2DP_OFFLOAD"},

	{"BLE_BROADCAST", "FAST_DPBF_BLE_BROADCAST", "FE_IF_FAST_DPBF_P"},
	{"BE_IF_VBC_BLE_BROADCAST", NULL, "BLE_BROADCAST"},

	{"USB_OFFLOAD", "FAST_DPBF_USB_P", "FE_IF_FAST_DPBF_P"},
	{"BE_IF_USB_OFFLOAD_P", NULL, "USB_OFFLOAD"},

	/* DPBF Capture */
	{"VBC_CAPTURE_DPBF", "CAP_DPBF_AD0_CODEC", "BE_IF_VBC_AD0_CODEC"},
	{"FE_IF_CAPTURE_DPBF_C", NULL, "VBC_CAPTURE_DPBF"},

	{"VBC_CAPTURE_DPBF", "CAP_DPBF_AD0_NONE_CODEC", "BE_IF_VBC_AD0_NONE_CODEC"},
	{"FE_IF_CAPTURE_DPBF_C", NULL, "VBC_CAPTURE_DPBF"},

	{"VBC_CAPTURE_DPBF", "CAP_DPBF_AD1_CODEC", "BE_IF_VBC_AD1_CODEC"},
	{"FE_IF_CAPTURE_DPBF_C", NULL, "VBC_CAPTURE_DPBF"},

	{"VBC_CAPTURE_DPBF", "CAP_DPBF_AD1_BT", "BE_IF_VBC_AD1_BT"},
	{"FE_IF_CAPTURE_DPBF_C", NULL, "VBC_CAPTURE_DPBF"},

	{"VBC_CAPTURE_DPBF", "CAP_DPBF_AD0_AD1_CODEC", "BE_IF_VBC_AD0_AD1_CODEC"},
	{"FE_IF_CAPTURE_DPBF_C", NULL, "VBC_CAPTURE_DPBF"},

	{"VBC_CAPTURE_DPBF", "CAP_DPBF_USB_C", "BE_IF_USB_OFFLOAD_C"},
	{"FE_IF_CAPTURE_DPBF_C", NULL, "VBC_CAPTURE_DPBF"},

	{"VBC_CAPTURE_DPBF", "CAP_AD2_AD4_NONE_CODEC", "BE_IF_VBC_AD2_AD4_NONE_CODEC"},
	{"FE_IF_CAPTURE_DPBF_C", NULL, "VBC_CAPTURE_DPBF"},

	/* TDM Playback(*4) and TDM Capture(*1) */
	{"TDM0_PLAYBACK", "FE_TDM0_P", "FE_IF_TDM0_DSP_P"},
	{"BE_IF_TDM0_DSP_P", NULL, "TDM0_PLAYBACK"},

	{"TDM1_PLAYBACK", "FE_TDM1_P", "FE_IF_TDM1_DSP_P"},
	{"BE_IF_TDM1_DSP_P", NULL, "TDM1_PLAYBACK"},

	{"TDM2_PLAYBACK", "FE_TDM2_P", "FE_IF_TDM2_DSP_P"},
	{"BE_IF_TDM2_DSP_P", NULL, "TDM2_PLAYBACK"},

	{"TDM3_PLAYBACK", "FE_TDM3_P", "FE_IF_TDM3_DSP_P"},
	{"BE_IF_TDM3_DSP_P", NULL, "TDM3_PLAYBACK"},

	{"TDM_CAPTURE", "FE_TDM_C", "BE_IF_TDM_DSP_C"},
	{"FE_IF_TDM_DSP_C", NULL, "TDM_CAPTURE"},

	{"HDMI_CAPTURE", "FE_HDMI_C", "BE_IF_TDM_DSP_C"},
	{"FE_IF_HDMI_C", NULL, "HDMI_CAPTURE"},

	/* Ultrasonic sence */
	{"VBC_DA2_CODEC", "USS_DA2_CODEC", "FE_IF_USS_P"},
	{"BE_IF_VBC_DA2_CODEC", NULL, "VBC_DA2_CODEC"},

	{"VBC_DA2_NONE_CODEC", "USS_DA2_NONE_CODEC", "FE_IF_USS_P"},
	{"BE_IF_VBC_DA2_NONE_CODEC", NULL, "VBC_DA2_NONE_CODEC"},

	{"USS", "USS_AD0_CODEC", "BE_IF_VBC_AD0_CODEC"},
	{"FE_IF_USS_C", NULL, "USS"},

	{"USS", "USS_AD0_NONE_CODEC", "BE_IF_VBC_AD0_NONE_CODEC"},
	{"FE_IF_USS_C", NULL, "USS"},

	{"USS", "USS_AD0_AD1_CODEC", "BE_IF_VBC_AD0_AD1_CODEC"},
	{"FE_IF_USS_C", NULL, "USS"},

	{"USS", "USS_AD2_AD4_NONE_CODEC", "BE_IF_VBC_AD2_AD4_NONE_CODEC"},
	{"FE_IF_USS_C", NULL, "USS"},
};

/* do nothing here, let snd_soc_dapm_put_volsw work well */
unsigned int sprd_pcm_routing_read(struct snd_soc_component *component, unsigned int reg)
{
	return 0;
}

int sprd_pcm_routing_write(struct snd_soc_component *component,
				unsigned int reg, unsigned int val)
{
	return 0;
}

static const struct snd_soc_component_driver sprd_soc_routing_platform = {
	.dapm_routes = sprd_pcm_routing_intercon,
	.dapm_widgets = sprd_pcm_routing_widgets,
	.num_dapm_widgets = ARRAY_SIZE(sprd_pcm_routing_widgets),
	.num_dapm_routes = ARRAY_SIZE(sprd_pcm_routing_intercon),
	.read = sprd_pcm_routing_read,
	.write = sprd_pcm_routing_write,
};

static int sprd_platform_routing_probe(struct platform_device *pdev)
{
	mutex_init(&pcm_routing_mutex);
	memset(sprd_be_dai_info, 0, sizeof(sprd_be_dai_info));

	return snd_soc_register_component(&pdev->dev,
		&sprd_soc_routing_platform, NULL, 0);
}

static int sprd_platform_routing_remove(struct platform_device *pdev)
{
	snd_soc_unregister_component(&pdev->dev);

	return 0;
}

static const struct of_device_id sprd_pcm_routing_lark_of_match[] = {
	{.compatible = "unisoc,pcm-routing"},
	{},
};
MODULE_DEVICE_TABLE(of, sprd_pcm_routing_lark_of_match);

struct platform_driver sprd_pcm_routing_lark_driver = {
	.driver = {
		.name = "sprd-pcm-routing",
		.owner = THIS_MODULE,
		.of_match_table = sprd_pcm_routing_lark_of_match,
	},

	.probe = sprd_platform_routing_probe,
	.remove = sprd_platform_routing_remove,
};

MODULE_DESCRIPTION("ASoC PCM ROUTING");
MODULE_AUTHOR("Lei Ning <lei.ning@unisoc.com>");
MODULE_LICENSE("GPL");
MODULE_ALIAS("platform:pcm-routing");
