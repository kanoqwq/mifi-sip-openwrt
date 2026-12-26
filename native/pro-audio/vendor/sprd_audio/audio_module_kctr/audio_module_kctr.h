/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * SPDX-FileCopyrightText: 2015 Spreadtrum Communications (Shanghai) Co., Ltd
 * SPDX-FileCopyrightText: 2016 Unisoc (Shanghai) Technologies Co., Ltd
 *
 */

#ifndef __AUDIO_MODULE_KCTR_H
#define __AUDIO_MODULE_KCTR_H

#include "audio-sipc.h"

#undef sp_asoc_pr_info
#define sp_asoc_pr_info pr_info

#define MAX_32_BIT		(0xffffffff)

/* cmds of sipc channel AMSG_CH_VBC_CTL */
#define SND_VBC_DSP_IO_KCTL_GET 8
#define SND_VBC_DSP_IO_KCTL_SET 9
#define SND_VBC_DSP_IO_SHAREMEM_GET 10
#define SND_VBC_DSP_IO_SHAREMEM_SET 11

#define AUDIO_QUALITY_PARAM_LEN   400

#define VBC_PROFILE_FIRMWARE_MAGIC_LEN 16
#define VBC_PROFILE_FIRMWARE_MAGIC_ID ("audio_profile")
#define VBC_PROFILE_CNT_MAX 0x0fffffff
#define AUD_FIRMWARE_PATHNAME_LEN_MAX 256

#define MAX_AQ_HEAD_SIZE   8
#define MAX_AQ_ENABLE_SIZE (MAX_AQ_HEAD_SIZE + 4)
#define MAX_AQ_LEVEL_SIZE  (MAX_AQ_HEAD_SIZE + 8)
#define MAX_AQ_PARAM_SIZE  (MAX_AQ_HEAD_SIZE + 4 + AUDIO_QUALITY_PARAM_LEN*4)
#define MAX_EFFECT_VOLUME_SIZE  (MAX_AQ_HEAD_SIZE + 52)

#define MAX_DOLBY_VOLUME    0xFFFF

#define AUDIO_TURNING_PATH_BASE "vbc_turning"
#define AUD_TURNING_PRO_CNTS (SND_VBC_PROFILE_MAX)
#define AUD_TURNING_MINOR_START (0)
#define MAX_VBC_DATA_SIZE (64 * 1024 * 1024)

enum HFVT_RX_CH_TYPE {
	CH01_CH23,
	CH10_CH23,
	CH23_CH01,
	CH32_CH01,
	CH_TYPE_MAX
};

enum {
	AP_CMD_REC_PROC = 0,
	AP_CMD_EFFECT_CTRL = 1,
	AP_CMD_DOLBY_CTRL = 2,
};

enum {
	AUDIO_QUALITY_PARAM_ENABLE = 0,
	AUDIO_QUALITY_PARAM_LEVEL = 1,
	AUDIO_QUALITY_PARAM_WHOLE = 2,
	AUDIO_SMARTPA_PARAM_WHOLE = 5,
	AUDIO_SMARTPA_PARAM_SET = 0xa,
	AUDIO_SMARTPA_PARAM_GET = 0xb,
};

/******** AUDIO QUALITY ********/
struct audio_quality_enable_t {
	int32_t type;
	int32_t fe_id;
	int32_t state;
};

struct audio_quality_level_t {
	int32_t type;
	int32_t fe_id;
	int32_t index;
	int32_t value;
};

struct audio_quality_param_t {
	int32_t type;
	int32_t fe_id;
	uint32_t length;
	uint32_t data[AUDIO_QUALITY_PARAM_LEN];
};

struct audio_quality_priv {
	struct audio_quality_enable_t enable;
	struct audio_quality_level_t level;
	struct audio_quality_param_t param;
	struct audio_quality_param_t param_acquire;
};

/* effect cmd */
enum {
	EFFECT_CMD_ADD,
	EFFECT_CMD_REMOVE,
	EFFECT_CMD_SET_PARAM,
	EFFECT_CMD_GET_PARAM,
	EFFECT_CMD_MAX,
};

/* effect type */
enum {
	EFFECT_TYPE_INPUT,
	EFFECT_TYPE_OUTPUT,
	EFFECT_TYPE_STREAM_PLAYBACK,
	EFFECT_TYPE_STREAM_RECORD,
	EFFECT_TYPE_MAX,
};

/* effect id */
enum {
	EFFECT_CVS_DOWNLINK_ID = 1,
	EFFECT_ID_CVS_RECD = 2,
	EFFECT_ID_PEQ = 3,
	EFFECT_ID_TREBLE_BASS = 4,
	EFFECT_ID_SURROUND = 5,
	EFFECT_ID_DRC = 6,
	EFFECT_ID_MUTE = 7,
	EFFECT_ID_VOLUME = 8,
	EFFECT_ID_BEEPER = 9,
	EFFECT_ID_CUT_OFF = 10,
	EFFECT_ID_BALANCE = 11,
	EFFECT_ID_OFFLOAD_VOLUME = 27,
	EFFECT_ID_SMARTPA = 35,
	EFFECT_ID_MAX,
};

struct effect_command_t {
	uint32_t effect_cmd;
	uint16_t effect_type;
	uint16_t effect_type_id;
	uint16_t effect_id;
	uint16_t effect_pos_type;
	uint32_t effect_pos_value;
	uint32_t effect_param_type;
	uint32_t length;
	uint32_t value[AUDIO_QUALITY_PARAM_LEN];
};

struct effect_command_smartpa_t {
	uint32_t effect_cmd;
	uint16_t effect_type;
	uint16_t effect_type_id;
	uint16_t effect_id;
	uint16_t effect_pos_type;
	uint32_t effect_pos_value;
	uint32_t effect_param_type;
	uint32_t length;
	char *value;
};

