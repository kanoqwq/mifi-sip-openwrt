/* SPDX-License-Identifier: GPL-2.0-only*/
/*
 * audio/sprd/dai/lark/
 *
 * Front end cpu dai of sprd audio driver
 *
 * SPDX-FileCopyrightText: 2018 Unisoc (Shanghai) Technologies Co., Ltd
 *
 */

#ifndef __SPRD_BE_DAI_LARK_H
#define __SPRD_BE_DAI_LARK_H

#define BE_CMD_TIMEOUT			2000
#define BE_CMD_STARTUP			0x00000001
#define BE_CMD_SHUTDOWN			0x00000002
#define BE_CMD_HW_PARAMS		0x00000004
#define BE_CMD_HW_FREE			0x00000008
#define BE_CMD_TRIGGER			0x00000010
#define BE_CMD_SET_HW_INFO		0x00000020	/* used in k8 */
#define BE_CMD_GET_HW_INFO		0x00000040	/* used in k8 */
#define BE_CMD_USB_OFFLOAD_CTRL		0x00000080

#include "audio_module_kctr.h"
#include "sprd_audio_usb_offload.h"

enum {
	AUIDO_PCM_16_BIT,
	AUIDO_PCM_24_BIT,
	AUIDO_PCM_24_BIT_3LE,
	AUIDO_PCM_32_BIT,
};

enum {
	BE_STATUS_DA0_CODEC,
	BE_STATUS_DA0_NONE_CODEC,
	BE_STATUS_DA1_CODEC,
	BE_STATUS_USB_OFFLOAD_P,
	BE_STATUS_USB_OFFLOAD_C,
	BE_STATUS_MAX,
};

struct be_dai_priv {
	struct snd_soc_component *be_dai_component;
	struct mutex agcp_access_mutex;
	int agcp_access_aud_cnt;
	int agcp_access_enable;
	int agcp_access_a2dp_cnt;
	atomic_t be_status[BE_STATUS_MAX];
};

struct be_stream_info_t {
	int id;
	int stream;
};

struct be_pcm_info_t {
	u16 channel;
	u16 format;
	u32 samplerate;
	u16 period_size;
	u16 period_count;
};

struct be_dummy_hw_param_t {
	struct be_stream_info_t stream_info;
	struct be_pcm_info_t pcm_info;
};

struct vbc_da_hw_param_t {
	struct be_dummy_hw_param_t be_hw_param;
	struct vbc_mdg_params vbc_da_mutedg_param[4];
	struct vbc_dg_params vbc_dg_param;
	struct vbc_mixer_params vbc_da_mixer_param[2];
	struct vbc_da_out_sel_t vbc_da_path_mux_param;
	struct vbc_src_params vbc_da_src_param;
	struct vbc_mixdg_sel_params mixdg_to_path_sel;
	u32 lark_vbc_da_sr;
	struct hfvt_cfg_set_param lark_vbc_da_fifo_set_param;
	struct hfvt_ch_int_dma_en_t dma_int_sel_en;
	struct hfvt_tx_src_para_t hfvt_tx_src_param;
	u32 empty_watermark;
	struct aud_da_cfg aud_da_param;
	struct vbc_iis_cfg_params vbc_iis_cfg[VBC_IIS_MAX];
	struct vbc_iis_tx_cfg_params vbc_iis_tx_cfg[VBC_IIS_MAX];
	struct vbc_iis_rx_cfg_params vbc_iis_rx_cfg[VBC_IIS_MAX];
	struct vbc_iis_rtx_enable_params vbc_iis_rtx_enable_cfg[VBC_IIS_MAX];
	struct vbc_iis_tx_sel_params vbc_iis_tx_sel[VBC_IIS_MAX];
	struct vbc_iis_rx_sel_params vbc_iis_rx_sel[VBC_IIS_MAX];
};

struct vbc_ad_hw_param_t {
	struct be_dummy_hw_param_t be_hw_param;
	struct vbc_dg_params vbc_dg_param;
	struct vbc_ad_in_sel_t vbc_ad_path_mux_param;
	struct hfvt_rx_src_para_t hfvt_rx_src_param;
	u32 full_watermark;
	struct aud_ad_cfg aud_ad_param;
	u32 hfvt_ch_type;
};

struct bt_offload_hw_param_t {
	struct be_stream_info_t stream_info;
	struct be_pcm_info_t pcm_info;
	struct btenc_param_t btenc_para;
};

struct be_usb_hw_param_t {
	struct be_stream_info_t stream_info;
	struct be_pcm_info_t pcm_info;
	struct usb_offload_hw_param_t usb_params;
};

struct be_usb_disconnect_t {
	struct be_stream_info_t stream_info;
	int disconnect;
};

#endif
