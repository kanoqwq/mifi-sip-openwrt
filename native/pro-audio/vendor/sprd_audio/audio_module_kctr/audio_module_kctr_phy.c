// SPDX-License-Identifier: GPL-2.0-only
/*
 * Unisoc Audio Module Kctr driver
 *
 * Copyright (C) 2022 Unisoc, Inc.
 */

#include "sprd-asoc-debug.h"
#define pr_fmt(fmt) pr_sprd_fmt("Audio Module Kctr Phy") ""fmt

#include <linux/clk.h>
#include <linux/device.h>
#include <linux/firmware.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/pinctrl/consumer.h>
#include <linux/platform_device.h>
#include <linux/stat.h>
#include <linux/string.h>
#include <linux/sysfs.h>
#include <linux/slab.h>
#include <linux/workqueue.h>
#include <sound/soc.h>

#include "audio_module_kctr.h"

/* SND_KCTL_TYPE_FM_TYPE_SET */
int dsp_fm_type_set(int type)
{
	int ret;
	int fm_type = type;

	pr_info("%s: type = %d\n", __func__, fm_type);
	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_FM_TYPE_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, &fm_type,
		sizeof(int), AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_HFVT_RX_CH_TYPE_SET */
int dsp_ch_type_set(int type)
{
	int ret;
	int ch_type = type;

	pr_info("%s: type = %d\n", __func__, ch_type);
	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_HFVT_RX_CH_TYPE_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, &ch_type,
		sizeof(int), AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_PROC_IN_CHAN_SET */
int dsp_proc_in_ch_set(int value)
{
	int ret;
	int in_chan = value;

	pr_info("%s: in_chan = %d\n", __func__, in_chan);
	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_PROC_IN_CHAN_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, &in_chan,
		sizeof(int), AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_PROC_OUT_CHAN_SET */
int dsp_proc_out_ch_set(int value)
{
	int ret;
	int out_chan = value;

	pr_info("%s: out_chan = %d\n", __func__, out_chan);
	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_PROC_OUT_CHAN_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, &out_chan,
		sizeof(int), AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_CALL_MUTE */
int dsp_call_mute_set(int id, u16 mute)
{
	int ret;
	struct call_mute_para mute_p = { };

	mute_p.id = id;
	mute_p.mute = mute;

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_CALL_MUTE,
		-1, SND_VBC_DSP_IO_KCTL_SET, &mute_p,
		sizeof(struct call_mute_para), AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_VOICE_CAP_TYPE */
int dsp_vbc_voice_cap_type_set(int cap_type)
{
	int ret;
	int type = cap_type;

	sp_asoc_pr_info("%s cap_type = %d\n", __func__, cap_type);

	/* send audio cmd */
	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VOICE_CAP_TYPE, -1, SND_VBC_DSP_IO_KCTL_SET,
		&type, sizeof(int), AUDIO_SIPC_WAIT_FOREVER);

	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_VOICE_PLAY_TYPE */
int dsp_vbc_voice_play_type_set(int play_type)
{
	int ret;
	int type = play_type;

	sp_asoc_pr_info("%s play_type = %d\n", __func__, play_type);

	/* send audio cmd */
	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VOICE_PLAY_TYPE, -1, SND_VBC_DSP_IO_KCTL_SET,
		&type, sizeof(int), AUDIO_SIPC_WAIT_FOREVER);

	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_AUDIO_ZOOM_ST */
int dsp_audio_zoom_st_set(u32 value)
{
	int ret;
	u32 audio_zoom_st = value;

	pr_info("%s value = %d", __func__, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_AUDIO_ZOOM_ST,
		-1, SND_VBC_DSP_IO_KCTL_SET, &audio_zoom_st,
		sizeof(audio_zoom_st),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set audio_zoom_st, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_AUDIO_ZOOM_RATIO */
int dsp_audio_zoom_ratio_set(int ratio)
{
	int ret;
	int audio_zoom_ratio = ratio;

	pr_info("%s ratio = %d", __func__, ratio);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_AUDIO_ZOOM_RATIO,
		-1, SND_VBC_DSP_IO_KCTL_SET, &audio_zoom_ratio,
		sizeof(audio_zoom_ratio),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set audio_zoom_ratio, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_AUDIO_ZOOM_FOCUS */
int dsp_audio_zoom_focus_set(int type, int x, int y, int width, int height)
{
	int ret;
	struct audio_zoom_focus_t audio_zoom_focus;

	audio_zoom_focus.type = type;
	audio_zoom_focus.x = x;
	audio_zoom_focus.y = y;
	audio_zoom_focus.width = width;
	audio_zoom_focus.height = height;

	pr_info("%s type = %d, x = %d, y = %d, width = %d, height = %d",
		__func__, type, x, y, width, height);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_AUDIO_ZOOM_FOCUS,
		-1, SND_VBC_DSP_IO_KCTL_SET, &audio_zoom_focus,
		sizeof(audio_zoom_focus),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set audio_zoom_focus, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_AUDIO_ZOOM_FOCUS_ST */
int dsp_audio_zoom_focus_st_set(u32 value)
{
	int ret;
	u32 audio_zoom_focus_st = value;

	pr_info("%s value = %d", __func__, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_AUDIO_ZOOM_FOCUS_ST,
		-1, SND_VBC_DSP_IO_KCTL_SET, &audio_zoom_focus_st,
		sizeof(audio_zoom_focus_st),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set audio_zoom_focus_st, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_AUDIO_3D_CAP_ST */
int dsp_audio_3d_cap_st_set(u32 value)
{
	int ret;
	u32 audio_3d_cap_st = value;

	pr_info("%s value = %d", __func__, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_AUDIO_3D_CAP_ST,
		-1, SND_VBC_DSP_IO_KCTL_SET, &audio_3d_cap_st,
		sizeof(audio_3d_cap_st),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set audio_3d_cap_st, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_IVSENCE_FUNC */
int dsp_ivsence_func(int enable, int iv_adc_id)
{
	int ret;
	struct ivsense_smartpa_t ivs_smtpa = { };

	ivs_smtpa.enable = enable;
	ivs_smtpa.iv_adc_id = iv_adc_id;

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_IVSENCE_FUNC,
		-1, SND_VBC_DSP_IO_KCTL_SET,
		&ivs_smtpa, sizeof(struct ivsense_smartpa_t),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	pr_info("%s, %s, iv_adc_id: %d\n", __func__, enable ? "disable" : "enable", iv_adc_id);

	return 0;
}

/* SND_KCTL_TYPE_AUDIO_SMARTAMP_SPK */
int dsp_audio_smartamp_spk_set(int num)
{
	int ret;
	int audio_smartamp_spk = num;

	pr_info("%s num = %d", __func__, num);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_AUDIO_SMARTAMP_SPK,
		-1, SND_VBC_DSP_IO_KCTL_SET, &audio_smartamp_spk,
		sizeof(audio_smartamp_spk),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set audio_smartamp_spk, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_AUDIO_ISC_SMARTAMP_SWITCH */
int dsp_isc_smartamp_set(u32 value)
{
	int ret;
	u32 isc_smartamp_en = value;

	pr_info("%s value = %d", __func__, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_AUDIO_ISC_SMARTAMP_SWITCH,
		-1, SND_VBC_DSP_IO_KCTL_SET,
		&isc_smartamp_en, sizeof(isc_smartamp_en),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_LOOPBACK_TYPE */
int dsp_vbc_loopback_set(struct vbc_loopback_para *loopback)
{
	int ret;

	pr_info("%s loopback_type = %d, loopback_mode = %d\n",
		__func__, loopback->loopback_type, loopback->loop_mode);
	pr_info("voice_fmt =%d, amr_rate =%d\n",
		loopback->voice_fmt, loopback->amr_rate);
	/* send audio cmd */
	pr_debug("cmd=%d, parameter0=%d\n", SND_VBC_DSP_IO_KCTL_SET,
		SND_KCTL_TYPE_LOOPBACK_TYPE);
	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_LOOPBACK_TYPE,
		-1, SND_VBC_DSP_IO_KCTL_SET,
		loopback, sizeof(struct vbc_loopback_para),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_VBC_MUX_DA_SEL */
int dsp_audio_vbc_mux_da_set(u32 index, u32 mode)
{
	int ret;
	struct vbc_mux_sel_t mux_sel;

	mux_sel.index = index;
	mux_sel.mode = mode;
	pr_info("%s index = %d, mode = %d", __func__, index, mode);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VBC_MUX_DA_SEL,
		-1, SND_VBC_DSP_IO_KCTL_SET, &mux_sel,
		sizeof(struct vbc_mux_sel_t),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set vbc_mux_da, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_VBC_MUX_AD_SEL */
int dsp_audio_vbc_mux_ad_set(u32 index, u32 mode)
{
	int ret;
	struct vbc_mux_sel_t mux_sel;

	mux_sel.index = index;
	mux_sel.mode = mode;
	pr_info("%s index = %d, mode = %d", __func__, index, mode);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VBC_MUX_AD_SEL,
		-1, SND_VBC_DSP_IO_KCTL_SET, &mux_sel,
		sizeof(struct vbc_mux_sel_t),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set vbc_mux_ad, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_VBC_PLAYBACK_SEL */
int dsp_audio_vbc_playback_set(u32 select)
{
	int ret;
	u32 playback_sel;

	playback_sel = select;
	pr_info("%s select = %d", __func__, select);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VBC_PLAYBACK_SEL,
		-1, SND_VBC_DSP_IO_KCTL_SET, &playback_sel,
		sizeof(playback_sel),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set playback_sel, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_VBC_CAPTRUE_SEL */
int dsp_audio_vbc_capture_set(u32 select)
{
	int ret;
	u32 capture_sel;

	capture_sel = select;
	pr_info("%s select = %d", __func__, select);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VBC_CAPTRUE_SEL,
		-1, SND_VBC_DSP_IO_KCTL_SET, &capture_sel,
		sizeof(capture_sel),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set capture_sel, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_VBC_AP_ROUTE_SEL */
int dsp_audio_vbc_ap_route_set(u32 index, u32 mode)
{
	int ret;
	struct vbc_ap_route_sel_t route_sel;

	route_sel.index = index;
	route_sel.mode = mode;
	pr_info("%s index = %d, mode = %d", __func__, index, mode);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VBC_AP_ROUTE_SEL,
		-1, SND_VBC_DSP_IO_KCTL_SET, &route_sel,
		sizeof(struct vbc_ap_route_sel_t),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set route_sel, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_MDG */
int dsp_audio_vbc_mdg_enable_set(u32 index, u32 enable, u32 mdg_step)
{
	int ret;
	struct vbc_mdg_params vbc_mdg_set;

	vbc_mdg_set.mdg_id = index;
	vbc_mdg_set.vbc_mdg_ctrl.mdg_step = mdg_step;
	vbc_mdg_set.vbc_mdg_ctrl.mdg_ctl = enable;
	vbc_mdg_set.vbc_mdg_ctrl.mdg_en_r = 1;
	vbc_mdg_set.vbc_mdg_ctrl.mdg_en_l = 1;

	pr_info("%s index = %d, mdg_ctl = %d, mdg_step = %d", __func__, index, enable, mdg_step);
	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_MDG,
		-1, SND_VBC_DSP_IO_KCTL_SET, &vbc_mdg_set,
		sizeof(struct vbc_mdg_params),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set vbc_mdg_enable, ret %d\n", ret);
	return ret;
}
EXPORT_SYMBOL(dsp_audio_vbc_mdg_enable_set);

/* SND_KCTL_TYPE_VBC_FM_MDG_STEP_SET */
int dsp_audio_vbc_fm_mdg_step_set(u32 index, u32 value)
{
	int ret;
	struct vbc_mdg_step_t vbc_mdg_step;

	vbc_mdg_step.mdg_id = index;
	vbc_mdg_step.mdg_step = value;

	pr_info("%s index = %d, value = %d", __func__, index, value);
	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VBC_FM_MDG_STEP_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, &vbc_mdg_step,
		sizeof(struct vbc_mdg_step_t),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set vbc_mdg_step, ret %d\n", ret);
	return ret;
}

/* SND_KCTL_TYPE_VBC_FM_MDG_ENABLE_SET */
int dsp_audio_vbc_fm_mdg_enable_set(u32 index, u32 enable)
{
	int ret;
	struct vbc_mdg_enable_t vbc_mdg_enable;

	vbc_mdg_enable.mdg_id = index;
	vbc_mdg_enable.mdg_en = enable;

	pr_info("%s index = %d, value = %d", __func__, index, enable);
	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VBC_FM_MDG_ENABLE_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, &vbc_mdg_enable,
		sizeof(struct vbc_mdg_enable_t),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set vbc_mdg_enable, ret %d\n", ret);
	return ret;
}

/* SND_KCTL_TYPE_SRC */
int dsp_audio_vbc_da_src_set(struct vbc_src_params *src_sel)
{
	int ret;

	pr_info("%s index = %d, mode = %d", __func__, src_sel->src_id, src_sel->src_mode);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_SRC,
		-1, SND_VBC_DSP_IO_KCTL_SET, src_sel,
		sizeof(struct vbc_src_params),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set da src, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_DG */
int dsp_vbc_dg_set(struct vbc_dg_params *vbc_dg)
{
	int ret;

	pr_info("%s, id= %d, dg_left=%d, dg_right=%d, dg_step=%d\n",
		__func__, vbc_dg->dg_id, vbc_dg->vbc_dg_ctrl.dg_left,
		vbc_dg->vbc_dg_ctrl.dg_right, vbc_dg->vbc_dg_ctrl.dg_step);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_DG,
		-1, SND_VBC_DSP_IO_KCTL_SET, vbc_dg,
		sizeof(struct vbc_dg_params),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set vbc_dg_params, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_MIXER */
int dsp_audio_vbc_mixer_set(struct vbc_mixer_params *mixer_sel)
{
	int ret;

	pr_info("%s index = %d, ops = %d", __func__,
		mixer_sel->mixer_id, mixer_sel->mixer_ops);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_MIXER,
		-1, SND_VBC_DSP_IO_KCTL_SET, mixer_sel,
		sizeof(struct vbc_mixer_params),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set mixer, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_MUX_ST */
int dsp_audio_mux_st_set(u16 mux_st)
{
	int ret;
	u16 vbc_mux_st = mux_st;

	pr_info("%s vbc_mux_st = %d", __func__, mux_st);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,	SND_KCTL_TYPE_MUX_ST, -1,
		SND_VBC_DSP_IO_KCTL_SET, &vbc_mux_st, sizeof(vbc_mux_st),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set vbc_mux_st, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_VBC_DA_OUT_SEL */
int dsp_audio_vbc_da_mtx_set(u32 vbc_da_id, u32 vbc_da_out_mtx)
{
	struct vbc_da_out_sel_t da_mtx_sel;
	int ret;

	da_mtx_sel.vbc_da_id = vbc_da_id;
	da_mtx_sel.vbc_da_out_mtx = vbc_da_out_mtx;

	pr_info("%s vbc_da_id = %d, vbc_da_out_mtx = %d", __func__,
		da_mtx_sel.vbc_da_id, da_mtx_sel.vbc_da_out_mtx);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_VBC_DA_OUT_SEL,
		-1, SND_VBC_DSP_IO_KCTL_SET, &da_mtx_sel,
		sizeof(struct vbc_da_out_sel_t),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set da mtx, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_VBC_AD_IN_SEL */
int dsp_audio_vbc_ad_mtx_set(u32 vbc_ad_id, u32 vbc_ad_in_mtx)
{
	struct vbc_ad_in_sel_t ad_mtx_sel;
	int ret;

	ad_mtx_sel.vbc_ad_id = vbc_ad_id;
	ad_mtx_sel.vbc_ad_in_mtx = vbc_ad_in_mtx;

	pr_info("%s vbc_ad_id = %d, vbc_ad_in_mtx = %d", __func__,
		ad_mtx_sel.vbc_ad_id, ad_mtx_sel.vbc_ad_in_mtx);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_VBC_AD_IN_SEL,
		-1, SND_VBC_DSP_IO_KCTL_SET, &ad_mtx_sel,
		sizeof(struct vbc_ad_in_sel_t),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set da mtx, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_VBC_DA_FS_SEL */
int dsp_audio_vbc_da_fs_set(u32 index, u32 value)
{
	int ret;
	struct vbc_fs_para_t da_fs_sel;

	da_fs_sel.da_id = index;
	da_fs_sel.fs_sel = value;
	pr_info("%s vbc_da_id = %d, fs_sel = %d", __func__, index, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_VBC_DA_FS_SEL,
		-1, SND_VBC_DSP_IO_KCTL_SET, &da_fs_sel,
		sizeof(struct vbc_fs_para_t),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set da fs, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_VOLUME */
int dsp_vbc_set_volume(u32 volume)
{
	int value;
	int ret;

	value = volume;
	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_VOLUME,
		value, SND_VBC_DSP_IO_KCTL_SET,
		&value, sizeof(value), AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_HFVT_DA_SRC_SET */
int dsp_audio_hfvt_tx_src_set(struct hfvt_tx_src_para_t *tx_src_sel)
{
	int ret;

	pr_info("%s tx_src_id = %d, tx_src_type = %d", __func__,
		tx_src_sel->tx_src_id, tx_src_sel->tx_src_type);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_HFVT_DA_SRC_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, tx_src_sel,
		sizeof(struct hfvt_tx_src_para_t),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set hfvt tx src, ret %d\n", ret);

	return ret;
}

int dsp_audio_hfvt_rx_src_set(struct hfvt_rx_src_para_t *rx_src_para)
{
	int ret;

	pr_info("%s vbc_ad_id = %d, rx_output_fifo = %d, rx_src_input_type = %d",
		__func__, rx_src_para->vbc_ad_id, rx_src_para->rx_output_fifo,
		rx_src_para->rx_src_input_type);
	pr_info("%s rx_src_output_type = %d, enable = %d",
		__func__, rx_src_para->rx_src_output_type, rx_src_para->en);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_HFVT_AD_SRC_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, rx_src_para,
		sizeof(struct hfvt_rx_src_para_t),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set hfvt rx src, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_VBC_IIS_CFG */
int dsp_vbc_iis_config_set(struct vbc_iis_cfg_params *vbc_iis_cfg)
{
	int ret;

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_VBC_IIS_CFG,
		-1, SND_VBC_DSP_IO_KCTL_SET, vbc_iis_cfg,
		sizeof(struct vbc_iis_cfg_params),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_VBC_IIS_TX_CFG */
int dsp_vbc_iis_tx_cfg_set(struct vbc_iis_tx_cfg_params *vbc_iis_tx_cfg)
{
	int ret;

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_VBC_IIS_TX_CFG,
		-1, SND_VBC_DSP_IO_KCTL_SET, vbc_iis_tx_cfg,
		sizeof(struct vbc_iis_tx_cfg_params),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_VBC_IIS_RX_CFG */
int dsp_vbc_iis_rx_cfg_set(struct vbc_iis_rx_cfg_params *vbc_iis_rx_cfg)
{
	int ret;

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_VBC_IIS_RX_CFG,
		-1, SND_VBC_DSP_IO_KCTL_SET, vbc_iis_rx_cfg,
		sizeof(struct vbc_iis_rx_cfg_params),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_VBC_IIS_TX_SEL */
int dsp_vbc_iis_tx_sel_set(struct vbc_iis_tx_sel_params *vbc_iis_tx_sel)
{
	int ret;

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_VBC_IIS_TX_SEL,
		-1, SND_VBC_DSP_IO_KCTL_SET, vbc_iis_tx_sel,
		sizeof(struct vbc_iis_tx_sel_params),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_VBC_IIS_RX_SEL */
int dsp_vbc_iis_rx_sel_set(struct vbc_iis_rx_sel_params *vbc_iis_rx_sel)
{
	int ret;

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_VBC_IIS_RX_SEL,
		-1, SND_VBC_DSP_IO_KCTL_SET, vbc_iis_rx_sel,
		sizeof(struct vbc_iis_rx_sel_params),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_VBC_IIS_SRC_SET */
int dsp_audio_vbc_iis_src_tx_mode_set(struct vbc_iis_src_tx_params *tx_src_para)
{
	int ret;

	pr_info("%s tx_src_id = %d, tx_src_type = %d", __func__,
		tx_src_para->id, tx_src_para->val);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_VBC_IIS_SRC_TX_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, tx_src_para,
		sizeof(struct vbc_iis_src_tx_params),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set vbc iis tx src, ret %d\n", ret);

	return ret;
}

int dsp_audio_vbc_iis_src_rx_mode_set(struct vbc_iis_src_rx_params *rx_src_para)
{
	int ret;

	pr_info("%s rx_src_id = %d, rx_src_type = %d", __func__,
		rx_src_para->id, rx_src_para->val);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_VBC_IIS_SRC_RX_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, rx_src_para,
		sizeof(struct vbc_iis_src_rx_params),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set vbc iis rx src, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_VOICE_VOLUME_RAMP_SET */
int dsp_voice_volume_ramp_set(u32 value)
{
	int ret;
	u32 voice_volume_ramp_value = value;

	pr_info("%s value = %d\n", __func__, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VOICE_VOLUME_RAMP_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, &voice_volume_ramp_value,
		sizeof(voice_volume_ramp_value),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set voice_volume_ramp_value, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_HP_CROSSTALK_EN */
int dsp_hp_crosstalk_en_set(u32 enable)
{
	int ret;
	u32 hp_crosstalk_enable = enable;

	pr_info("%s enable = %d", __func__, enable);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_HP_CROSSTALK_EN,
		-1, SND_VBC_DSP_IO_KCTL_SET, &hp_crosstalk_enable,
		sizeof(hp_crosstalk_enable),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set hp_crosstalk_enable, ret %d\n", ret);

	return ret;
}

/***********************************************************
 * cmd for SND_KCTL_TYPE_AUDIO_AEC_SET
 ***********************************************************/
int dsp_audio_aec_set(u32 value)
{
	int ret;
	u32 audio_aec_value = value;

	pr_info("%s value = %d", __func__, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_AUDIO_AEC_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, &audio_aec_value,
		sizeof(audio_aec_value),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set audio_aec_value, ret %d\n", ret);

	return ret;
}

/***********************************************************
 * cmd for SND_KCTL_TYPE_AUDIO_NS_SET
 ***********************************************************/
int dsp_audio_ns_set(u32 value)
{
	int ret;
	u32 audio_ns_value = value;

	pr_info("%s value = %d", __func__, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_AUDIO_NS_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, &audio_ns_value,
		sizeof(audio_ns_value),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set audio_ns_value, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_HP_CROSSTALK_GAIN */
int dsp_hp_crosstalk_gain(int value0, int value1)
{
	int ret;
	struct hp_crosstalk_gain_t hp_crosstalk_gain;

	hp_crosstalk_gain.gain0 = value0;
	hp_crosstalk_gain.gain1 = value1;
	pr_info("%s gain0 = %d, gain1 = %d", __func__, value0, value1);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_HP_CROSSTALK_GAIN,
		-1, SND_VBC_DSP_IO_KCTL_SET, &hp_crosstalk_gain,
		sizeof(hp_crosstalk_gain),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set hp_crosstalk_gain, ret %d\n", ret);

	return ret;
}

/* SND_KCTL_TYPE_AUDIO_VOICE_AI2_SET */
int dsp_vbc_audio_voice_ai2_set(u32 value)
{
	int ret;
	u32 audio_voice_ai2_value = value;

	pr_info("%s value = %d", __func__, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_AUDIO_VOICE_AI2_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET,
		&audio_voice_ai2_value, sizeof(audio_voice_ai2_value),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_AUD_DUMP_SEL */
int dsp_aud_dump_type_set(u32 value)
{
	int ret;
	u32 aud_dump_type = value;

	pr_info("%s value = %d", __func__, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_AUD_DUMP_SEL,
		-1, SND_VBC_DSP_IO_KCTL_SET,
		&aud_dump_type, sizeof(aud_dump_type),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/* SND_KCTL_TYPE_BYPASS_RECORD_EFFECT */
int dsp_bypass_record_effect(int value)
{
	int ret;
	int bypass = value;

	pr_info("%s value = %d", __func__, bypass);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL, SND_KCTL_TYPE_BYPASS_RECORD_EFFECT,
		-1, SND_VBC_DSP_IO_KCTL_SET,
		&bypass, sizeof(bypass),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set, ret: %d\n", __func__, ret);

	return 0;
}

/***********************************************************
 * cmd for SND_KCTL_TYPE_VOICE_VOLUME_UL_SET
 ***********************************************************/
int dsp_voice_volume_ul_set(u32 value)
{
	int ret;
	u32 voice_volume_ul_value = value;

	pr_info("%s value = %d\n", __func__, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VOICE_VOLUME_UL_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, &voice_volume_ul_value,
		sizeof(voice_volume_ul_value),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set voice_volume_ul_value, ret %d\n", ret);

	return ret;
}

/***********************************************************
 * cmd for SND_KCTL_TYPE_VOICE_VOLUME_DL_SET
 ***********************************************************/
int dsp_voice_volume_dl_set(u32 value)
{
	int ret;
	u32 voice_volume_dl_value = value;

	pr_info("%s value = %d\n", __func__, value);

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
		SND_KCTL_TYPE_VOICE_VOLUME_DL_SET,
		-1, SND_VBC_DSP_IO_KCTL_SET, &voice_volume_dl_value,
		sizeof(voice_volume_dl_value),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("Failed to set voice_volume_dl_value, ret %d\n", ret);

	return ret;
}