/******** DOLBY KCTRL ********/
/* dolby input type*/
enum DOLBY_INPUT_TYPE {
	AUDIO_INPUT_TYPE_DDP = 0,
	AUDIO_INPUT_TYPE_AAC,
	AUDIO_INPUT_TYPE_MAT,
	AUDIO_INPUT_TYPE_PCM,
	AUDIO_INPUT_TYPE_AC4,
	AUDIO_INPUT_TYPE_MLP,
	AUDIO_INPUT_TYPE_CNT_MAX,
};

/* dolby output type*/
enum DOLBY_OUTPUT_TYPE {
	AUDIO_OUTPUT_TYPE_DDP = 0,
	AUDIO_OUTPUT_TYPE_MAT,
	AUDIO_OUTPUT_TYPE_DD,
	AUDIO_OUTPUT_TYPE_DAP_SPEAKER,
	AUDIO_OUTPUT_TYPE_PCM_2_0,
	AUDIO_OUTPUT_TYPE_DDP_LEGACY,
	AUDIO_OUTPUT_TYPE_CNT_MAX,
};

/* digital output type*/
enum DIGITAL_OUTPUT_TYPE {
	DIGITAL_OUTPUT_TYPE_PCM = 0,
	DIGITAL_OUTPUT_TYPE_RAW,
	DIGITAL_OUTPUT_TYPE_CNT_MAX,
};

struct audio_dolby_priv {
	uint32_t input_type;
	uint32_t output_type;
	uint32_t volume;
	uint32_t digital_type;
};

enum DOLBY_KCTL_TYPE {
	SND_KCTRL_DOLBY_INPUT_TYPE = 0,
	SND_KCTRL_DOLBY_OUTPUT_TYPE,
	SND_KCTRL_DOLBY_VOLUME,
	SND_KCTRL_CNT_MAX,
};

/******** AUDIO PARAM ********/
/* define for SND_VBC_DSP_IO_KCTL_GET / SND_VBC_DSP_IO_KCTL_SET */
enum KCTL_TYPE {
	SND_KCTL_TYPE_REG = 0,
	SND_KCTL_TYPE_MDG,
	SND_KCTL_TYPE_SRC,
	SND_KCTL_TYPE_DG,
	SND_KCTL_TYPE_SMTHDG,
	SND_KCTL_TYPE_SMTHDG_STEP,
	SND_KCTL_TYPE_MIXERDG_MAIN,
	SND_KCTL_TYPE_MIXERDG_MIX,
	SND_KCTL_TYPE_MIXERDG_STEP,
	SND_KCTL_TYPE_MIXER,
	SND_KCTL_TYPE_MUX_ADC_SOURCE,
	SND_KCTL_TYPE_MUX_DAC_OUT,
	SND_KCTL_TYPE_MUX_ADC,
	SND_KCTL_TYPE_MUX_FM,
	SND_KCTL_TYPE_MUX_ST,
	SND_KCTL_TYPE_MUX_LOOP_DA0,
	SND_KCTL_TYPE_MUX_LOOP_DA1,
	SND_KCTL_TYPE_MUX_LOOP_DA0_DA1,
	SND_KCTL_TYPE_MUX_AUDRCD,
	SND_KCTL_TYPE_MUX_TDM_AUDRCD23,
	SND_KCTL_TYPE_MUX_AP01_DSP,
	SND_KCTL_TYPE_MUX_IIS_TX,
	SND_KCTL_TYPE_MUX_IIS_RX,
	SND_KCTL_TYPE_IIS_PORT_DO,
	SND_KCTL_TYPE_VOLUME,
	SND_KCTL_TYPE_ADDER,
	SND_KCTL_TYPE_LOOPBACK_TYPE,
	SND_KCTL_TYPE_DATAPATH,
	SND_KCTL_TYPE_CALL_MUTE,
	SND_KCTL_TYPE_IIS_TX_WIDTH_SEL,
	SND_KCTL_TYPE_IIS_TX_LRMOD_SEL,
	SND_KCTL_TYPE_IIS_RX_WIDTH_SEL,
	SND_KCTL_TYPE_IIS_RX_LRMOD_SEL,
	SND_KCTL_TYPE_VBC_IIS_MASTER_START,
	/* not send to dsp, dsp only use at startup */
	SND_KCTL_TYPE_SBCPARA_SET,
	SND_KCTL_TYPE_MAIN_MIC_PATH_FROM,
	SND_KCTL_TYPE_IVSENCE_FUNC,
	SND_KCTL_TYPE_EXT_INNER_IIS_MST_SEL,
	SND_KCTL_TYPE_VBC_IIS_MASTER_WIDTH_SET,
	SND_KCTL_TYPE_VOICE_MIX_UL,
	SND_KCTL_TYPE_FM_MUTE_EN,
	SND_KCTL_TYPE_FM_MUTE,
	SND_KCTL_TYPE_FM_MDG_STP,
	SND_KCTL_TYPE_AUX_MIC2_SEL,
	SND_KCTL_TYPE_SMARTAMP_IV_EXCHANGE,
	SND_KCTL_TYPE_HP_CROSSTALK_EN = 0x2D,
	SND_KCTL_TYPE_HP_CROSSTALK_GAIN = 0x2E,
	SND_KCTL_TYPE_CUST_DEV_SET = 0x32, /* sync with dsp */
	SND_KCTL_TYPE_SYS_DEV_SET,
	SND_KCTL_TYPE_CUST_VOL_SET,
	SND_KCTL_TYPE_AUDIO_ZOOM_ST,
	SND_KCTL_TYPE_AUDIO_ZOOM_RATIO,
	SND_KCTL_TYPE_AUDIO_ZOOM_FOCUS,
	SND_KCTL_TYPE_DSP_DAC0_LR_EXCHANGE,
	SND_KCTL_TYPE_AUDIO_ZOOM_FOCUS_ST = 0x39,
	SND_KCTL_TYPE_AUDIO_SMARTAMP_SPK,
	SND_KCTL_TYPE_DSP_AUD_HDR_SET = 0x3B,
	SND_KCTL_TYPE_AUDIO_3D_CAP_ST = 0x3C,
	SND_KCTL_TYPE_AUD_DUMP_SEL = 0x3D,
	SND_KCTL_TYPE_AUDIO_ISC_SMARTAMP_SWITCH = 0x3E,
	SND_KCTL_TYPE_BYPASS_RECORD_EFFECT = 0x3F,
	SND_KCTL_TYPE_USB_MCDT_PLAY_SET = 0x40,
	SND_KCTL_TYPE_USB_MCDT_CAP_SET,
	SND_KCTL_TYPE_USB_MCDT_OUT_DEVICE,
	SND_KCTL_TYPE_USB_MCDT_IN_DEVICE,
	SND_KCTL_TYPE_USB_MCDT_MOUDLE_EN,
	SND_KCTL_TYPE_CUR_OUT_DEVICE = 0x50,
	SND_KCTL_TYPE_VOICE_VOLUME_UL_SET = 0x55,
	SND_KCTL_TYPE_VOICE_VOLUME_DL_SET = 0x56,
	SND_KCTL_TYPE_AUDIO_AEC_SET = 0x61,
	SND_KCTL_TYPE_AUDIO_NS_SET,
	SND_KCTL_TYPE_VOICE_VOLUME_RAMP_SET,
	SND_KCTL_TYPE_VOICE_CAP_TYPE,
	SND_KCTL_TYPE_VOICE_PLAY_TYPE,
	SND_KCTL_TYPE_VBC_DA_IIS_SEL_SET,
	SND_KCTL_TYPE_VBC_AD_IIS_SEL_SET,
	SND_KCTL_TYPE_VBC_DA_WMK_SET,
	SND_KCTL_TYPE_VBC_AD_WMK_SET,
	SND_KCTL_TYPE_VBC_DAC1_BYPASS_EN,
	SND_KCTL_TYPE_VBC_FM_ENABLE,
	SND_KCTL_TYPE_DSP_AUD_DNS_SET = 0x70,
	SND_KCTL_TYPE_VBC_MUX_DA_SEL = 0x71,
	SND_KCTL_TYPE_VBC_MUX_AD_SEL,
	SND_KCTL_TYPE_VBC_PLAYBACK_SEL,
	SND_KCTL_TYPE_VBC_CAPTRUE_SEL,
	SND_KCTL_TYPE_VBC_AP_ROUTE_SEL,
	/* need sync with dsp */
	SND_KCTL_TYPE_VBC_DA_OUT_SEL,
	SND_KCTL_TYPE_VBC_AD_IN_SEL,
	SND_KCTL_TYPE_VBC_DA_FS_SEL,
	SND_KCTL_TYPE_HFVT_DA_SRC_SET,
	SND_KCTL_TYPE_HFVT_AD_SRC_SET,
	SND_KCTL_TYPE_VBC_FM_MDG_STEP_SET,
	SND_KCTL_TYPE_VBC_FM_MDG_ENABLE_SET,
	SND_KCTL_TYPE_VBC_IIS_SRC_TX_SET,
	SND_KCTL_TYPE_VBC_IIS_SRC_RX_SET,
	SND_KCTL_TYPE_AUDIO_VOICE_AI2_SET = 0x80,
	SND_KCTL_TYPE_VBC_IIS_CFG = 0x90,
	SND_KCTL_TYPE_VBC_IIS_TX_CFG,
	SND_KCTL_TYPE_VBC_IIS_RX_CFG,
	SND_KCTL_TYPE_VBC_IIS_TX_SEL,
	SND_KCTL_TYPE_VBC_IIS_RX_SEL,
	SND_KCTL_TYPE_FM_TYPE_SET,
	SND_KCTL_TYPE_HFVT_RX_CH_TYPE_SET,
	SND_KCTL_TYPE_PROC_IN_CHAN_SET,
	SND_KCTL_TYPE_PROC_OUT_CHAN_SET,
	SND_KCTL_TYPE_END,
};

/* header of the data */
struct vbc_fw_header {
	char magic[VBC_PROFILE_FIRMWARE_MAGIC_LEN];
	u32 num_mode;
	u32 len_mode;
};

struct vbc_profile {
	int now_mode[SND_VBC_PROFILE_MAX];
	int is_loading[SND_VBC_PROFILE_MAX];
	struct vbc_fw_header hdr[SND_VBC_PROFILE_MAX];
	void *data[SND_VBC_PROFILE_MAX];
};

/* SND_KCTL_TYPE_CALL_MUTE */
enum CALL_MUTE_ID {
	VBC_UL_MUTE,
	VBC_DL_MUTE,
	VBC_MUTE_MAX,
};

struct call_mute_para {
	enum CALL_MUTE_ID id;
	u32 mute;
};

/* audio zoom params */
struct audio_zoom_focus_t {
	int type;
	int x;
	int y;
	int width;
	int height;
};

struct audio_zoom_param_t {
	u32 zoom_st;
	u32 zoom_focus_st;
	int zoom_ratio;
	struct audio_zoom_focus_t zoom_focus;
};

/* vbc mux da/ad params */
struct vbc_mux_sel_t {
	u32 index;
	u32 mode;
};

struct ivsense_smartpa_t {
	int32_t enable;
	int32_t iv_adc_id;
};

/* SND_KCTL_TYPE_LOOPBACK_TYPE */
enum VBC_LOOPBACK_TYPE_E {
	VBC_LOOPBACK_ADDA,
	/*echo cancellation, noise cancellation etc*/
	VBC_LOOPBACK_AD_ULDL_DA_PROCESS,
	VBC_LOOPBACK_AD_UL_ENCODE_DECODE_DL_DA_PROCESS,
	VBC_LOOPBACK_TYPE_MAX,
};

struct vbc_loopback_para {
	enum VBC_LOOPBACK_TYPE_E loopback_type;
	int voice_fmt;
	int amr_rate;
	int loop_mode;
};

enum VBC_MUX_DA {
	VBC_MUX_DA0,
	VBC_MUX_DA1,
	VBC_MUX_DA2,
	VBC_MUX_DA3,
	VBC_MUX_DA_MAX,
};

enum VBC_MUX_AD {
	VBC_MUX_AD0,
	VBC_MUX_AD1,
	VBC_MUX_AD2,
	VBC_MUX_AD3,
	VBC_MUX_AD4,
	VBC_MUX_AD5,
	VBC_MUX_AD_MAX,
};

struct vbc_ap_route_sel_t {
	u32 index;
	u32 mode;
};

enum VBC_AP_ROUTE {
	VBC_AP01_ROUTE,
	VBC_AP23_ROUTE,
	VBC_AP_ROUTE_MAX,
};

enum SYS_IIS_E {
	SYS_IIS0,
	SYS_IIS1,
	SYS_IIS2,
	SYS_IIS3,
	SYS_IIS4,
	SYS_IIS5,
	SYS_IIS_MAX,
};

/* VBC DA MDG params*/
enum VBC_MDG_ID {
	VBC_DA0_MDG1,
	VBC_DA0_MDG2,
	VBC_DA0_MDG3,
	VBC_DA0_MDG4,
	VBC_DA1_MDG1,
	VBC_DA1_MDG2,
	VBC_DA1_MDG3,
	VBC_DA1_MDG4,
	VBC_ULTRASOUND_MDG,
	VBC_HIFI_MDG,
	VBC_AP01_MDG,
	VBC_AP23_MDG,
	VBC_FM_MDG,
	VBC_ST_MDG,
	VBC_MDG_MAX
};

struct vbc_mdg_ctrl_t {
	u32 mdg_step;
	u16 mdg_ctl;
	u16 mdg_en_r;
	u16 mdg_en_l;
};

struct vbc_mdg_params {
	enum VBC_MDG_ID mdg_id;
	struct vbc_mdg_ctrl_t vbc_mdg_ctrl;
};

struct vbc_mdg_step_t {
	enum VBC_MDG_ID mdg_id;
	u32 mdg_step;
};

struct vbc_mdg_enable_t {
	enum VBC_MDG_ID mdg_id;
	u32 mdg_en;
};

/* VBC SRC params */
enum VBC_SRC_ID {
	VBC_DA0_SRC,
	VBC_DA1_SRC,
	VBC_DA3_SRC,
	VBC_DA7_SRC,
	VBC_SRC_MAX
};

enum VBC_SRC_MODE {
	VBC_DA_48K_TO_96K,
	VBC_DA_48K_TO_192K,
	VBC_DA_96K_TO_192K,
	VBC_DA_SRC_DISABLE,
	VBC_DA_SRC_MAX
};

struct vbc_src_params {
	enum VBC_SRC_ID src_id;
	enum VBC_SRC_MODE src_mode;
};

/* VBC DG */
enum VBC_DG_ID {
	VBC_DA0_DG,
	VBC_DA1_DG,
	VBC_DA6_FM_DG,
	VBC_DA7_ST_DG,
	VBC_AD0_DG,
	VBC_AD1_DG,
	VBC_AD2_DG,
	VBC_AD3_DG,
	VBC_AD4_DG,
	VBC_AD5_DG,
	OFFLOAD_DG,
	VOICE_VOLUME_DG,
	VOICE_VOLUME_UL_DG,
	VOICE_VOLUME_DL_DG,
	VBC_DG_MAX
};

struct vbc_dg_ctrl_t {
	u32 dg_step;
	u32 dg_left;
	u32 dg_right;
	u32 dg_en;
};

struct vbc_dg_params {
	enum VBC_DG_ID dg_id;
	struct vbc_dg_ctrl_t vbc_dg_ctrl;
};

struct hifi_dg_params {
	u32 dg_left;
	u32 dg_right;
};

/* VBC MIXER */
enum VBC_MIXER_ID {
	VBC_DA0_MIXER0,
	VBC_DA0_MIXER1,
	VBC_DA1_MIXER0,
	VBC_DA1_MIXER1,
	VBC_FM_MIXER,
	VBC_ST_MIXER,
	VBC_MIXER_MAX
};

enum MIXER_OPS_TYPE {
	NOT_MIX,
	INTERCHANGE,
	HALF_ADD,
	HALF_SUB,
	DATA_INV,
	INTERCHANGE_INV,
	HALF_ADD_INV,
	HALF_SUB_INV,
	MIXER_OPS_TYPE_MAX
};

struct vbc_mixer_params {
	enum VBC_MIXER_ID mixer_id;
	enum MIXER_OPS_TYPE mixer_ops;
};

/* VBC MIXER DG */
enum VBC_MIXDG_ID {
	VBC_DA0_MIXDG0,
	VBC_DA0_MIXDG1,
	VBC_DA0_MIXDG2,
	VBC_DA0_MIXDG3,
	VBC_DA0_MIXDG4,
	VBC_DA1_MIXDG0,
	VBC_DA1_MIXDG1,
	VBC_DA1_MIXDG2,
	VBC_DA1_MIXDG3,
	VBC_DA1_MIXDG4,
	VBC_MIXDG_MAX
};

struct vbc_da_mixdg_params {
	enum VBC_MIXDG_ID mixdg_id;
	u16 da0_dg_gain_0;
	u16 da0_dg_gain_1;
	u16 da0_dg_gain_2;
	u16 da0_dg_gain_3;
	u16 da1_dg_gain_0;
	u16 da1_dg_gain_1;
	u16 da1_dg_gain_2;
	u16 da1_dg_gain_3;
	u16 ultrasound_dg_gain_0;
	u16 ultrasound_dg_gain_1;
	u16 ultrasound_dg_gain_2;
	u16 hifi_dg_gain_0;
	u16 hifi_dg_gain_1;
	u16 hifi_dg_gain_2;
	u16 ap01_dg_gain_0;
	u16 ap01_dg_gain_1;
	u16 ap01_dg_gain_2;
	u16 ap01_dg_gain_3;
	u16 ap23_dg_gain_0;
	u16 ap23_dg_gain_1;
	u16 ap23_dg_gain_2;
	u16 ap23_dg_gain_3;
	u16 fm_dg_gain_0;
	u16 fm_dg_gain_1;
	u16 fm_dg_gain_2;
	u16 fm_dg_gain_3;
	u16 st_dg_gain_0;
	u16 st_dg_gain_1;
	u32 da_mixerdg_step;
	//u32 da_gain_sel;         //def auto;
	//u32 da_mixerdg_soft_ctl_en;
	u32 da0_en;
	u32 da1_en;
	u32 ultrasound_en;
	u32 hifi_en;
	u32 ap01_en;
	u32 ap23_en;
	u32 fm_en;
	u32 st_en;
};

/* vbc mixdg sel */
struct vbc_mixdg_sel_params {
	u16 mix_to_other_path_en;
	u16 mix_to_other_path_sel;
	u16 mix_da_out_sel;
};

/* VBC DA OUT SEL */
enum VBC_DA_ID {
	VBC_DA0,
	VBC_DA1,
	VBC_DA2,
	VBC_DA3,
	VBC_DA4,
	VBC_DA5,
	VBC_DA6,
	VBC_DA7,
	VBC_DA_MAX,
};

enum VBC_DA_OUT_MTX {
	AUD_DA2,
	AUD_DA1_DA2,
	AUD_DA0_DA1,
	AUD_DA2_AND_IIS,
	AUD_DA1_DA2_AND_IIS,
	AUD_DA0_DA1_AND_IIS,
	TX_IIS0,
	TX_IIS1,
	TX_IIS2,
	TX_IIS3,
	MIXDG_VBC_DA0,
	MIXDG_VBC_DA0_AND_IIS,
	MIXDG_VBC_DA0_AND_AR,
	MIXDG_VBC_DA1,
	MIXDG_VBC_DA1_AND_IIS,
	MIXDG_VBC_DA1_AND_AR,
	DSP_AR01,
	DSP_AR23,
	VBC_OUT_MAX,
};

struct vbc_da_out_sel_t {
	enum VBC_DA_ID vbc_da_id;
	enum VBC_DA_OUT_MTX vbc_da_out_mtx;
};

/* VBC AD IN SEL */
enum VBC_AD_ID {
	VBC_AD0,
	VBC_AD1,
	VBC_AD2,
	VBC_AD3,
	VBC_AD4,
	VBC_AD5,
	VBC_AD6,
	VBC_AD7,
	VBC_AD8,
	VBC_AD9,
	VBC_AD_MAX,
};

enum VBC_AD_IN_MTX {
	RX_IIS0 = 0,
	RX_IIS1,
	RX_IIS2,
	RX_IIS3,
	PDM0,
	PDM1,
	AUD_AD0_AD1,
	AUD_AD2,
	DA0_LOOP,
	DA1_LOOP,
	FROM_VBC_AD0,
	FROM_VBC_AD1,
	FROM_VBC_AD2,
	FROM_VBC_AD3,
	FROM_VBC_AD4,
	FROM_VBC_AD5,
	VBC_IN_MAX,
};

struct vbc_ad_in_sel_t {
	enum VBC_AD_ID vbc_ad_id;
	enum VBC_AD_IN_MTX vbc_ad_in_mtx;
};

/* VBC DA FS */
enum VBC_DA_OUT_AUD_FS {
	AUD_FS_48K,
	AUD_FS_96K,
	AUD_FS_192K,
	AUD_FS_MAX,
};

struct vbc_fs_para_t {
	enum VBC_DA_ID da_id;
	enum VBC_DA_OUT_AUD_FS fs_sel;
};

/* HFVT DA SRC */
enum HFVT_TX_SRC_ID {
	TX_SRC0,
	TX_SRC1,
	TX_SRC_MAX,
};

enum HFVT_TX_SRC_TYPE {
	SRC_DISABLE,
	TX_44k_to_48k,
	TX_8k_to_48k,
	TX_16k_to_48k,
	TX_32k_to_48k,
	TX_SRC_TYPE_MAX,
};

struct hfvt_tx_src_para_t {
	enum HFVT_TX_SRC_ID tx_src_id;
	enum HFVT_TX_SRC_TYPE tx_src_type;
};

/* HFVT AD SRC */
enum HFVT_FIFO_CHAN {
	HFVT_RX01,
	HFVT_RX23,
	HFVT_RX45,
	HFVT_RX67,
	HFVT_RX89,
	HFVT_RXAB,
	HFVT_RXCD,
	HFVT_RXEF,
	HFVT_CH_MAX,
};

enum HFVT_RX_SRC_INPUT_TYPE {
	FROM_VBC_48K,
	FROM_VBC_96K,
	HFVT_RX_SRC_INPUT_MAX,
};

enum HFVT_RX_SRC_OUTPUT_TYPE {
	TO_HFVT_8K,
	TO_HFVT_16K,
	TO_HFVT_32K,
	TO_HFVT_44K,
	TO_HFVT_48K,
	TO_HFVT_96K,
	HFVT_RX_SRC_OUTPUT_MAX,
};

struct hfvt_rx_src_para_t {
	enum VBC_AD_ID vbc_ad_id;
	enum HFVT_FIFO_CHAN rx_output_fifo;
	enum HFVT_RX_SRC_INPUT_TYPE rx_src_input_type;
	enum HFVT_RX_SRC_OUTPUT_TYPE rx_src_output_type;
	u32 en;
};

/* HFVT CFG PARAMS */
enum HFVT_TX_CH_SR {
	HFVT_48K = 0,
	HFVT_96K,
	HFVT_192K,
	HFVT_TREAT_48K,
};

enum HFVT_DAT_FORMAT {
	DATA_L16_H16 = 0,
	DATA_L16,
	DATA_H16,
	DATA_L24,
	DATA_H24,
	DATA_32,
};

struct hfvt_cfg_set_param {
	enum HFVT_TX_CH_SR tx_sample_rate;
	enum HFVT_DAT_FORMAT data_format;
	u32 fifo_depth;
};

enum USE_DMA_OR_INT {
	USE_DMA,
	USE_INT,
};

struct hfvt_ch_int_dma_en_t {
	enum USE_DMA_OR_INT trans_type;
	u32 en;
};

/* AUD DA CFG */
enum AUD_FS_SEL {
	AUD_GET_FS_192K = 0,
	AUD_GET_FS_96K,
	AUD_GET_FS_48K = 3,
};

enum AUD_DAC_SR_MODE_SEL {
	NORMAL_MODE = 0,
	HIFI_MODE,
};

enum AUD_DAC_SEND_MODE {
	NORMAL_MODE0 = 0,
	NORMAL_MODE1,
	NORMAL_MODE2,
	HIFI_MODE3,
};

struct aud_da_cfg {
	enum AUD_FS_SEL aud_da_fs;
	enum AUD_DAC_SR_MODE_SEL aud_da_sr_mode;
	enum AUD_DAC_SEND_MODE aud_dac_send_mode;
};

/* AUD AD CFG */
enum AUD_ADC_SAMP {
	SAMP_NEG = 0,
	SAMP_POSE,
};

enum VBC_READ_TYPE {
	DATA_LEFT_READ = 0,
	DATA_RIGHT_READ,
	DATA_ALL_READ,
};

struct aud_ad_cfg {
	enum AUD_FS_SEL aud_ad_fs;
	enum AUD_ADC_SAMP aud_adc_samp_sel;
	enum VBC_READ_TYPE aud_path_sel;
};

/* VBC IIS CONFIG */
enum VBC_IIS_ID {
	VBC_IIS0,
	VBC_IIS1, /* VBC_IIS1 is used for BT/FM */
	VBC_IIS2,
	VBC_IIS3, /* VBC_IIS3 is used for BT workround */
	VBC_IIS_MAX,
};

/* param vbc_iis_cfg
 *
 * [31:23] reserved
 * [22:20] sample rate
 *     0: 8k, 1: 16k, 2: 32k, 3: 44.1k, 4: 48k, 6: 96k, 7: 192k
 * [19:18] slot length
 *     0: 16bit, 1: 24bit, 2: 24bit, 3: 32bit
 * [17:16] data width
 *     0: 16bit, 1: 20bit, 2: 24bit, 3: 32bit
 * [15:14] reserved
 * [13] iis/pcm mode
 *     0: iis mode(slot number = 2), 1: pcm mode(slot number = 1)
 * [12] master/slave mode
 *     0: master mode, 1: slave mode
 * [11:10] reserved
 * [9:4] slot width
 *     set to 0, user doesn't case
 * [3] sck in master mode
 *     0: pos edge active, 1: neg edge active
 *     slave mode dosen't care
 * [2] lrck in master mode
 *     0: pos edge active, 1: neg edge active
 *     slave mode doesn't case
 * [1] sck in slave mode
 *     0: pos edge active, 1: neg edge active
 *     master mode doesn't case
 * [0] lrck in slave mode
 *     0: pos edge active, 1: neg edge active
 *     master mode doesn't case
 */
struct vbc_iis_cfg_params {
	enum VBC_IIS_ID id;
	u32 vbc_iis_cfg;
};

/* param tx_cfg and rx_cfg
 *
 * [31:22] reserved
 * [21] src
 *     user doesn't case
 * [20] slot swap
 *     0: not swap, 1: swap
 * [19:17] reserved
 * [16:4] sample delay
 *     need to set according xml
 * [3:2] early mode
 *     need to set according xml
 * [1] lr align
 *     0: left align, 1: right align
 * [0] lsb mode
 *     0: msb, 1: lsb
 */
struct vbc_iis_tx_cfg_params {
	enum VBC_IIS_ID id;
	u32 tx_cfg;
};

struct vbc_iis_rx_cfg_params {
	enum VBC_IIS_ID id;
	u32 rx_cfg;
};

/* param rtx_enable_cfg
 *
 * [31:3] reserved
 * [2] tx enable
 *     0: disable tx, 1: enable tx
 * [1] rx enable
 *     0: disable tx, 1: enable tx
 * [0] lrck out enable
 *     0: doesn't out, 1: out
 *     only useful in iis master mode
 */
struct vbc_iis_rtx_enable_params {
	enum VBC_IIS_ID id;
	u32 rtx_enable_cfg;
};

enum VBC_IIS_TX_SEL {
	TX_CH01,
	TX_CH23,
	TX_CH45,
	TX_CH67,
	TX_CH_MAX,
};

struct vbc_iis_tx_sel_params {
	enum VBC_IIS_ID id;
	enum VBC_IIS_TX_SEL iis_tx_sel;
};

enum VBC_IIS_RX_SEL {
	RX_CH01,
	RX_CH23,
	RX_CH45,
	RX_CH67,
	RX_CH_MAX,
};

struct vbc_iis_rx_sel_params {
	enum VBC_IIS_ID id;
	enum VBC_IIS_RX_SEL iis_rx_sel;
};

/* VBC IIS SRC */
enum VBC_IIS_SRC_ID {
	VBC_IIS_SRC0,
	VBC_IIS_SRC1,
	VBC_IIS_SRC_MAX,
};

enum VBC_IIS_SRC_TX_MODE {
	VBC_IIS_SRC_TX_DISABLE,
	VBC_IIS_48K_TO_8K,
	VBC_IIS_48K_TO_16K,
	VBC_IIS_48K_TO_32K,
	VBC_IIS_48K_TO_44K,
	VBC_IIS_SRC_TX_MODE_MAX,
};

enum VBC_IIS_SRC_RX_MODE {
	VBC_IIS_SRC_RX_DISABLE,
	VBC_IIS_8K_TO_48K,
	VBC_IIS_16K_TO_48K,
	VBC_IIS_32K_TO_48K,
	VBC_IIS_44K_TO_48K,
	VBC_IIS_SRC_RX_MODE_MAX,
};

struct vbc_iis_src_tx_params {
	enum VBC_IIS_SRC_ID id;
	enum VBC_IIS_SRC_TX_MODE val;
};

struct vbc_iis_src_rx_params {
	enum VBC_IIS_SRC_ID id;
	enum VBC_IIS_SRC_RX_MODE val;
};

/* SND_KCTL_TYPE_HP_CROSSTALK_GAIN */
struct hp_crosstalk_gain_t {
	int gain0;
	int gain1;
};


enum BT_OFFLOAD_TYPE {
	TYPE_BT_ENC_SBC = 0x1f000000,
	TYPE_BT_ENC_AAC = 0x04000000,
	TYPE_BT_ENC_LC3 = 0x2b000000,
	TYPE_BT_ENC_MAX = 0xffffffff,
};

struct sbcenc_param_t {
	int32_t SBCENC_Mode;
	int32_t SBCENC_Blocks;
	int32_t SBCENC_SubBands;
	int32_t SBCENC_SamplingFreq;
	int32_t SBCENC_AllocMethod;
	int32_t SBCENC_min_Bitpool;
	int32_t SBCENC_max_Bitpool;
};

struct aacenc_param_t {
	int32_t AACENC_SamplingFreq;
	int32_t AACENC_numOfChan;
	int32_t AACENC_ENCODE_MODE;
	int32_t AACENC_output_format;
	int32_t AACENC_bEncodeMono;
};

#define MAX_LC3_PARAM_SIZE 256
struct lc3enc_param_t {
	uint8_t param[MAX_LC3_PARAM_SIZE];
};

struct btenc_param_t {
	uint32_t enc_format;
	union {
		struct aacenc_param_t aacenc_param;
		struct sbcenc_param_t sbcenc_param;
		struct lc3enc_param_t lc3enc_param;
	} enc_param;
};

/* audio params */
struct audio_module_priv {
	struct vbc_profile vbc_profile_setting;
	char firmware_path[AUD_FIRMWARE_PATHNAME_LEN_MAX];
	struct mutex load_mutex;
	struct call_mute_para vbc_call_mute[VBC_MUTE_MAX];
	u16 voice_capture_type;
	u16 voice_pcm_play_mode;
	struct audio_zoom_param_t zoom_param;
	u32 audio_3d_cap_st;
	int32_t is_use_ivs_smtpa;
	int audio_smartamp_spk;
	u32 isc_smartamp_en;
	struct vbc_loopback_para loopback;
	u16 vbc_mux_da[VBC_MUX_DA_MAX];
	u16 vbc_mux_ad[VBC_MUX_AD_MAX];
	u16 vbc_playback_sel;
	u16 vbc_capture_sel;
	u16 vbc_ap_route[VBC_AP_ROUTE_MAX];
	struct pinctrl *pctrl;
	u16 sys_iis_sel[SYS_IIS_MAX];
	struct vbc_mdg_params vbc_mdg[VBC_MDG_MAX];
	struct vbc_src_params vbc_src[VBC_SRC_MAX];
	struct vbc_dg_params vbc_dg[VBC_DG_MAX];
	struct vbc_mixer_params vbc_mixer[VBC_MIXER_MAX];
	u16 vbc_mux_st;
	struct vbc_da_out_sel_t vbc_da_out_sel[VBC_DA_MAX];
	struct vbc_ad_in_sel_t vbc_ad_in_sel[VBC_AD_MAX];
	u16 vbc_da_fs_sel[VBC_DA_MAX];
	u32 vbc_volume;
	struct hfvt_tx_src_para_t hfvt_tx_src_sel[TX_SRC_MAX];
	struct hfvt_rx_src_para_t hfvt_rx_src[VBC_AD_MAX];
	struct vbc_iis_cfg_params vbc_iis_cfg[VBC_IIS_MAX];
	struct vbc_iis_tx_cfg_params vbc_iis_tx_cfg[VBC_IIS_MAX];
	struct vbc_iis_rx_cfg_params vbc_iis_rx_cfg[VBC_IIS_MAX];
	struct vbc_iis_rtx_enable_params vbc_iis_rtx_enable_cfg[VBC_IIS_MAX];
	struct vbc_iis_tx_sel_params vbc_iis_tx_sel[VBC_IIS_MAX];
	struct vbc_iis_rx_sel_params vbc_iis_rx_sel[VBC_IIS_MAX];
	struct vbc_iis_src_tx_params vbc_iis_tx_src[VBC_IIS_SRC_MAX];
	struct vbc_iis_src_rx_params vbc_iis_rx_src[VBC_IIS_SRC_MAX];
	struct hifi_dg_params hifi_dg;
	u16 hdr_mode_enable;
	u16 dns_mode_enable;
	u32 voice_volume_ramp_set;
	u32 audio_aec_set;
	u32 audio_ns_set;
	u32 hp_3p_crosstalk_en;
	u32 hp_4p_crosstalk_en;
	struct hp_crosstalk_gain_t hp_3p_crosstalk_gain;
	struct hp_crosstalk_gain_t hp_4p_crosstalk_gain;
	u32 audio_voice_ai2_value;
	u32 aud_dump_type;
	int dsp_reboot_st;
	int bypass_record_effect;
	u32 voice_volume_ul_set;
	u32 voice_volume_dl_set;
	struct btenc_param_t btenc_para;
	u32 fm_type_sel;
	u32 vts_mic_type_sel;
	u32 proc_in_channels_num;
	u32 proc_out_channels_num;
	u32 ch_type_sel;
};

/******** EFFECT TEST ********/
struct audio_effect_setting_t {
	int32_t type;
	int32_t fe_id;
};

struct audio_effect_volume_t {
	int32_t left0;
	int32_t right0;
	int32_t left1;
	int32_t right1;
};

struct audio_effect_test_t {
	bool state;
	bool volume_state;
	struct audio_effect_setting_t setting;
	struct audio_effect_volume_t volume;
};

struct audio_effect_volume_param {
	int32_t SD0_left_gain;
	int32_t SD0_right_gain;
	int32_t SD1_left_gain;
	int32_t SD1_right_gain;
	int32_t SD2_left_gain;
	int32_t SD2_right_gain;
	int32_t SD3_left_gain;
	int32_t SD3_right_gain;
	int32_t SPDIF_left_gain;
	int32_t SPDIF_right_gain;
	int32_t audio_output;
	int32_t channel;
	int32_t samplerate;
};

struct audio_effect_volume {
	int32_t effect_id;
	int32_t fe_id; // or be_id for EFFECT_TYPE_INPUT/EFFECT_TYPE_OUTPUT
	int32_t effect_type;
	int32_t left_vol; // or gain for EFFECT_TYPE_INPUT
	int32_t right_vol;
};

struct audio_effect_mute_param {
	int16_t mute_enable;
	int16_t mute_mask;
	int16_t mute_speed;
};

const struct audio_module_priv *get_audio_module_private_data(void);
u32 get_audio_digital_output_type(void);
u32 get_audio_dolby_output_type(void);
int audio_module_control_add(struct snd_soc_card *card);
int dsp_call_mute_set(int id, u16 mute);
int dsp_vbc_voice_cap_type_set(int cap_type);
int dsp_vbc_voice_play_type_set(int play_type);
int dsp_audio_zoom_st_set(u32 value);
int dsp_audio_zoom_ratio_set(int ratio);
int dsp_audio_zoom_focus_set(int type, int x, int y, int width, int height);
int dsp_audio_zoom_focus_st_set(u32 value);
int dsp_audio_3d_cap_st_set(u32 value);
int dsp_ivsence_func(int enable, int iv_adc_id);
int dsp_audio_smartamp_spk_set(int num);
int dsp_isc_smartamp_set(u32 value);
int dsp_vbc_loopback_set(struct vbc_loopback_para *loopback);
int dsp_audio_vbc_mux_da_set(u32 index, u32 value);
int dsp_audio_vbc_mux_ad_set(u32 index, u32 value);
int dsp_audio_vbc_playback_set(u32 select);
int dsp_audio_vbc_capture_set(u32 select);
int dsp_audio_vbc_ap_route_set(u32 index, u32 value);
int dsp_audio_vbc_mdg_enable_set(u32 index, u32 value, u32 value1);
int dsp_audio_vbc_fm_mdg_step_set(u32 index, u32 value);
int dsp_audio_vbc_fm_mdg_enable_set(u32 index, u32 value);
int dsp_audio_vbc_da_src_set(struct vbc_src_params *src_sel);
int dsp_vbc_dg_set(struct vbc_dg_params *vbc_dg);
int dsp_audio_vbc_dg_gain_set(u32 index, u32 value);
int dsp_audio_vbc_mixer_set(struct vbc_mixer_params *mixer_sel);
int dsp_audio_mux_st_set(u16 mux_st);
int dsp_audio_vbc_da_mtx_set(u32 vbc_da_id, u32 vbc_da_out_mtx);
int dsp_audio_vbc_ad_mtx_set(u32 vbc_ad_id, u32 vbc_ad_in_mtx);
int dsp_audio_vbc_da_fs_set(u32 index, u32 value);
int dsp_vbc_set_volume(u32 volume);
int dsp_audio_hfvt_tx_src_set(struct hfvt_tx_src_para_t *tx_src_sel);
int dsp_audio_hfvt_rx_src_set(struct hfvt_rx_src_para_t *rx_src_para);
int dsp_vbc_iis_config_set(struct vbc_iis_cfg_params *vbc_iis_cfg);
int dsp_vbc_iis_tx_cfg_set(struct vbc_iis_tx_cfg_params *vbc_iis_tx_cfg);
int dsp_vbc_iis_rx_cfg_set(struct vbc_iis_rx_cfg_params *vbc_iis_rx_cfg);
int dsp_vbc_iis_tx_sel_set(struct vbc_iis_tx_sel_params *vbc_iis_tx_sel);
int dsp_vbc_iis_rx_sel_set(struct vbc_iis_rx_sel_params *vbc_iis_rx_sel);
int dsp_audio_vbc_iis_src_tx_mode_set(struct vbc_iis_src_tx_params *tx_src_para);
int dsp_audio_vbc_iis_src_rx_mode_set(struct vbc_iis_src_rx_params *rx_src_para);
int dsp_voice_volume_ramp_set(u32 value);
int dsp_audio_aec_set(u32 value);
int dsp_audio_ns_set(u32 value);
int dsp_hp_crosstalk_en_set(u32 enable);
int dsp_hp_crosstalk_gain(int value0, int value1);
int dsp_vbc_audio_voice_ai2_set(u32 value);
int dsp_aud_dump_type_set(u32 value);
int dsp_bypass_record_effect(int value);
int dsp_voice_volume_ul_set(u32 value);
int dsp_voice_volume_dl_set(u32 value);
int dsp_fm_type_set(int type);
int dsp_ch_type_set(int type);
int dsp_proc_in_ch_set(int value);
int dsp_proc_out_ch_set(int value);

#endif
