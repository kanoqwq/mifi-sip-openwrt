// SPDX-License-Identifier: GPL-2.0-only
/*
 * Unisoc Audio Module Kctr driver for lark
 *
 * Copyright (C) 2022 Unisoc, Inc.
 */

#include "sprd-asoc-debug.h"
#define pr_fmt(fmt) pr_sprd_fmt("Audio Module Kctr") ""fmt

#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/delay.h>
#include <linux/firmware.h>
#include <linux/of.h>
#include <linux/stat.h>
#include <linux/string.h>
#include <linux/regmap.h>
#include <linux/slab.h>
#include <linux/pm_runtime.h>
#include <sound/core.h>
#include <sound/pcm_params.h>
#include <sound/soc.h>
#include <sound/soc-dapm.h>
#include <sound/tlv.h>
#include <linux/cdev.h>
#include <linux/pinctrl/consumer.h>

#include "audio_module_kctr.h"
#include "sprd-audio.h"
#include "sprd-string.h"
#include "sprd_audcp_boot.h"

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_PLAT_ROUTING_LARK)
#include "sprd-platform-pcm-routing-lark.h"
#include "audio_mem.h"
#endif

#define TO_STRING(e) #e
#define FUN_REG(f) ((unsigned short)(-((f) + 1)))
#define SPRD_MODULE_KCTL_ENUM(xreg, xitems, xtexts)\
	SOC_ENUM_SINGLE(FUN_REG(xreg), 0, xitems, xtexts)

#define AUDIO_EFFECT_KCTR 0

#define SPRD_VBC_ENUM(xreg, xmax, xtexts)\
	SOC_ENUM_SINGLE(xreg, 0, xmax, xtexts)

#define MDG_STP_MAX_VAL (0x1ffff)
#define OFFLOAD_DG_MAX (4096)
#define HIFI_DG_MAX (4096)
#define DA_DG_MAX_VAL (0x7fff)
#define FM_ST_DG_MAX_VAL (0x7f)
#define AD_DG_MAX_VAL (0x7f)
#define VOICE_VOLUME_DG_MAX (4096)
#define MIXERDG_MAX_VAL (0xffff)
#define HP_CROSSTALK_GAIN_DEFAULT (13500)

static struct audio_quality_priv audio_quality;
static struct audio_dolby_priv audio_dolby;
static struct audio_effect_test_t audio_effect;
static struct audio_effect_volume effect_volume;
static struct audio_module_priv *p_audio_module;

static const char *const fm_type_sel_txt[] = {
	"fm_vbc_loop", "fm_dsp",
};

static const struct soc_enum dsp_fm_type_enum =
	SPRD_VBC_ENUM(SND_SOC_NOPM, 2, fm_type_sel_txt);

static const char *const vts_mic_type_sel_txt[] = {
	"vts_amic", "vts_dmic",
};

static const struct soc_enum vts_mic_type_enum =
	SPRD_VBC_ENUM(SND_SOC_NOPM, 2, vts_mic_type_sel_txt);

static const char * const hfvt_rx_ch_type_txt[CH_TYPE_MAX] = {
	[CH01_CH23] = TO_STRING(CH01_CH23),
	[CH10_CH23] = TO_STRING(CH10_CH23),
	[CH23_CH01] = TO_STRING(CH23_CH01),
	[CH32_CH01] = TO_STRING(CH32_CH01),
};

static const struct soc_enum hfvt_rx_ch_type_enum =
	SOC_ENUM_SINGLE_EXT(CH_TYPE_MAX, hfvt_rx_ch_type_txt);

static const char *const enable_disable_txt[] = {
	"disable", "enable",
};

static const char *const mute_unmute_txt[] = {
	"mute", "unmute",
};

static const char *const dsp_voice_capture_type_txt[] = {
	/* type 0, type 1, type 2 */
	"VOICE_CAPTURE_DOWNLINK", "VOICE_CAPTURE_UPLINK",
	"VOICE_CAPTURE_UPLINK_DOWNLINK",
	/* type 3, type 4 for uplink without incallmusic */
	"VOICE_CAPTURE_UPLINK_WITHOUT_INCALLMUSIC",
	"VOICE_CAPTURE_UPLINK_WITHOUT_INCALLMUSIC_DOWNLINK",
};

static const char *const dsp_voice_pcm_play_mode_txt[] = {
	/* type 0, type 1 */
	"VOICE_PCM_PLAY_UPLINK_MIX", "VOICE_PCM_PLAY_UPLINK_ONLY",
};

static const struct soc_enum
vbc_call_mute_enum[VBC_MUTE_MAX] = {
	SPRD_VBC_ENUM(VBC_UL_MUTE, 2, enable_disable_txt),
	SPRD_VBC_ENUM(VBC_DL_MUTE, 2, enable_disable_txt),
};

static const struct soc_enum dsp_voice_capture_enum =
	SPRD_VBC_ENUM(SND_SOC_NOPM, 5, dsp_voice_capture_type_txt);

static const struct soc_enum dsp_voice_pcm_play_enum =
	SPRD_VBC_ENUM(SND_SOC_NOPM, 2, dsp_voice_pcm_play_mode_txt);

static const char * const dsp_loopback_type_txt[] = {
	/* type 0, type 1, type 2 */
	"ADDA", "AD_ULDL_DA_PROCESS", "AD_UL_ENCODE_DECODE_DL_DA_PROCESS",
};

static const struct soc_enum dsp_loopback_enum  =
SPRD_VBC_ENUM(SND_SOC_NOPM, 3, dsp_loopback_type_txt);

static const char *const dsp_aud_dump_type_txt[] = {
	"AUD_DUMP_DISABLE", "AUD_DUMP_DAC_DNS", "AUD_DUMP_ADC_ALL",
	"AUD_DUMP_ADC0", "AUD_DUMP_ADC1", "AUD_DUMP_ADC2",
};

static const struct soc_enum dsp_aud_dump_enum =
	SPRD_VBC_ENUM(SND_SOC_NOPM, 6, dsp_aud_dump_type_txt);

static const char *const vbc_mux_da0_txt[] = {
	"aud_da1_da2", "iis",
};

static const char *const vbc_mux_da1_txt[] = {
	"aud_da0_da1", "iis",
};

static const char *const vbc_mux_da2_txt[] = {
	"iis",
};

static const char *const vbc_mux_da3_txt[] = {
	"iis",
};

static const struct soc_enum vbc_mux_da_sel_enum[VBC_MUX_DA_MAX] = {
	SPRD_VBC_ENUM(VBC_MUX_DA0, 2, vbc_mux_da0_txt),
	SPRD_VBC_ENUM(VBC_MUX_DA1, 2, vbc_mux_da1_txt),
	SPRD_VBC_ENUM(VBC_MUX_DA2, 1, vbc_mux_da2_txt),
	SPRD_VBC_ENUM(VBC_MUX_DA3, 1, vbc_mux_da3_txt),
};

static const char *const vbc_mux_ad0_txt[] = {
	"aud_ad0_ad1", "iis0", "pdm0", "pdm1",
};

static const char *const vbc_mux_ad1_txt[] = {
	"aud_ad2", "iis1", "pdm0", "pdm1",
};

static const char *const vbc_mux_ad2_txt[] = {
	"loop_da0", "loop_da1", "aud_ad0_ad1", "iis2", "pdm0", "pdm1",
};

static const char *const vbc_mux_ad3_txt[] = {
	"aud_ad0_ad1", "iis3", "pdm0", "pdm1",
};

static const char *const vbc_mux_ad4_txt[] = {
	"loop_da0", "loop_da1", "iis0", "iis1", "iis2", "iis3", "pdm0", "pdm1",
};

static const char *const vbc_mux_ad5_txt[] = {
	"loop_da0", "loop_da1", "iis0", "iis1", "iis2", "iis3", "pdm0", "pdm1",
};

static const struct soc_enum vbc_mux_ad_sel_enum[VBC_MUX_AD_MAX] = {
	SPRD_VBC_ENUM(VBC_MUX_AD0, 4, vbc_mux_ad0_txt),
	SPRD_VBC_ENUM(VBC_MUX_AD1, 4, vbc_mux_ad1_txt),
	SPRD_VBC_ENUM(VBC_MUX_AD2, 6, vbc_mux_ad2_txt),
	SPRD_VBC_ENUM(VBC_MUX_AD3, 4, vbc_mux_ad3_txt),
	SPRD_VBC_ENUM(VBC_MUX_AD4, 8, vbc_mux_ad4_txt),
	SPRD_VBC_ENUM(VBC_MUX_AD5, 8, vbc_mux_ad5_txt),
};

static const char *const vbc_playback_sel_txt[] = {
	"SPK", "HEADPHONE", "SPK_AND_HEADPHONE", "BT", "SMARTAMP_IIS"
};

static const struct soc_enum vbc_playback_sel_enum =
	SPRD_VBC_ENUM(SND_SOC_NOPM, 5, vbc_playback_sel_txt);

static const char *const vbc_capture_sel_txt[] = {
	"capture_from_ad0", "capture_from_ad1", "capture_from_ad2", "capture_from_ad3", "capture_from_ad4", "capture_from_ad5",
	"SMARTAMP_IIS",
};

static const struct soc_enum vbc_capture_sel_enum =
	SPRD_VBC_ENUM(SND_SOC_NOPM, 7, vbc_capture_sel_txt);

static const char *const vbc_ap_route_txt[] = {
	"direct_output", "loop_dsp_output",
};

static const struct soc_enum vbc_ap_route_sel_enum[VBC_AP_ROUTE_MAX] = {
	SPRD_VBC_ENUM(VBC_AP01_ROUTE, 2, vbc_ap_route_txt),
	SPRD_VBC_ENUM(VBC_AP23_ROUTE, 2, vbc_ap_route_txt),
};

static const char * const sys_iis_sel_txt[] = {
	"ap_iis0",  "ap_iis1", "vbc_iis0", "vbc_iis1", "vbc_iis2", "vbc_iis3",
	"audcp_tdm4", "audcp_tdm5",
};

static const struct soc_enum vbc_sys_iis_enum[SYS_IIS_MAX] = {
	SPRD_VBC_ENUM(SYS_IIS0, 8, sys_iis_sel_txt),
	SPRD_VBC_ENUM(SYS_IIS1, 8, sys_iis_sel_txt),
	SPRD_VBC_ENUM(SYS_IIS2, 8, sys_iis_sel_txt),
	SPRD_VBC_ENUM(SYS_IIS3, 8, sys_iis_sel_txt),
	SPRD_VBC_ENUM(SYS_IIS4, 8, sys_iis_sel_txt),
	SPRD_VBC_ENUM(SYS_IIS5, 8, sys_iis_sel_txt),
};

static const char *const vbc_da_src_txt[] = {
	"da_48K_to_96K", "da_48K_to_192K", "da_96K_to_192K", "da_src_disable",
};

static const struct soc_enum vbc_da_src_sel_enum[VBC_SRC_MAX] = {
	SPRD_VBC_ENUM(VBC_DA0_SRC, VBC_DA_SRC_MAX, vbc_da_src_txt),
	SPRD_VBC_ENUM(VBC_DA1_SRC, VBC_DA_SRC_MAX, vbc_da_src_txt),
	SPRD_VBC_ENUM(VBC_DA3_SRC, VBC_DA_SRC_MAX, vbc_da_src_txt),
	SPRD_VBC_ENUM(VBC_DA7_SRC, VBC_DA_SRC_MAX, vbc_da_src_txt),
};

static const char *const vbc_mixer_txt[] = {
	"NOT_MIX", "INTERCHANGE", "HALF_ADD", "HALF_SUB",
	"DATA_INV", "INTERCHANGE_INV", "HALF_ADD_INV", "HALF_SUB_INV",
};

static const struct soc_enum vbc_mixer_sel_enum[VBC_MIXER_MAX] = {
	SPRD_VBC_ENUM(VBC_DA0_MIXER0, MIXER_OPS_TYPE_MAX, vbc_mixer_txt),
	SPRD_VBC_ENUM(VBC_DA0_MIXER1, MIXER_OPS_TYPE_MAX, vbc_mixer_txt),
	SPRD_VBC_ENUM(VBC_DA1_MIXER0, MIXER_OPS_TYPE_MAX, vbc_mixer_txt),
	SPRD_VBC_ENUM(VBC_DA1_MIXER1, MIXER_OPS_TYPE_MAX, vbc_mixer_txt),
	SPRD_VBC_ENUM(VBC_FM_MIXER, MIXER_OPS_TYPE_MAX, vbc_mixer_txt),
	SPRD_VBC_ENUM(VBC_ST_MIXER, MIXER_OPS_TYPE_MAX, vbc_mixer_txt),
};

static const char *const vbc_da_mtx_txt[] = {
	"AUD_DA2", "AUD_DA1_DA2", "AUD_DA0_DA1",
	"AUD_DA2_AND_IIS", "AUD_DA1_DA2_AND_IIS", "AUD_DA0_DA1_AND_IIS",
	"TX_IIS0", "TX_IIS1", "TX_IIS2", "TX_IIS3",
	"MIXDG_VBC_DA0", "MIXDG_VBC_DA0_AND_IIS", "MIXDG_VBC_DA0_AND_AR",
	"MIXDG_VBC_DA1", "MIXDG_VBC_DA1_AND_IIS", "MIXDG_VBC_DA1_AND_AR",
	"DSP_AR01", "DSP_AR23",
};

/* speaker rcv */
static const char *const vbc_da0_mtx_txt[] = {
	"AUD_DA2", "AUD_DA1_DA2", "AUD_DA2_AND_IIS", "AUD_DA1_DA2_AND_IIS",
	"TX_IIS0", "MIXDG_VBC_DA1",
};

/* headphone */
static const char *const vbc_da1_mtx_txt[] = {
	"AUD_DA0_DA1", "AUD_DA0_DA1_AND_IIS", "TX_IIS1", "MIXDG_VBC_DA0",
};

/* ultrasound & hifi */
static const char *const vbc_da2_3_mtx_txt[] = {
	"MIXDG_VBC_DA0", "MIXDG_VBC_DA1", "TX_IIS2", "TX_IIS3",
	"MIXDG_VBC_DA0_AND_IIS", "MIXDG_VBC_DA1_AND_IIS",
};

/* AP01 & AP23*/
static const char *const vbc_da4_5_mtx_txt[] = {
	"MIXDG_VBC_DA0", "MIXDG_VBC_DA1", "MIXDG_VBC_DA0_AND_AR", "MIXDG_VBC_DA1_AND_AR",
	"DSP_AR01", "DSP_AR23",
};

/* FM & side tone */
static const char *const vbc_da6_7_mtx_txt[] = {
	"MIXDG_VBC_DA0", "MIXDG_VBC_DA1",
};

static const struct soc_enum vbc_da_mtx_sel_enum[VBC_DA_MAX] = {
	SPRD_VBC_ENUM(VBC_DA0, 6, vbc_da0_mtx_txt),
	SPRD_VBC_ENUM(VBC_DA1, 4, vbc_da1_mtx_txt),
	SPRD_VBC_ENUM(VBC_DA2, 6, vbc_da2_3_mtx_txt),
	SPRD_VBC_ENUM(VBC_DA3, 6, vbc_da2_3_mtx_txt),
	SPRD_VBC_ENUM(VBC_DA4, 6, vbc_da4_5_mtx_txt),
	SPRD_VBC_ENUM(VBC_DA5, 6, vbc_da4_5_mtx_txt),
	SPRD_VBC_ENUM(VBC_DA6, 2, vbc_da6_7_mtx_txt),
	SPRD_VBC_ENUM(VBC_DA7, 2, vbc_da6_7_mtx_txt),
};

static const char *const vbc_ad_mtx_txt[] = {
	"RX_IIS0", "RX_IIS1", "RX_IIS2", "RX_IIS3",
	"PDM0", "PDM1", "AUD_AD0_AD1", "AUD_AD2",
	"DA0_LOOP", "DA1_LOOP",
	"FROM_VBC_AD0", "FROM_VBC_AD1", "FROM_VBC_AD2",
	"FROM_VBC_AD3", "FROM_VBC_AD4", "FROM_VBC_AD5",
};

/* mic12 */
static const char *const vbc_ad0_mtx_txt[] = {
	"RX_IIS0", "PDM0", "PDM1", "AUD_AD0_AD1",
};

/* mic3 */
static const char *const vbc_ad1_mtx_txt[] = {
	"RX_IIS1", "PDM0", "PDM1", "AUD_AD2",
};

/* dmic */
static const char *const vbc_ad2_mtx_txt[] = {
	"RX_IIS2", "PDM0", "PDM1", "AUD_AD0_AD1",
	"DA0_LOOP", "DA1_LOOP",
};

/* FM */
static const char *const vbc_ad3_mtx_txt[] = {
	"RX_IIS3", "PDM0", "PDM1", "AUD_AD0_AD1",
};

/* ref0 & ref1 */
static const char *const vbc_ad4_5_mtx_txt[] = {
	"RX_IIS0", "RX_IIS1", "RX_IIS2", "RX_IIS3",
	"PDM0", "PDM1", "DA0_LOOP", "DA1_LOOP",
};

/* AR01 & AR02 */
static const char *const vbc_ad6_7_mtx_txt[] = {
	"FROM_VBC_AD0", "FROM_VBC_AD1", "FROM_VBC_AD2",
	"FROM_VBC_AD3", "FROM_VBC_AD4", "FROM_VBC_AD5",
};


static const struct soc_enum vbc_ad_in_sel_enum[VBC_AD_MAX] = {
	SPRD_VBC_ENUM(VBC_AD0, 4, vbc_ad0_mtx_txt),
	SPRD_VBC_ENUM(VBC_AD1, 4, vbc_ad1_mtx_txt),
	SPRD_VBC_ENUM(VBC_AD2, 6, vbc_ad2_mtx_txt),
	SPRD_VBC_ENUM(VBC_AD3, 4, vbc_ad3_mtx_txt),
	SPRD_VBC_ENUM(VBC_AD4, 8, vbc_ad4_5_mtx_txt),
	SPRD_VBC_ENUM(VBC_AD5, 8, vbc_ad4_5_mtx_txt),
	SPRD_VBC_ENUM(VBC_AD6, 6, vbc_ad6_7_mtx_txt),
	SPRD_VBC_ENUM(VBC_AD7, 6, vbc_ad6_7_mtx_txt),
	/* AD8 AD9 has only one input path */
	{}, {}
};

static const char *const vbc_da_fs_sel_txt[] = {
	"AUD_FS_48K", "AUD_FS_96K", "AUD_FS_192K",
};

static const struct soc_enum vbc_da_fs_sel_enum[VBC_DA_MAX] = {
	SPRD_VBC_ENUM(VBC_DA0, AUD_FS_MAX, vbc_da_fs_sel_txt),
	SPRD_VBC_ENUM(VBC_DA1, AUD_FS_MAX, vbc_da_fs_sel_txt),
	SPRD_VBC_ENUM(VBC_DA2, AUD_FS_MAX, vbc_da_fs_sel_txt),
	SPRD_VBC_ENUM(VBC_DA3, AUD_FS_MAX, vbc_da_fs_sel_txt),
	SPRD_VBC_ENUM(VBC_DA4, AUD_FS_MAX, vbc_da_fs_sel_txt),
	SPRD_VBC_ENUM(VBC_DA5, AUD_FS_MAX, vbc_da_fs_sel_txt),
	SPRD_VBC_ENUM(VBC_DA6, AUD_FS_MAX, vbc_da_fs_sel_txt),
	SPRD_VBC_ENUM(VBC_DA7, AUD_FS_MAX, vbc_da_fs_sel_txt),
};

static const char *const hfvt_tx_src_sel_txt[] = {
	"SRC_DISABLE", "TX_44k_to_48k", "TX_8k_to_48k",
	"TX_16k_to_48k", "TX_32k_to_48k",
};

static const struct soc_enum hfvt_tx_src_sel_enum[TX_SRC_MAX] = {
	SPRD_VBC_ENUM(TX_SRC0, TX_SRC_TYPE_MAX, hfvt_tx_src_sel_txt),
	SPRD_VBC_ENUM(TX_SRC1, TX_SRC_TYPE_MAX, hfvt_tx_src_sel_txt),
};

static const char *const hfvt_rx_src_fifo_sel_txt[] = {
	"HFVT_RX01", "HFVT_RX23", "HFVT_RX45",
	"HFVT_RX67", "HFVT_RX89", "HFVT_RXAB",
	"HFVT_RXCD", "HFVT_RXEF",
};

static const struct soc_enum hfvt_rx_src_fifo_sel_enum[VBC_AD_MAX] = {
	SPRD_VBC_ENUM(VBC_AD0, HFVT_CH_MAX, hfvt_rx_src_fifo_sel_txt),
	SPRD_VBC_ENUM(VBC_AD1, HFVT_CH_MAX, hfvt_rx_src_fifo_sel_txt),
	SPRD_VBC_ENUM(VBC_AD2, HFVT_CH_MAX, hfvt_rx_src_fifo_sel_txt),
	SPRD_VBC_ENUM(VBC_AD3, HFVT_CH_MAX, hfvt_rx_src_fifo_sel_txt),
	SPRD_VBC_ENUM(VBC_AD4, HFVT_CH_MAX, hfvt_rx_src_fifo_sel_txt),
	SPRD_VBC_ENUM(VBC_AD5, HFVT_CH_MAX, hfvt_rx_src_fifo_sel_txt),
	/* ad6-9 don't have src */
	{}, {}, {}, {},
};

static const char *const hfvt_rx_src_in_type_sel_txt[] = {
	"FROM_VBC_48K", "FROM_VBC_96K",
};

static const struct soc_enum hfvt_rx_src_in_type_sel_enum[VBC_AD_MAX] = {
	SPRD_VBC_ENUM(VBC_AD0, HFVT_RX_SRC_INPUT_MAX, hfvt_rx_src_in_type_sel_txt),
	SPRD_VBC_ENUM(VBC_AD1, HFVT_RX_SRC_INPUT_MAX, hfvt_rx_src_in_type_sel_txt),
	SPRD_VBC_ENUM(VBC_AD2, HFVT_RX_SRC_INPUT_MAX, hfvt_rx_src_in_type_sel_txt),
	SPRD_VBC_ENUM(VBC_AD3, HFVT_RX_SRC_INPUT_MAX, hfvt_rx_src_in_type_sel_txt),
	SPRD_VBC_ENUM(VBC_AD4, HFVT_RX_SRC_INPUT_MAX, hfvt_rx_src_in_type_sel_txt),
	SPRD_VBC_ENUM(VBC_AD5, HFVT_RX_SRC_INPUT_MAX, hfvt_rx_src_in_type_sel_txt),
	/* ad6-9 don't have src */
	{}, {}, {}, {},
};

static const char *const hfvt_rx_src_out_type_sel_txt[] = {
	"TO_HFVT_8K", "TO_HFVT_16K", "TO_HFVT_32K",
	"TO_HFVT_44K", "TO_HFVT_48K", "TO_HFVT_96K",
};

static const struct soc_enum hfvt_rx_src_out_type_sel_enum[VBC_AD_MAX] = {
	SPRD_VBC_ENUM(VBC_AD0, HFVT_RX_SRC_OUTPUT_MAX, hfvt_rx_src_out_type_sel_txt),
	SPRD_VBC_ENUM(VBC_AD1, HFVT_RX_SRC_OUTPUT_MAX, hfvt_rx_src_out_type_sel_txt),
	SPRD_VBC_ENUM(VBC_AD2, HFVT_RX_SRC_OUTPUT_MAX, hfvt_rx_src_out_type_sel_txt),
	SPRD_VBC_ENUM(VBC_AD3, HFVT_RX_SRC_OUTPUT_MAX, hfvt_rx_src_out_type_sel_txt),
	SPRD_VBC_ENUM(VBC_AD4, HFVT_RX_SRC_OUTPUT_MAX, hfvt_rx_src_out_type_sel_txt),
	SPRD_VBC_ENUM(VBC_AD5, HFVT_RX_SRC_OUTPUT_MAX, hfvt_rx_src_out_type_sel_txt),
	/* ad6-9 don't have src */
	{}, {}, {}, {},
};

static const char *const vbc_iis_tx_sel[] = {
	"TX_CH01", "TX_CH23", "TX_CH45", "TX_CH67",
};

static const struct soc_enum vbc_iis_tx_enum[VBC_IIS_MAX] = {
	SPRD_VBC_ENUM(VBC_IIS0, TX_CH_MAX, vbc_iis_tx_sel),
	{},
	SPRD_VBC_ENUM(VBC_IIS2, TX_CH_MAX, vbc_iis_tx_sel),
	{},
};

static const char *const vbc_iis_rx_sel[] = {
	"RX_CH01", "RX_CH23", "RX_CH45", "RX_CH67",
};

static const struct soc_enum vbc_iis_rx_enum[VBC_IIS_MAX] = {
	SPRD_VBC_ENUM(VBC_IIS0, RX_CH_MAX, vbc_iis_rx_sel),
	{},
	SPRD_VBC_ENUM(VBC_IIS2, RX_CH_MAX, vbc_iis_rx_sel),
	{},
};

static const char *const vbc_iis_tx_src_txt[] = {
	"TX_SRC_DISABLE", "TX_48K_TO_8K", "TX_48K_TO_16K",
	"TX_48K_TO_32K", "TX_48K_TO_44K",
};

static const struct soc_enum vbc_iis_src_tx_enum[VBC_IIS_SRC_MAX] = {
	SPRD_VBC_ENUM(VBC_IIS_SRC0, VBC_IIS_SRC_TX_MODE_MAX, vbc_iis_tx_src_txt),
	SPRD_VBC_ENUM(VBC_IIS_SRC1, VBC_IIS_SRC_TX_MODE_MAX, vbc_iis_tx_src_txt),
};

static const char *const vbc_iis_rx_src_txt[] = {
	"RX_SRC_DISABLE", "RX_8K_TO_48K", "RX_16K_TO_48K",
	"RX_32K_TO_48K", "RX_44K_TO_48K",
};

static const struct soc_enum vbc_iis_src_rx_enum[VBC_IIS_SRC_MAX] = {
	SPRD_VBC_ENUM(VBC_IIS_SRC0, VBC_IIS_SRC_RX_MODE_MAX, vbc_iis_rx_src_txt),
	SPRD_VBC_ENUM(VBC_IIS_SRC1, VBC_IIS_SRC_RX_MODE_MAX, vbc_iis_rx_src_txt),
};

/* CALL_MUTE */
static const char *vbc_callmute_id2name(int id)
{
	const char * const vbc_callmute_name[VBC_MUTE_MAX] = {
		[VBC_UL_MUTE] = TO_STRING(VBC_UL_MUTE),
		[VBC_DL_MUTE] = TO_STRING(VBC_DL_MUTE),
	};

	if (id >= VBC_MUTE_MAX) {
		pr_err("invalid id %s %d\n", __func__, id);
		return "";
	}
	if (!vbc_callmute_name[id]) {
		pr_err("null string =%d\n", id);
		return "";
	}

	return vbc_callmute_name[id];
}

static int pcm_id_to_fe_id(struct snd_soc_card *card, int pcm_id)
{
	struct snd_soc_pcm_runtime *rtd;
	struct snd_soc_dai *cpu_dai;
	int fe_dai_id = -1;

	if (!card)
		return fe_dai_id;

	for_each_card_rtds(card, rtd) {
		cpu_dai = asoc_rtd_to_cpu(rtd, 0);
		if (rtd->pcm->device == pcm_id) {
			pr_info("%s: pcm_dev = %d(%s) to dai_id = %d(%s)", __func__,
				rtd->pcm->device, rtd->dai_link->stream_name,
				cpu_dai->id, cpu_dai->name);
			fe_dai_id = cpu_dai->id;
		}
	}

	if (fe_dai_id == -1)
		pr_err("%s: can not get fe_dai_id from pcm_id(%d)\n", __func__, pcm_id);

	return fe_dai_id;
}

static int fe_id_to_mdg_id(int fe_dai_id)
{
	int mdg_id = -1;

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_PLAT_ROUTING_LARK)
	switch (fe_dai_id) {
	case FE_DAI_ID_NORMAL_AP01:
		mdg_id = VBC_AP01_MDG;
		break;
	case FE_DAI_ID_NORMAL_AP23:
		mdg_id = VBC_AP23_MDG;
		break;
	case FE_DAI_ID_HIFI_FAST_P:
		mdg_id = VBC_HIFI_MDG;
		break;
	case FE_DAI_ID_USS:
		mdg_id = VBC_ULTRASOUND_MDG;
		break;
	case FE_DAI_ID_FM:
		mdg_id = VBC_FM_MDG;
		break;
	default:
		break;
	}
#endif

	return mdg_id;
}

static bool check_support_sw_mute(int fe_dai_id)
{

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_PLAT_ROUTING_LARK)
	switch (fe_dai_id) {
	case FE_DAI_ID_FAST_P:
		return true;
	case FE_DAI_ID_OFFLOAD:
		return true;
	case FE_DAI_ID_VOICE:
		return true;
	case FE_DAI_ID_VOIP:
		return true;
	case FE_DAI_ID_FAST_DPBF_P:
		return true;
	case FE_DAI_ID_MM_P:
		return true;
	default:
		return false;
	}
#endif

	return false;
}

static int vbc_call_mute_get(struct snd_kcontrol *kcontrol,
			     struct snd_ctl_elem_value *ucontrol)
{
	struct audio_module_priv *vbc_codec = p_audio_module;
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;

	ucontrol->value.integer.value[0] = vbc_codec->vbc_call_mute[id].mute;

	return 0;
}

static int vbc_call_mute_put(struct snd_kcontrol *kcontrol,
			     struct snd_ctl_elem_value *ucontrol)
{
	u16 value;
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	struct audio_module_priv *vbc_codec = p_audio_module;
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;

	if (ucontrol->value.integer.value[0] >= texts->items) {
		pr_err("ERR: %s,index outof bounds error\n", __func__);
		return -EINVAL;
	}

	value = ucontrol->value.enumerated.item[0];
	sp_asoc_pr_info("%s, %s %s\n",
		       __func__, vbc_callmute_id2name(id), texts->texts[value]);

	if ((id == VBC_UL_MUTE) && !value)
		mdelay(60);

	vbc_codec->vbc_call_mute[id].id = id;
	vbc_codec->vbc_call_mute[id].mute = value;
	dsp_call_mute_set(id, value);

	return true;
}

static int vbc_voice_capture_type_get(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	struct audio_module_priv *vbc_codec = p_audio_module;

	ucontrol->value.integer.value[0] = vbc_codec->voice_capture_type;

	return 0;
}

static int vbc_voice_capture_type_put(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int value;
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	struct audio_module_priv *vbc_codec = p_audio_module;

	if (ucontrol->value.integer.value[0] >= texts->items) {
		pr_err("ERR: %s,index outof bounds error\n", __func__);
		return -EINVAL;
	}

	value = ucontrol->value.enumerated.item[0];
	sp_asoc_pr_info("%s, texts->texts[%d] =%s\n",
		       __func__, value, texts->texts[value]);
	vbc_codec->voice_capture_type = value;

	dsp_vbc_voice_cap_type_set(vbc_codec->voice_capture_type);

	return value;
}

static int vbc_voice_pcm_play_mode_get(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	struct audio_module_priv *vbc_codec = p_audio_module;

	ucontrol->value.integer.value[0] = vbc_codec->voice_pcm_play_mode;

	return 0;
}

static int vbc_voice_pcm_play_mode_put(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int value;
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	struct audio_module_priv *vbc_codec = p_audio_module;

	if (ucontrol->value.integer.value[0] >= texts->items) {
		pr_err("ERR: %s,index outof bounds error\n", __func__);
		return -EINVAL;
	}

	value = ucontrol->value.enumerated.item[0];
	sp_asoc_pr_info("%s, texts->texts[%d] =%s\n",
		       __func__, value, texts->texts[value]);
	vbc_codec->voice_pcm_play_mode = value;

	dsp_vbc_voice_play_type_set(vbc_codec->voice_pcm_play_mode);
	return value;
}

static int dsp_audio_zoom_st_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct audio_zoom_param_t *zoom_param = &(p_audio_module->zoom_param);

	ucontrol->value.integer.value[0] = zoom_param->zoom_st;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_audio_zoom_st_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 value;
	int ret;
	struct audio_zoom_param_t *zoom_param = &(p_audio_module->zoom_param);

	value = ucontrol->value.enumerated.item[0];
	pr_info("%s value = %d\n", __func__, value);

	zoom_param->zoom_st = value;

	ret = dsp_audio_zoom_st_set(value);
	if (ret != 0)
		pr_err("%s set audio_zoom_st failed %d\n", __func__, ret);
	return 0;
}

static int dsp_audio_zoom_ratio_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct audio_zoom_param_t *zoom_param = &(p_audio_module->zoom_param);

	ucontrol->value.integer.value[0] = zoom_param->zoom_ratio;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_audio_zoom_ratio_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	int ret, value;
	struct audio_zoom_param_t *zoom_param = &(p_audio_module->zoom_param);

	value = ucontrol->value.integer.value[0];
	pr_debug("%s value = %d\n", __func__, value);

	zoom_param->zoom_ratio = value;

	ret = dsp_audio_zoom_ratio_set(value);
	if (ret != 0)
		pr_err("%s set audio_zoom_ratio failed %d\n", __func__, ret);
	return 0;
}

static int dsp_audio_zoom_focus_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_bytes_ext *params = (void *)kcontrol->private_value;
	struct audio_zoom_param_t *zoom_param = &(p_audio_module->zoom_param);
	int len, size;

	size = sizeof(struct audio_zoom_focus_t);
	len = params->max * sizeof(ucontrol->value.bytes.data[0]);
	if (size > len) {
		pr_err("%s size > len\n", __func__);
		return -EINVAL;
	}
	memcpy(ucontrol->value.bytes.data, &zoom_param->zoom_focus, size);

	return 0;
}

static int dsp_audio_zoom_focus_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_bytes_ext *params = (void *)kcontrol->private_value;
	struct audio_zoom_param_t *zoom_param = &(p_audio_module->zoom_param);
	int type, x, y, width, height;
	int len, size;
	int ret;

	size = sizeof(struct audio_zoom_focus_t);
	len = params->max * sizeof(ucontrol->value.bytes.data[0]);
	if (size > len) {
		pr_err("%s size > len\n", __func__);
		return -EINVAL;
	}
	memcpy(&zoom_param->zoom_focus, ucontrol->value.bytes.data, size);

	type = zoom_param->zoom_focus.type;
	x = zoom_param->zoom_focus.x;
	y = zoom_param->zoom_focus.y;
	width = zoom_param->zoom_focus.width;
	height = zoom_param->zoom_focus.height;

	pr_info("%s, audio_zoom_focus, type=%d, x=%d, y=%d, width=%d, height=%d\n",
			__func__, type, x, y, width, height);

	ret = dsp_audio_zoom_focus_set(type, x, y, width, height);
	if (ret != 0)
		pr_err("%s set audio_zoom_focus failed %d\n", __func__, ret);

	return 0;
}

static int dsp_audio_zoom_focus_st_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct audio_zoom_param_t *zoom_param = &(p_audio_module->zoom_param);

	ucontrol->value.integer.value[0] = zoom_param->zoom_focus_st;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_audio_zoom_focus_st_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 value;
	int ret;
	struct audio_zoom_param_t *zoom_param = &(p_audio_module->zoom_param);

	value = ucontrol->value.enumerated.item[0];
	pr_info("%s value = %d\n", __func__, value);

	zoom_param->zoom_focus_st = value;

	ret = dsp_audio_zoom_focus_st_set(value);
	if (ret != 0)
		pr_err("%s set audio_zoom_st failed %d\n", __func__, ret);

	return 0;
}

static int dsp_audio_3d_cap_st_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 value = p_audio_module->audio_3d_cap_st;

	ucontrol->value.integer.value[0] = value;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_audio_3d_cap_st_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 value;
	int ret;

	value = ucontrol->value.integer.value[0];
	pr_info("%s value = %d\n", __func__, value);

	p_audio_module->audio_3d_cap_st = value;

	ret = dsp_audio_3d_cap_st_set(value);
	if (ret != 0)
		pr_err("%s set audio_3d_cap_st failed %d\n", __func__, ret);

	return 0;
}

static const struct soc_enum
ivsence_enum = SPRD_VBC_ENUM(SND_SOC_NOPM, 2, enable_disable_txt);

static int get_ivsense_adc_id(void)
{
	return VBC_AD2;
}

static int vbc_get_ivsence_func(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int32_t ivsence_func = p_audio_module->is_use_ivs_smtpa;

	ucontrol->value.integer.value[0] = ivsence_func;

	pr_info("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int vbc_put_ivsence_func(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	u32 enable;
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	int iv_adc_id;

	if (ucontrol->value.integer.value[0] >= texts->items) {
		pr_err("ERR: %s,index outof bounds error\n", __func__);
		return -EINVAL;
	}
	enable = ucontrol->value.enumerated.item[0];
	pr_info("%s, %s = %s\n",
		__func__, "ivsence func dsp", texts->texts[enable]);
	p_audio_module->is_use_ivs_smtpa = enable;
	iv_adc_id = get_ivsense_adc_id();
	dsp_ivsence_func(enable, iv_adc_id);

	return 1;
}

static int dsp_audio_smartamp_spk_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	int smartamp_spk = p_audio_module->audio_smartamp_spk;

	ucontrol->value.integer.value[0] = smartamp_spk;
	pr_info("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_audio_smartamp_spk_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	int value, ret;

	value = ucontrol->value.integer.value[0];
	pr_info("%s value = %d\n", __func__, value);

	p_audio_module->audio_smartamp_spk = value;
	ret = dsp_audio_smartamp_spk_set(value);
	if (ret != 0)
		pr_err("%s set audio_smartamp_spk failed %d\n", __func__, ret);
	return 0;
}

static int isc_smartamp_switch_get(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int isc_switch = p_audio_module->isc_smartamp_en;

	ucontrol->value.integer.value[0] = isc_switch;

	return 0;
}

static int isc_smartamp_switch_put(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int value, ret;

	value = ucontrol->value.integer.value[0];
	pr_info("%s value:%d\n", __func__, value);

	p_audio_module->isc_smartamp_en = value;
	ret = dsp_isc_smartamp_set(value);
	if (ret != 0)
		pr_err("%s dsp_isc_smartamp_set failed %d\n", __func__, ret);

	return 0;
}

static int vbc_loopback_loop_mode_get(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	int loop_mode = p_audio_module->loopback.loop_mode;

	ucontrol->value.integer.value[0] = loop_mode;

	return 0;
}

static int vbc_loopback_loop_mode_put(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	int value = ucontrol->value.integer.value[0];

	p_audio_module->loopback.loop_mode = value;

	dsp_vbc_loopback_set(&p_audio_module->loopback);

	return value;
}

static int vbc_loopback_type_get(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int loop_type = p_audio_module->loopback.loopback_type;

	ucontrol->value.integer.value[0] = loop_type;

	return 0;
}

static int vbc_loopback_type_put(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int value;
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;

	if (ucontrol->value.integer.value[0] >= texts->items) {
		pr_err("ERR: %s,index outof bounds error\n", __func__);
		return -EINVAL;
	}

	value = ucontrol->value.enumerated.item[0];
	pr_debug("%s, texts->texts[%d] =%s\n",
		       __func__, value, texts->texts[value]);
	p_audio_module->loopback.loopback_type = value;
	dsp_vbc_loopback_set(&p_audio_module->loopback);

	return value;
}

static int vbc_loopback_voice_fmt_get(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->loopback.voice_fmt;

	return 0;
}

static int vbc_loopback_voice_fmt_put(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	int value;

	value = ucontrol->value.integer.value[0];
	pr_debug("%s, value=%d\n", __func__, value);
	p_audio_module->loopback.voice_fmt = value;
	dsp_vbc_loopback_set(&p_audio_module->loopback);

	return value;
}

static int vbc_loopback_amr_rate_get(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->loopback.amr_rate;

	return 0;
}

static int vbc_loopback_amr_rate_put(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	int value;

	value = ucontrol->value.enumerated.item[0];
	pr_debug("%s, value=%d\n", __func__, value);
	p_audio_module->loopback.amr_rate = value;
	dsp_vbc_loopback_set(&p_audio_module->loopback);

	return value;
}

static int vbc_mux_da_sel_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 da_num = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->vbc_mux_da[da_num];
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);
	return 0;
}

static int vbc_mux_da_sel_put(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 da_num = e->reg, mode;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	mode = ucontrol->value.enumerated.item[0];
	pr_info("%s, da_num=%d, value=%d, e->texts[]=%s\n",
		__func__, da_num, mode, e->texts[mode]);

	p_audio_module->vbc_mux_da[da_num] = mode;

	ret = dsp_audio_vbc_mux_da_set(da_num, mode);
	if (ret != 0)
		pr_err("%s set vbc_mux_da failed %d\n", __func__, ret);

	return 0;
}

static int vbc_mux_ad_sel_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ad_num = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->vbc_mux_ad[ad_num];
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);
	return 0;
}

static int vbc_mux_ad_sel_put(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ad_num = e->reg, mode;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	mode = ucontrol->value.enumerated.item[0];
	pr_info("%s, ad_num=%d, value=%d, e->texts[]=%s\n",
		__func__, ad_num, mode, e->texts[mode]);

	p_audio_module->vbc_mux_ad[ad_num] = mode;

	ret = dsp_audio_vbc_mux_ad_set(ad_num, mode);
	if (ret != 0)
		pr_err("%s set vbc_mux_ad failed %d\n", __func__, ret);

	return 0;
}

static int vbc_playback_sel_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->vbc_playback_sel;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);
	return 0;
}

static int vbc_playback_sel_put(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 playback_sel;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	playback_sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, value=%d, e->texts[]=%s\n",
		__func__, playback_sel, e->texts[playback_sel]);

	p_audio_module->vbc_playback_sel = playback_sel;

	ret = dsp_audio_vbc_playback_set(playback_sel);
	if (ret != 0)
		pr_err("%s set vbc_playback_sel failed %d\n", __func__, ret);

	return 0;
}

static int vbc_capture_sel_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->vbc_capture_sel;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);
	return 0;
}

static int vbc_capture_sel_put(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 capture_sel;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	capture_sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, value=%d, e->texts[]=%s\n",
		__func__, capture_sel, e->texts[capture_sel]);

	p_audio_module->vbc_capture_sel = capture_sel;

	ret = dsp_audio_vbc_capture_set(capture_sel);
	if (ret != 0)
		pr_err("%s set vbc_capture_sel failed %d\n", __func__, ret);

	return 0;
}

static int vbc_ap_route_sel_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ap_num = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->vbc_ap_route[ap_num];
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);
	return 0;
}

static int vbc_ap_route_sel_put(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ap_num = e->reg, sel;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, ap_num=%d, value=%d, e->texts[]=%s\n",
		__func__, ap_num, sel, e->texts[sel]);

	p_audio_module->vbc_ap_route[ap_num] = sel;

	ret = dsp_audio_vbc_ap_route_set(ap_num, sel);
	if (ret != 0)
		pr_err("%s set vbc_ap_route failed %d\n", __func__, ret);

	return 0;
}

static int sys_iis_sel_get(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->sys_iis_sel[id];

	return 0;
}

static int sys_iis_sel_put(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;
	struct pinctrl_state *state;
	char buf[128] = {0};
	u16 value;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	value = ucontrol->value.enumerated.item[0];
	pr_info("%s, id=%d, value=%d, e->texts[] =%s\n",
		__func__, id, value, e->texts[value]);
	p_audio_module->sys_iis_sel[id] = value;
	sprintf(buf, "%s_%u", sys_iis_sel_txt[value], id);
	state = pinctrl_lookup_state(p_audio_module->pctrl, buf);
	if (IS_ERR(state)) {
		pr_err("%s line=%d pinctrl_lookup_state failed\n", __func__, __LINE__);
		return -EINVAL;
	}
	ret =  pinctrl_select_state(p_audio_module->pctrl, state);
	if (ret != 0)
		pr_err("%s pinctrl_select_state failed, ret = %d\n", __func__, ret);

	pr_info("%s, soc iis%d -> %s\n", __func__, id, buf);

	return 0;
}

static int get_mdg_id(struct snd_kcontrol *kcontrol)
{
	int mdg_id = 0;

	if (!strcmp("VBC_DA0_MDG1_SET", kcontrol->id.name))
		mdg_id = VBC_DA0_MDG1;
	else if (!strcmp("VBC_DA0_MDG2_SET", kcontrol->id.name))
		mdg_id = VBC_DA0_MDG2;
	else if (!strcmp("VBC_DA0_MDG3_SET", kcontrol->id.name))
		mdg_id = VBC_DA0_MDG3;
	else if (!strcmp("VBC_DA0_MDG4_SET", kcontrol->id.name))
		mdg_id = VBC_DA0_MDG4;
	else if (!strcmp("VBC_DA1_MDG1_SET", kcontrol->id.name))
		mdg_id = VBC_DA1_MDG1;
	else if (!strcmp("VBC_DA1_MDG2_SET", kcontrol->id.name))
		mdg_id = VBC_DA1_MDG2;
	else if (!strcmp("VBC_DA1_MDG3_SET", kcontrol->id.name))
		mdg_id = VBC_DA1_MDG3;
	else if (!strcmp("VBC_DA1_MDG4_SET", kcontrol->id.name))
		mdg_id = VBC_DA1_MDG4;
	else if (!strcmp("VBC_ULTRASOUND_MDG_SET", kcontrol->id.name))
		mdg_id = VBC_ULTRASOUND_MDG;
	else if (!strcmp("VBC_HIFI_MDG_SET", kcontrol->id.name))
		mdg_id = VBC_HIFI_MDG;
	else if (!strcmp("VBC_AP01_MDG_SET", kcontrol->id.name))
		mdg_id = VBC_AP01_MDG;
	else if (!strcmp("VBC_AP23_MDG_SET", kcontrol->id.name))
		mdg_id = VBC_AP23_MDG;
	else if (!strcmp("VBC_FM_UNMUTE_SMOOTH", kcontrol->id.name))
		mdg_id = VBC_FM_MDG;
	else if (!strcmp("VBC_ST_MDG_SET", kcontrol->id.name))
		mdg_id = VBC_ST_MDG;

	return mdg_id;
}

static int dsp_audio_mdg_enable_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 mdg_id = get_mdg_id(kcontrol);

	ucontrol->value.integer.value[0] =
		p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_ctl;
	ucontrol->value.integer.value[1] =
		p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_step;

	pr_debug("%s mdg en = %ld , mdg step = %ld\n",
		__func__, ucontrol->value.integer.value[0], ucontrol->value.integer.value[1]);

	return 0;
}

static int dsp_audio_mdg_enable_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 mdg_id;
	u32 val1, val2;
	int ret;

	mdg_id = get_mdg_id(kcontrol);
	val1 = ucontrol->value.integer.value[0];
	val2 = ucontrol->value.integer.value[1];
	pr_info("%s mdg_id=%d, en =%d, step = %u", __func__, mdg_id, val1, val2);

	p_audio_module->vbc_mdg[mdg_id].mdg_id = mdg_id;
	p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_ctl = val1;
	p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_step = val2;

	ret = dsp_audio_vbc_mdg_enable_set(mdg_id, val1, val2);
	if (ret != 0)
		pr_err("%s set vbc_mdg_enable failed %d\n", __func__, ret);

	if (mdg_id == VBC_AP01_MDG)
		mdelay(5);

	return 0;
}

static int dsp_audio_fm_mdg_step_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	int mdg_id = VBC_FM_MDG;

	ucontrol->value.integer.value[0] =
		p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_step;

	return 0;
}

static int dsp_audio_fm_mdg_step_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	int ret, value, mdg_id = VBC_FM_MDG;

	value = ucontrol->value.integer.value[0];
	pr_debug("%s value = %d\n", __func__, value);

	p_audio_module->vbc_mdg[mdg_id].mdg_id = mdg_id;
	p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_step = value;

	ret = dsp_audio_vbc_fm_mdg_step_set(mdg_id, value);
	if (ret != 0)
		pr_err("%s set vbc_mdg_step failed %d\n", __func__, ret);

	return 0;
}

static int dsp_audio_fm_mdg_enable_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 mdg_id = VBC_FM_MDG;

	ucontrol->value.integer.value[0] =
		p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_ctl;
	pr_debug("%s fm_mdg_en = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_audio_fm_mdg_enable_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 mdg_id;
	u32 val1;
	int ret;

	mdg_id = VBC_FM_MDG;
	val1 = ucontrol->value.enumerated.item[0];
	pr_info("%s mdg_id=%d, en =%d", __func__, mdg_id, val1);

	p_audio_module->vbc_mdg[mdg_id].mdg_id = mdg_id;
	p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_ctl = val1;

	ret = dsp_audio_vbc_fm_mdg_enable_set(mdg_id, val1);
	if (ret != 0)
		pr_err("%s set vbc_mdg_enable failed %d\n", __func__, ret);

	return 0;
}

static int vbc_da_src_sel_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 src_id = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->vbc_src[src_id].src_mode;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int vbc_da_src_sel_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 src_id = e->reg, sel;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, src_id=%d, value=%d, e->texts[]=%s\n",
		__func__, src_id, sel, e->texts[sel]);

	p_audio_module->vbc_src[src_id].src_id = src_id;
	p_audio_module->vbc_src[src_id].src_mode = sel;

	ret = dsp_audio_vbc_da_src_set(&p_audio_module->vbc_src[src_id]);
	if (ret != 0)
		pr_err("%s set vbc_da_src failed %d\n", __func__, ret);

	return 0;
}

static int vbc_dg_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int dg_id = mc->shift;

	ucontrol->value.integer.value[0] =
		p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_left;
	ucontrol->value.integer.value[1] =
		p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_right;

	return 0;
}

static int vbc_dg_put(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	u32 val1 = ucontrol->value.integer.value[0],
		val2 = ucontrol->value.integer.value[1];
	int dg_id = mc->shift, ret = 0;

	pr_debug("%s value = %d\n", __func__, val1);

	if (dg_id == OFFLOAD_DG &&
		(val1 > OFFLOAD_DG_MAX || val2 > OFFLOAD_DG_MAX))
		return -EINVAL;
	if ((dg_id == VOICE_VOLUME_DG || dg_id == VOICE_VOLUME_UL_DG
	     || dg_id == VOICE_VOLUME_DL_DG) &&
		(val1 > VOICE_VOLUME_DG_MAX || val2 > VOICE_VOLUME_DG_MAX))
		return -EINVAL;

	p_audio_module->vbc_dg[dg_id].dg_id = dg_id;
	p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_left = val1;
	p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_right = val2;

	ret = dsp_vbc_dg_set(&p_audio_module->vbc_dg[dg_id]);
	if (ret != 0)
		pr_err("%s set vbc_offload_dg_gain failed %d\n", __func__, ret);

	return 0;
}

static int vbc_mixer_sel_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 mixer_id = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->vbc_mixer[mixer_id].mixer_ops;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int vbc_mixer_sel_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 mixer_id = e->reg, sel;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, mixer_id=%d, value=%d, e->texts[]=%s\n",
		__func__, mixer_id, sel, e->texts[sel]);

	p_audio_module->vbc_mixer[mixer_id].mixer_id = mixer_id;
	p_audio_module->vbc_mixer[mixer_id].mixer_ops = sel;

	ret = dsp_audio_vbc_mixer_set(&p_audio_module->vbc_mixer[mixer_id]);
	if (ret != 0)
		pr_err("%s set vbc_mixer failed %d\n", __func__, ret);

	return 0;
}

static int dsp_audio_mux_st_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->vbc_mux_st;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_audio_mux_st_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	int ret, value;

	value = ucontrol->value.integer.value[0];
	pr_debug("%s value = %d\n", __func__, value);

	p_audio_module->vbc_mux_st = value;

	ret = dsp_audio_mux_st_set(value);
	if (ret != 0)
		pr_err("%s set vbc_mux_st failed %d\n", __func__, ret);

	return 0;
}

static int get_da_set_val(const char *text)
{
	int index;

	for (index = 0; index < VBC_OUT_MAX; index++) {
		if (!strcmp(text, vbc_da_mtx_txt[index]))
			return index;
	}

	return -1;
}

static int vbc_da_out_sel_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 da_id = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->vbc_da_out_sel[da_id].vbc_da_out_mtx;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int vbc_da_out_sel_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 da_id = e->reg, sel, set_val;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, da_id=%d, value=%d, e->texts[]=%s\n",
		__func__, da_id, sel, e->texts[sel]);

	p_audio_module->vbc_da_out_sel[da_id].vbc_da_id = da_id;
	p_audio_module->vbc_da_out_sel[da_id].vbc_da_out_mtx = sel;

	set_val = get_da_set_val(e->texts[sel]);
	if (set_val < 0) {
		pr_err("%s get da set val failed %d\n", __func__, set_val);
		return 0;
	}

	ret = dsp_audio_vbc_da_mtx_set(da_id, set_val);
	if (ret != 0)
		pr_err("%s set vbc_da_mtx failed %d\n", __func__, ret);

	return 0;
}

static int get_ad_set_val(const char *text)
{
	int index;

	for (index = 0; index < VBC_IN_MAX; index++) {
		if (!strcmp(text, vbc_ad_mtx_txt[index]))
			return index;
	}

	return -1;
}

static int vbc_ad_in_sel_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ad_id = e->reg;

	ucontrol->value.integer.value[0] =
		p_audio_module->vbc_ad_in_sel[ad_id].vbc_ad_in_mtx;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int vbc_ad_in_sel_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ad_id = e->reg, sel, set_val;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, ad_id=%d, value=%d, e->texts[]=%s\n",
		__func__, ad_id, sel, e->texts[sel]);

	p_audio_module->vbc_ad_in_sel[ad_id].vbc_ad_id = ad_id;
	p_audio_module->vbc_ad_in_sel[ad_id].vbc_ad_in_mtx = sel;

	set_val = get_ad_set_val(e->texts[sel]);
	if (set_val < 0) {
		pr_err("%s get ad set val failed %d\n", __func__, set_val);
		return 0;
	}

	ret = dsp_audio_vbc_ad_mtx_set(ad_id, set_val);
	if (ret != 0)
		pr_err("%s set vbc_ad_mtx failed %d\n", __func__, ret);

	return 0;
}

static int vbc_da_fs_sel_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 da_id = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->vbc_da_fs_sel[da_id];
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int vbc_da_fs_sel_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 da_id = e->reg, sel;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, da_id=%d, value=%d, e->texts[]=%s\n",
		__func__, da_id, sel, e->texts[sel]);

	p_audio_module->vbc_da_fs_sel[da_id] = sel;

	ret = dsp_audio_vbc_da_fs_set(da_id, sel);
	if (ret != 0)
		pr_err("%s set vbc_da_fs failed %d\n", __func__, ret);

	return 0;
}

static int vbc_volume_get(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->vbc_volume;

	return 0;
}

static int vbc_volume_put(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol)
{
	int value;

	value = ucontrol->value.integer.value[0];
	pr_info("%s volume = %d\n", __func__, value);
	p_audio_module->vbc_volume = value;
	dsp_vbc_set_volume(p_audio_module->vbc_volume);

	return value;
}

static int hfvt_tx_src_sel_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 tx_src_id = e->reg;

	ucontrol->value.integer.value[0] =
		p_audio_module->hfvt_tx_src_sel[tx_src_id].tx_src_type;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int hfvt_tx_src_sel_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 tx_src_id = e->reg, sel;
	int ret;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, tx_src_id=%d, value=%d, e->texts[]=%s\n",
		__func__, tx_src_id, sel, e->texts[sel]);

	p_audio_module->hfvt_tx_src_sel[tx_src_id].tx_src_id = tx_src_id;
	p_audio_module->hfvt_tx_src_sel[tx_src_id].tx_src_type = sel;

	ret = dsp_audio_hfvt_tx_src_set(&p_audio_module->hfvt_tx_src_sel[tx_src_id]);
	if (ret != 0)
		pr_err("%s set hfvt_tx_src failed %d\n", __func__, ret);

	return 0;
}

static int hfvt_rx_src_fifo_sel_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ad_id = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->hfvt_rx_src[ad_id].rx_output_fifo;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int hfvt_rx_src_fifo_sel_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ad_id = e->reg, sel;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, ad_id=%d, value=%d, e->texts[]=%s\n",
		__func__, ad_id, sel, e->texts[sel]);

	p_audio_module->hfvt_rx_src[ad_id].rx_output_fifo = sel;

	return 0;
}

static int hfvt_rx_src_in_type_sel_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ad_id = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->hfvt_rx_src[ad_id].rx_src_input_type;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int hfvt_rx_src_in_type_sel_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ad_id = e->reg, sel;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, ad_id=%d, value=%d, e->texts[]=%s\n",
		__func__, ad_id, sel, e->texts[sel]);

	p_audio_module->hfvt_rx_src[ad_id].rx_src_input_type = sel;

	return 0;
}

static int hfvt_rx_src_out_type_sel_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ad_id = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->hfvt_rx_src[ad_id].rx_src_output_type;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int hfvt_rx_src_out_type_sel_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 ad_id = e->reg, sel;

	if (ucontrol->value.integer.value[0] >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sel = ucontrol->value.enumerated.item[0];
	pr_info("%s, ad_id=%d, value=%d, e->texts[]=%s\n",
		__func__, ad_id, sel, e->texts[sel]);

	p_audio_module->hfvt_rx_src[ad_id].rx_src_output_type = sel;

	return 0;
}

static int hfvt_rx_src_enable_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 ad_id = kcontrol->private_value;

	ucontrol->value.integer.value[0] = p_audio_module->hfvt_rx_src[ad_id].en;
	pr_debug("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int hfvt_rx_src_enable_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 ad_id, value;
	int ret;

	ad_id = kcontrol->private_value;
	value = ucontrol->value.enumerated.item[0];
	pr_info("%s ad_id=%d, value=%d", __func__, ad_id, value);

	p_audio_module->hfvt_rx_src[ad_id].vbc_ad_id = ad_id;
	p_audio_module->hfvt_rx_src[ad_id].en = value;

	ret = dsp_audio_hfvt_rx_src_set(&p_audio_module->hfvt_rx_src[ad_id]);
	if (ret != 0)
		pr_err("%s set hfvt_rx_src failed %d\n", __func__, ret);

	return 0;
}

static int vbc_iis_config_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int iis_id = mc->reg;

	ucontrol->value.integer.value[0] =
		p_audio_module->vbc_iis_cfg[iis_id].vbc_iis_cfg;

	return 0;
}

static int vbc_iis_config_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int iis_id = mc->reg;
	u32 value;

	value = ucontrol->value.integer.value[0];
	p_audio_module->vbc_iis_cfg[iis_id].id = iis_id;
	p_audio_module->vbc_iis_cfg[iis_id].vbc_iis_cfg = value;
	pr_info("%s iis_id = %d, config = %d\n", __func__, iis_id, value);

	dsp_vbc_iis_config_set(&p_audio_module->vbc_iis_cfg[iis_id]);

	return value;
}

static int vbc_iis_tx_cfg_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int iis_id = mc->reg;

	ucontrol->value.integer.value[0] =
		p_audio_module->vbc_iis_tx_cfg[iis_id].tx_cfg;

	return 0;
}

static int vbc_iis_tx_cfg_put(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int iis_id = mc->reg;
	u32 value;

	value = ucontrol->value.integer.value[0];
	p_audio_module->vbc_iis_tx_cfg[iis_id].id = iis_id;
	p_audio_module->vbc_iis_tx_cfg[iis_id].tx_cfg = value;
	pr_info("%s iis_id = %d, cfg = %d\n", __func__, iis_id, value);

	dsp_vbc_iis_tx_cfg_set(&p_audio_module->vbc_iis_tx_cfg[iis_id]);

	return value;
}

static int vbc_iis_rx_cfg_get(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int iis_id = mc->reg;

	ucontrol->value.integer.value[0] =
		p_audio_module->vbc_iis_rx_cfg[iis_id].rx_cfg;

	return 0;
}

static int vbc_iis_rx_cfg_put(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int iis_id = mc->reg;
	u32 value;

	value = ucontrol->value.integer.value[0];
	p_audio_module->vbc_iis_rx_cfg[iis_id].id = iis_id;
	p_audio_module->vbc_iis_rx_cfg[iis_id].rx_cfg = value;
	pr_info("%s iis_id = %d, cfg = %d\n", __func__, iis_id, value);

	dsp_vbc_iis_rx_cfg_set(&p_audio_module->vbc_iis_rx_cfg[iis_id]);

	return value;
}

static int vbc_iis_rtx_enable_get(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int iis_id = mc->reg;

	ucontrol->value.integer.value[0] =
		p_audio_module->vbc_iis_rtx_enable_cfg[iis_id].rtx_enable_cfg;

	return 0;
}

static int vbc_iis_rtx_enable_put(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int iis_id = mc->reg;
	u32 value;

	value = ucontrol->value.integer.value[0];
	p_audio_module->vbc_iis_rtx_enable_cfg[iis_id].id = iis_id;
	p_audio_module->vbc_iis_rtx_enable_cfg[iis_id].rtx_enable_cfg = value;
	pr_info("%s iis_id = %d, cfg = %d\n", __func__, iis_id, value);

	return value;
}

static int vbc_iis_tx_sel_get(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e =
		(struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;

	ucontrol->value.integer.value[0] =
		p_audio_module->vbc_iis_tx_sel[id].iis_tx_sel;

	return 0;
}

static int vbc_iis_tx_sel_put(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e =
		(struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;
	u32 value;

	value = ucontrol->value.integer.value[0];
	p_audio_module->vbc_iis_tx_sel[id].id = id;
	p_audio_module->vbc_iis_tx_sel[id].iis_tx_sel = value;
	pr_info("%s iis_id = %d, cfg = %d\n", __func__, id, value);

	dsp_vbc_iis_tx_sel_set(&p_audio_module->vbc_iis_tx_sel[id]);

	return value;
}

static int vbc_iis_rx_sel_get(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e =
		(struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;

	ucontrol->value.integer.value[0] =
		p_audio_module->vbc_iis_rx_sel[id].iis_rx_sel;

	return 0;
}

static int vbc_iis_rx_sel_put(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e =
		(struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;
	u32 value;

	value = ucontrol->value.integer.value[0];
	p_audio_module->vbc_iis_rx_sel[id].id = id;
	p_audio_module->vbc_iis_rx_sel[id].iis_rx_sel = value;
	pr_info("%s iis_id = %d, cfg = %d\n", __func__, id, value);

	dsp_vbc_iis_rx_sel_set(&p_audio_module->vbc_iis_rx_sel[id]);

	return value;
}

static int vbc_iis_src_tx_mode_get(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->vbc_iis_tx_src[id].val;

	return 0;
}

static int vbc_iis_src_tx_mode_put(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;
	int val;

	val = ucontrol->value.integer.value[0];
	if (val >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}
	pr_info("%s, VBC_IIS_SRC%d switch mode to %s\n", __func__, id, e->texts[val]);
	p_audio_module->vbc_iis_tx_src[id].id = id;
	p_audio_module->vbc_iis_tx_src[id].val = val;
	dsp_audio_vbc_iis_src_tx_mode_set(&p_audio_module->vbc_iis_tx_src[id]);

	return 1;
}

static int vbc_iis_src_rx_mode_get(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;

	ucontrol->value.integer.value[0] = p_audio_module->vbc_iis_rx_src[id].val;

	return 0;
}

static int vbc_iis_src_rx_mode_put(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	u32 id = e->reg;
	int val;

	val = ucontrol->value.integer.value[0];
	if (val >= e->items) {
		pr_err("ERR: %s, index outof bounds error\n", __func__);
		return -EINVAL;
	}
	pr_info("%s, VBC_IIS_SRC%d switch mode to %s\n", __func__, id, e->texts[val]);
	p_audio_module->vbc_iis_rx_src[id].id = id;
	p_audio_module->vbc_iis_rx_src[id].val = val;
	dsp_audio_vbc_iis_src_rx_mode_set(&p_audio_module->vbc_iis_rx_src[id]);

	return 1;
}

static int vbc_get_hdr_mode(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->hdr_mode_enable;

	return 0;
}

static int vbc_put_hdr_mode(struct snd_kcontrol *kcontrol,
				    struct snd_ctl_elem_value *ucontrol)
{
	u16 value, hdr_mode;
	int ret;

	value = ucontrol->value.enumerated.item[0];
	p_audio_module->hdr_mode_enable = value;
	hdr_mode = value;

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
			   SND_KCTL_TYPE_DSP_AUD_HDR_SET,
			   -1, SND_VBC_DSP_IO_KCTL_SET,
			   &hdr_mode, sizeof(hdr_mode),
			   AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_warn("Failed to set hdr mode, ret %d\n", ret);

	return ret;
}

static int hifi_dg_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] =
		p_audio_module->hifi_dg.dg_left;
	ucontrol->value.integer.value[1] =
		p_audio_module->hifi_dg.dg_right;

	return 0;
}

static int hifi_dg_put(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct effect_command_t effect_command = { 0 };
	struct audio_effect_volume_param *pValue;
	u32 val1 = ucontrol->value.integer.value[0];
	u32 val2 = ucontrol->value.integer.value[1];
	int ret = 0;

	pr_info("%s: dg_left = %d, dg_right = %d\n", __func__, val1, val2);

	if (val1 > HIFI_DG_MAX || val2 > HIFI_DG_MAX)
		return -EINVAL;

	p_audio_module->hifi_dg.dg_left = val1;
	p_audio_module->hifi_dg.dg_right = val2;

	effect_command.effect_cmd = EFFECT_CMD_SET_PARAM;

	effect_command.effect_type = EFFECT_TYPE_STREAM_PLAYBACK;
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_PLAT_ROUTING_LARK)
	effect_command.effect_type_id = FE_DAI_ID_HIFI_FAST_P;
#else
	pr_err("%s: CONFIG_UNISOC_AUDIO_PLAT_ROUTING_LARK NOT enabled\n", __func__);
	effect_command.effect_type_id = 0;
#endif
	effect_command.effect_id = EFFECT_ID_OFFLOAD_VOLUME;
	effect_command.length = sizeof(struct audio_effect_volume_param);
	pValue = (struct audio_effect_volume_param *)effect_command.value;
	pValue->SD0_left_gain = p_audio_module->hifi_dg.dg_left;
	pValue->SD0_right_gain = p_audio_module->hifi_dg.dg_right;
	pValue->audio_output = 1;

	pr_info("%s, effect_cmd=%d, effec_type = %d, effect_type_id=%d, effect_id=%d, length=%d\n",
		__func__, effect_command.effect_type, effect_command.effect_cmd,
		effect_command.effect_type_id,
		effect_command.effect_id, effect_command.length);
	pr_info("%s, SD0_left_gain = %d, SD0_right_gain = %d\n", __func__,
		pValue->SD0_left_gain, pValue->SD0_right_gain);

	ret = aud_send_cmd(AMSG_CH_EFFECT_CTRL, 0,
			-1, AP_CMD_EFFECT_CTRL,
			&effect_command, sizeof(effect_command),
			AUDIO_SIPC_WAIT_FOREVER);

	return 0;
}

static int vbc_get_dns_mode(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->dns_mode_enable;

	return 0;
}

static int vbc_put_dns_mode(struct snd_kcontrol *kcontrol,
				    struct snd_ctl_elem_value *ucontrol)
{
	u16 value, dns_mode;
	int ret;

	value = ucontrol->value.enumerated.item[0];
	p_audio_module->dns_mode_enable = value;
	dns_mode = value;

	ret = aud_send_cmd(AMSG_CH_VBC_CTL,
			   SND_KCTL_TYPE_DSP_AUD_DNS_SET,
			   -1, SND_VBC_DSP_IO_KCTL_SET,
			   &dns_mode, sizeof(dns_mode),
			   AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_warn("Failed to set dns mode, ret %d\n", ret);

	return ret;
}

static int dsp_voice_volume_ramp_enable_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->voice_volume_ramp_set;
	pr_info("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_voice_volume_ramp_enable_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 value;
	int ret;

	value = ucontrol->value.enumerated.item[0];
	pr_info("%s value = %d\n", __func__, value);

	p_audio_module->voice_volume_ramp_set = value;
	ret = dsp_voice_volume_ramp_set(value);
	if (ret != 0)
		pr_err("%s set voice_volume_ramp_set failed %d\n", __func__, ret);
	return 0;
}

static int dsp_hp_3p_crosstalk_en_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->hp_3p_crosstalk_en;

	return 0;
}

static int dsp_hp_3p_crosstalk_en_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 enable;
	int ret;

	enable = ucontrol->value.enumerated.item[0];
	pr_info("%s enable = %d, gain0=%d, gain1=%d\n", __func__, enable,
		p_audio_module->hp_3p_crosstalk_gain.gain0,
		p_audio_module->hp_3p_crosstalk_gain.gain1);

	p_audio_module->hp_3p_crosstalk_en = enable;
	ret = dsp_hp_crosstalk_en_set(enable);
	if (ret != 0)
		pr_err("%s set hp_3p_crosstalk_en failed %d\n", __func__, ret);

	if (enable) {
		ret = dsp_hp_crosstalk_gain(p_audio_module->hp_3p_crosstalk_gain.gain0,
			p_audio_module->hp_3p_crosstalk_gain.gain1);
		if (ret != 0)
			pr_err("%s enable, set hp_3p_crosstalk_gain failed %d\n",
				__func__, ret);
	} else {
		ret = dsp_hp_crosstalk_gain(0, 0);
		if (ret != 0)
			pr_err("%s disable, set hp_3p_crosstalk_gain failed %d\n",
				__func__, ret);
	}

	return 0;
}

static int dsp_hp_4p_crosstalk_en_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->hp_4p_crosstalk_en;

	return 0;
}

static int dsp_hp_4p_crosstalk_en_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 enable;
	int ret;

	enable = ucontrol->value.enumerated.item[0];
	pr_info("%s enable = %d, gain0=%d, gain1=%d\n", __func__, enable,
		p_audio_module->hp_4p_crosstalk_gain.gain0,
		p_audio_module->hp_4p_crosstalk_gain.gain1);

	p_audio_module->hp_4p_crosstalk_en = enable;
	ret = dsp_hp_crosstalk_en_set(enable);
	if (ret != 0)
		pr_err("%s set hp_4p_crosstalk_en failed %d\n", __func__, ret);

	if (enable) {
		ret = dsp_hp_crosstalk_gain(p_audio_module->hp_4p_crosstalk_gain.gain0,
			p_audio_module->hp_4p_crosstalk_gain.gain1);
		if (ret != 0)
			pr_err("%s enable, set hp_4p_crosstalk_gain failed %d\n",
				__func__, ret);
	} else {
		ret = dsp_hp_crosstalk_gain(0, 0);
		if (ret != 0)
			pr_err("%s disable, set hp_4p_crosstalk_gain failed %d\n",
				__func__, ret);
	}

	return 0;
}

static int dsp_hp_3p_crosstalk_gain_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->hp_3p_crosstalk_gain.gain0;
	ucontrol->value.integer.value[1] = p_audio_module->hp_3p_crosstalk_gain.gain1;

	return 0;
}

static int dsp_hp_3p_crosstalk_gain_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	int val0, val1, ret;

	val0 = ucontrol->value.integer.value[0];
	val1 = ucontrol->value.integer.value[1];
	pr_info("%s, hp_3p_crosstalk_gain, gain0=%d, gain1=%d\n",
		       __func__, val0, val1);
	p_audio_module->hp_3p_crosstalk_gain.gain0 = val0;
	p_audio_module->hp_3p_crosstalk_gain.gain1 = val1;

	ret = dsp_hp_crosstalk_gain(val0, val1);
	if (ret != 0)
		pr_err("%s set hp_3p_crosstalk_gain failed %d\n", __func__, ret);

	return 0;
}

static int dsp_hp_4p_crosstalk_gain_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->hp_4p_crosstalk_gain.gain0;
	ucontrol->value.integer.value[1] = p_audio_module->hp_4p_crosstalk_gain.gain1;

	return 0;
}

static int dsp_hp_4p_crosstalk_gain_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	int val0, val1, ret;

	val0 = ucontrol->value.integer.value[0];
	val1 = ucontrol->value.integer.value[1];
	pr_info("%s, hp_4p_crosstalk_gain, gain0=%d, gain1=%d\n",
		       __func__, val0, val1);
	p_audio_module->hp_4p_crosstalk_gain.gain0 = val0;
	p_audio_module->hp_4p_crosstalk_gain.gain1 = val1;

	ret = dsp_hp_crosstalk_gain(val0, val1);
	if (ret != 0)
		pr_err("%s set hp_4p_crosstalk_gain failed %d\n", __func__, ret);

	return 0;
}

static int vbc_audio_voice_ai2_get(struct snd_kcontrol *kcontrol,
		       struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->audio_voice_ai2_value;
	pr_info("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int vbc_audio_voice_ai2_put(struct snd_kcontrol *kcontrol,
		       struct snd_ctl_elem_value *ucontrol)
{
	u32 value;
	int ret;

	value = ucontrol->value.integer.value[0];
	pr_info("%s value:%d\n", __func__, value);

	p_audio_module->audio_voice_ai2_value = value;
	ret = dsp_vbc_audio_voice_ai2_set(value);
	if (ret != 0)
		pr_err("%s dsp_vbc_audio_voice_ai2_set failed %d\n", __func__, ret);
	return 0;
}

static int aud_dump_type_get(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int dump_type = p_audio_module->aud_dump_type;

	ucontrol->value.integer.value[0] = dump_type;

	return 0;
}

static int aud_dump_type_put(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int value, ret;

	value = ucontrol->value.integer.value[0];
	pr_info("%s value:%d\n", __func__, value);

	p_audio_module->aud_dump_type = value;
	ret = dsp_aud_dump_type_set(value);
	if (ret != 0)
		pr_err("%s aud_dump_type_set failed %d\n", __func__, ret);

	return 0;
}

static int agdsp_reboot_status_get(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int status = p_audio_module->dsp_reboot_st;

	ucontrol->value.integer.value[0] = status;

	return 0;
}

static int agdsp_reboot_status_put(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int status;

	status = ucontrol->value.integer.value[0];
	if (status > 0)
		agdsp_reboot_later_handle();

	p_audio_module->dsp_reboot_st = status;

	return 0;
}

static int audio_bypass_record_effect_get(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int value = p_audio_module->bypass_record_effect;

	ucontrol->value.integer.value[0] = value;

	return 0;
}

static int audio_bypass_record_effect_put(struct snd_kcontrol *kcontrol,
				 struct snd_ctl_elem_value *ucontrol)
{
	int value;

	value = ucontrol->value.integer.value[0];
	pr_info("%s value:%d\n", __func__, value);

	p_audio_module->bypass_record_effect = value;
	dsp_bypass_record_effect(value);

	return 0;
}

static int dsp_voice_volume_ul_enable_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->voice_volume_ul_set;
	pr_info("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_voice_volume_ul_enable_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 value;
	int ret;

	value = ucontrol->value.enumerated.item[0];
	pr_info("%s value = %d\n", __func__, value);

	p_audio_module->voice_volume_ul_set = value;
	ret = dsp_voice_volume_ul_set(value);
	if (ret != 0)
		pr_err("%s set voice_volume_ul_set failed %d\n", __func__, ret);
	return 0;
}

static int dsp_voice_volume_dl_enable_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->voice_volume_dl_set;
	pr_info("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_voice_volume_dl_enable_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 value;
	int ret;

	value = ucontrol->value.enumerated.item[0];
	pr_info("%s value = %d\n", __func__, value);

	p_audio_module->voice_volume_dl_set = value;
	ret = dsp_voice_volume_dl_set(value);
	if (ret != 0)
		pr_err("%s set voice_volume_dl_set failed %d\n", __func__, ret);
	return 0;
}

int bt_offload_paras_get(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_value *ucontrol)
{
	struct soc_bytes_ext *params = (void *)kcontrol->private_value;
	int len, size;

	size = sizeof(struct btenc_param_t);
	len = params->max * sizeof(ucontrol->value.bytes.data[0]);
	if (size > len) {
		pr_err("%s size > len\n", __func__);
		return -EINVAL;
	}
	memcpy(ucontrol->value.bytes.data, &p_audio_module->btenc_para, size);

	return 0;
}

int bt_offload_paras_put(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_value *ucontrol)
{
	struct soc_bytes_ext *params = (void *)kcontrol->private_value;
	int len, size;

	size = sizeof(struct btenc_param_t);
	len = params->max * sizeof(ucontrol->value.bytes.data[0]);
	if (size > len) {
		pr_err("%s size > len\n", __func__);
		return -EINVAL;
	}
	memset(&p_audio_module->btenc_para, 0, size);
	memcpy(&p_audio_module->btenc_para, ucontrol->value.bytes.data, size);
	pr_info("%s bt param, enc_format=%#x\n",
		__func__, p_audio_module->btenc_para.enc_format);

	return 0;
}

/******** AUDIO QUALITY ********/
static int audio_quality_enable_get(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	struct soc_bytes_ext *params = (void *)kcontrol->private_value;
	int len, size;

	pr_info("%s, enter\n", __func__);
	size = sizeof(struct audio_quality_enable_t);
	len = params->max * sizeof(ucontrol->value.bytes.data[0]);
	if (size > len) {
		pr_err("%s size > len\n", __func__);
		return -EINVAL;
	}
	unalign_memcpy(ucontrol->value.bytes.data, &audio_quality.enable, size);
	return 0;
}

static int audio_quality_enable_put(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	struct soc_bytes_ext *params = (void *)kcontrol->private_value;
	struct effect_command_t effect_command = { 0 };
	int len, size;
	int ret;

	pr_info("%s, enter\n", __func__);
	size = sizeof(struct audio_quality_enable_t);
	len = params->max * sizeof(ucontrol->value.bytes.data[0]);
	pr_info("%s, size=%d, len=%d\n", __func__, size, len);
	if (size > len) {
		pr_err("%s, size > len\n", __func__);
		return -EINVAL;
	}

	pr_info("%s, data0=%d, data1=%d, data2=%d, data3=%d, data4=%d, data5=%d, data6=%d, data7=%d\n",
		__func__, ucontrol->value.bytes.data[0], ucontrol->value.bytes.data[1],
		ucontrol->value.bytes.data[2], ucontrol->value.bytes.data[3],
		ucontrol->value.bytes.data[4], ucontrol->value.bytes.data[5],
		ucontrol->value.bytes.data[6], ucontrol->value.bytes.data[7]);

	pr_info("%s, data8=%d, data9=%d, data10=%d, data11=%d\n",
		__func__, ucontrol->value.bytes.data[8], ucontrol->value.bytes.data[9],
		ucontrol->value.bytes.data[10], ucontrol->value.bytes.data[11]);

	unalign_memcpy(&audio_quality.enable, ucontrol->value.bytes.data, size);
	pr_info("%s, type=%d, fe_id=%d, state=%d\n",
		__func__, audio_quality.enable.type, audio_quality.enable.fe_id,
		audio_quality.enable.state);

	if (audio_quality.enable.state)
		effect_command.effect_cmd = EFFECT_CMD_ADD;
	else
		effect_command.effect_cmd = EFFECT_CMD_REMOVE;
	effect_command.effect_type = EFFECT_TYPE_STREAM_PLAYBACK;
	effect_command.effect_type_id = audio_quality.enable.fe_id;
	effect_command.effect_id = audio_quality.enable.type;
	effect_command.length = 0;

	pr_info("%s, effect_cmd=%d, effect_type_id=%d, effect_id=%d, length=%d\n",
		__func__, effect_command.effect_cmd, effect_command.effect_type_id,
		effect_command.effect_id, effect_command.length);

	ret = aud_send_cmd(AMSG_CH_EFFECT_CTRL, 0,
			-1, AP_CMD_EFFECT_CTRL,
			&effect_command, sizeof(effect_command),
			AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set audio_quality_param, ret=%d\n", __func__, ret);

	return 0;
}

static int audio_quality_level_get(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	struct soc_bytes_ext *params = (void *)kcontrol->private_value;
	int len, size;

	pr_info("%s, enter\n", __func__);
	size = sizeof(struct audio_quality_level_t);
	len = params->max * sizeof(ucontrol->value.bytes.data[0]);
	if (size > len) {
		pr_err("%s size > len\n", __func__);
		return -EINVAL;
	}
	unalign_memcpy(ucontrol->value.bytes.data, &audio_quality.level, size);
	return 0;
}

static int audio_quality_level_put(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	struct soc_bytes_ext *params = (void *)kcontrol->private_value;
	struct effect_command_t effect_command = { 0 };
	int len, size;
	int ret;

	pr_info("%s, enter\n", __func__);
	size = sizeof(struct audio_quality_level_t);
	len = params->max * sizeof(ucontrol->value.bytes.data[0]);
	pr_info("%s, size=%d, len=%d\n", __func__, size, len);
	if (size > len) {
		pr_err("%s, size > len\n", __func__);
		return -EINVAL;
	}

	pr_info("%s, data0=%d, data1=%d, data2=%d, data3=%d, data4=%d, data5=%d, data6=%d, data7=%d\n",
		__func__, ucontrol->value.bytes.data[0], ucontrol->value.bytes.data[1],
		ucontrol->value.bytes.data[2], ucontrol->value.bytes.data[3],
		ucontrol->value.bytes.data[4], ucontrol->value.bytes.data[5],
		ucontrol->value.bytes.data[6], ucontrol->value.bytes.data[7]);
	pr_info("%s, data8=%d, data9=%d, data10=%d, data11=%d, data12=%d, data13=%d, data14=%d, data15=%d\n",
		__func__, ucontrol->value.bytes.data[8], ucontrol->value.bytes.data[9],
		ucontrol->value.bytes.data[10], ucontrol->value.bytes.data[11],
		ucontrol->value.bytes.data[12], ucontrol->value.bytes.data[13],
		ucontrol->value.bytes.data[14], ucontrol->value.bytes.data[15]);

	unalign_memcpy(&audio_quality.level, ucontrol->value.bytes.data, size);
	pr_info("%s, type=%d, fe_id=%d, index=%d, value=%d\n",
		__func__, audio_quality.level.type, audio_quality.level.fe_id,
		audio_quality.level.index, audio_quality.level.value);

	effect_command.effect_cmd = EFFECT_CMD_SET_PARAM;
	effect_command.effect_type = EFFECT_TYPE_STREAM_PLAYBACK;
	effect_command.effect_type_id = audio_quality.level.fe_id;
	effect_command.effect_id = audio_quality.level.type;
	effect_command.effect_param_type = AUDIO_QUALITY_PARAM_LEVEL;
	effect_command.length = MAX_AQ_LEVEL_SIZE - MAX_AQ_HEAD_SIZE;
	unalign_memcpy(effect_command.value, &audio_quality.level.index,
			MAX_AQ_LEVEL_SIZE - MAX_AQ_HEAD_SIZE);

	pr_info("%s, effect_cmd=%d, effect_type_id=%d, effect_id=%d, length=%d, effect_param_type=%d\n",
		__func__, effect_command.effect_cmd, effect_command.effect_type_id,
		effect_command.effect_id, effect_command.length, effect_command.effect_param_type);

	ret = aud_send_cmd(AMSG_CH_EFFECT_CTRL, 0,
			-1, AP_CMD_EFFECT_CTRL,
			&effect_command, sizeof(effect_command),
			AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set audio_quality_param, ret %d\n", __func__, ret);

	return 0;
}

static int audio_quality_param_get(struct snd_kcontrol *kcontrol,
	unsigned int __user *bytes, unsigned int len)
{
	int para_size = 0;

	pr_info("%s, enter, len=%u\n", __func__, len);
	para_size = sizeof(struct audio_quality_param_t);
	if (len > para_size) {
		pr_err("%s size > len\n", __func__);
		return -EINVAL;
	}
	if (unalign_copy_to_user(bytes, &audio_quality.param, len)) {
		pr_err("%s: Error: arg protection error\n", __func__);
		return -EACCES;
	}

	return 0;
}

static int audio_quality_param_put(struct snd_kcontrol *kcontrol,
	const unsigned int __user *bytes, unsigned int len)
{
	struct effect_command_t effect_command = { 0 };
	int para_size = 0, header_size = 0, ret = 0;

	pr_info("%s, enter len=%u\n", __func__, len);
	para_size = sizeof(struct audio_quality_param_t);
	header_size  = MAX_AQ_HEAD_SIZE + 4;
	if (len < header_size || len > para_size) {
		pr_err("%s, invalid length\n", __func__);
		return -EINVAL;
	}
	if (unalign_copy_from_user(&audio_quality.param, bytes, len)) {
		pr_err("%s:copy param Error: arg protection error\n", __func__);
		return -EACCES;
	}
	effect_command.effect_cmd = EFFECT_CMD_SET_PARAM;
	effect_command.effect_type = EFFECT_TYPE_STREAM_PLAYBACK;
	effect_command.effect_type_id = audio_quality.param.fe_id;
	effect_command.effect_id = audio_quality.param.type;
	effect_command.effect_param_type = AUDIO_QUALITY_PARAM_WHOLE;
	effect_command.length = audio_quality.param.length;
	if (effect_command.length > sizeof(effect_command.value)) {
		pr_err("%s, length too long %u %lu\n", __func__,
			effect_command.length, sizeof(effect_command.value));
		return -EINVAL;
	}
	unalign_memcpy(effect_command.value, audio_quality.param.data, audio_quality.param.length);
	pr_info("%s, effect_cmd=%d, effect_type_id(fe_id)=%d, effect_id=%d, length=%d, effect_param_type=%d\n",
		__func__, effect_command.effect_cmd, effect_command.effect_type_id,
		effect_command.effect_id, effect_command.length, effect_command.effect_param_type);
	pr_info("%s, value0=0x%x, value1=0x%x, value2=0x%x, value3=0x%x\n",
		__func__, effect_command.value[0], effect_command.value[1],
		effect_command.value[2], effect_command.value[3]);

	ret = aud_send_cmd(AMSG_CH_EFFECT_CTRL, 0,
			-1, AP_CMD_EFFECT_CTRL,
			&effect_command, sizeof(effect_command),
			AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0) {
		pr_err("%s, Failed to set audio_quality_param, ret=%d\n", __func__, ret);
		return -EPIPE;
	}
	pr_info("%s() is done and exit\n", __func__);

	return 0;
}

static int audio_quality_param_acquire_get(struct snd_kcontrol *kcontrol,
	unsigned int __user *bytes, unsigned int len)
{
	int para_size = 0;

	pr_info("%s, enter len=%u\n", __func__, len);
	para_size = sizeof(struct audio_quality_param_t);
	if (len > para_size) {
		pr_err("%s len invalid\n", __func__);
		return -EINVAL;
	}
	if (unalign_copy_to_user(bytes, &audio_quality.param_acquire,  len)) {
		pr_err("%s: Error: arg protection error\n", __func__);
		return -EACCES;
	}

	pr_info("%s() is done and exit\n", __func__);
	return 0;
}

static int audio_quality_param_acquire_put(struct snd_kcontrol *kcontrol,
	const unsigned int __user *bytes, unsigned int len)
{
	//todo malloc effect_commmand
	struct effect_command_t effect_command = { 0 };
	int para_size = 0, header_size = 0, ret = 0;

	pr_info("%s, enter, len=%u\n", __func__, len);
	para_size = sizeof(struct audio_quality_param_t);
	header_size = MAX_AQ_HEAD_SIZE + 4;
	if (len < header_size || len > para_size) {
		pr_err("%s, length is invalid\n", __func__);
		return -EINVAL;
	}

	if (unalign_copy_from_user(&audio_quality.param_acquire, bytes, len)) {
		pr_err("%s:copy param  Error: arg protection error\n", __func__);
		return -EACCES;
	}
	effect_command.effect_cmd = EFFECT_CMD_GET_PARAM;
	effect_command.effect_type = EFFECT_TYPE_STREAM_PLAYBACK;
	effect_command.effect_type_id = audio_quality.param_acquire.fe_id;
	effect_command.effect_id = audio_quality.param_acquire.type;
	effect_command.effect_param_type = AUDIO_QUALITY_PARAM_WHOLE;
	effect_command.length = audio_quality.param_acquire.length;

	if (effect_command.length > sizeof(effect_command.value)) {
		pr_err("%s, length too long\n", __func__);
		return -EINVAL;
	}
	unalign_memcpy(effect_command.value, audio_quality.param_acquire.data,
			audio_quality.param_acquire.length);
	pr_info("%s, effect_cmd=%d, effect_type_id(fe_id)=%d, effect_id=%d, length=%d, effect_param_type=%d\n",
		__func__, effect_command.effect_cmd, effect_command.effect_type_id,
		effect_command.effect_id, effect_command.length, effect_command.effect_param_type);
	pr_info("%s, value0=0x%x, value1=0x%x, value2=0x%x, value3=0x%x\n",
		__func__, effect_command.value[0], effect_command.value[1],
		effect_command.value[2], effect_command.value[3]);

	ret = aud_send_cmd_result(AMSG_CH_EFFECT_CTRL, 0, -1,
		AP_CMD_EFFECT_CTRL,
		&effect_command, sizeof(effect_command),
		&effect_command, AUDIO_SIPC_WAIT_FOREVER);
	if (ret != 0) {
		pr_err("%s: aud_send_cmd_result failed\n", __func__);
		return -EPIPE;
	}

	unalign_memcpy(audio_quality.param_acquire.data, effect_command.value,
			audio_quality.param_acquire.length);
	pr_info("%s, value0=0x%x, value1=0x%x, value2=0x%x, value3=0x%x\n",
		__func__, effect_command.value[0], effect_command.value[1],
		effect_command.value[2], effect_command.value[3]);
	pr_info("%s() is done and exit\n", __func__);

	return 0;
}

/******** DOLBY ********/
static const char *const dolby_input_type_sel_txt[] = {
	[AUDIO_INPUT_TYPE_DDP] = TO_STRING(AUDIO_INPUT_TYPE_DDP),
	[AUDIO_INPUT_TYPE_AAC] = TO_STRING(AUDIO_INPUT_TYPE_AAC),
	[AUDIO_INPUT_TYPE_MAT] = TO_STRING(AUDIO_INPUT_TYPE_MAT),
	[AUDIO_INPUT_TYPE_PCM] = TO_STRING(AUDIO_INPUT_TYPE_PCM),
	[AUDIO_INPUT_TYPE_AC4] = TO_STRING(AUDIO_INPUT_TYPE_AC4),
	[AUDIO_INPUT_TYPE_MLP] = TO_STRING(AUDIO_INPUT_TYPE_MLP),
};

static const struct soc_enum dolby_input_enum =
	SPRD_MODULE_KCTL_ENUM(0, AUDIO_INPUT_TYPE_CNT_MAX, dolby_input_type_sel_txt);

static int audio_dolby_input_type_get(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = audio_dolby.input_type;

	return 0;
}

static int audio_dolby_input_type_put(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	int ret = 0;
	int type;

	type = ucontrol->value.integer.value[0];
	if (type >= texts->items) {
		pr_err("ERR: %s,index outof bounds error\n", __func__);
		return -EINVAL;
	}
	pr_info("%s, type = %s\n", __func__, dolby_input_type_sel_txt[type]);

	audio_dolby.input_type = type;
	ret = aud_send_cmd(AMSG_CH_DOLBY_CTRL, SND_KCTRL_DOLBY_INPUT_TYPE,
		-1, AP_CMD_DOLBY_CTRL,
		&type, sizeof(type),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set audio_dolby_priv.input_type, ret=%d\n", __func__, ret);

	return ret;
}

static const char *const dolby_output_type_sel_txt[] = {
	[AUDIO_OUTPUT_TYPE_DDP] = TO_STRING(AUDIO_OUTPUT_TYPE_DDP),
	[AUDIO_OUTPUT_TYPE_MAT] = TO_STRING(AUDIO_OUTPUT_TYPE_MAT),
	[AUDIO_OUTPUT_TYPE_DD] = TO_STRING(AUDIO_OUTPUT_TYPE_DD),
	[AUDIO_OUTPUT_TYPE_DAP_SPEAKER] = TO_STRING(AUDIO_OUTPUT_TYPE_DAP_SPEAKER),
	[AUDIO_OUTPUT_TYPE_PCM_2_0] = TO_STRING(AUDIO_OUTPUT_TYPE_PCM_2_0),
	[AUDIO_OUTPUT_TYPE_DDP_LEGACY] = TO_STRING(AUDIO_OUTPUT_TYPE_DDP_LEGACY),
};

static const struct soc_enum dolby_output_enum =
	SPRD_MODULE_KCTL_ENUM(0, AUDIO_OUTPUT_TYPE_CNT_MAX, dolby_output_type_sel_txt);

static int audio_dolby_output_type_get(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = audio_dolby.output_type;

	return 0;
}

static int audio_dolby_output_type_put(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	int ret = 0;
	int type;

	type = ucontrol->value.integer.value[0];
	if (type >= texts->items) {
		pr_err("ERR: %s,index outof bounds error\n", __func__);
		return -EINVAL;
	}
	pr_info("%s, type = %s\n", __func__, dolby_output_type_sel_txt[type]);

	audio_dolby.output_type = type;
	ret = aud_send_cmd(AMSG_CH_DOLBY_CTRL, SND_KCTRL_DOLBY_OUTPUT_TYPE,
		-1, AP_CMD_DOLBY_CTRL,
		&type, sizeof(type),
		AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set audio_dolby_priv.output_type, ret=%d\n", __func__, ret);

	return ret;
}

static int audio_dolby_volume_get(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = audio_dolby.volume;

	return 0;
}

static int audio_dolby_volume_put(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	int ret = 0;
	int volume;

	volume = ucontrol->value.integer.value[0];
	pr_info("%s, volume=%d\n", __func__, volume);

	if (volume < MAX_DOLBY_VOLUME) {
		audio_dolby.volume = volume;
		ret = aud_send_cmd(AMSG_CH_EFFECT_CTRL, SND_KCTRL_DOLBY_VOLUME,
			-1, AP_CMD_DOLBY_CTRL,
			&volume, sizeof(volume),
			AUDIO_SIPC_WAIT_FOREVER);
		if (ret < 0)
			pr_err("%s, Failed to set audio_dolby.volume, ret=%d\n", __func__, ret);
	}

	return ret;
}

static const char *const digital_output_type_sel_txt[] = {
	[DIGITAL_OUTPUT_TYPE_PCM] = TO_STRING(DIGITAL_OUTPUT_TYPE_PCM),
	[DIGITAL_OUTPUT_TYPE_RAW] = TO_STRING(DIGITAL_OUTPUT_TYPE_RAW),
};

static const struct soc_enum digital_output_enum =
	SPRD_MODULE_KCTL_ENUM(0, DIGITAL_OUTPUT_TYPE_CNT_MAX, digital_output_type_sel_txt);

static int audio_digital_output_type_get(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = audio_dolby.digital_type;

	return 0;
}

static int audio_digital_output_type_put(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	int ret = 0;
	int type;

	type = ucontrol->value.integer.value[0];
	if (type >= texts->items) {
		pr_err("ERR: %s,index outof bounds error\n", __func__);
		return -EINVAL;
	}
	pr_info("%s, type = %s\n", __func__, digital_output_type_sel_txt[type]);

	audio_dolby.digital_type = type;

	return ret;
}

/******** AUDIO PARAM ********/
static int vbc_profile_set(void *data, int profile_type, int mode)
{
	struct vbc_profile *p_profile_setting = &(p_audio_module->vbc_profile_setting);
	int ret;

	ret = aud_send_block_param(AMSG_CH_EFFECT_BY_RESERVE_MEM, mode, -1,
		SND_VBC_DSP_IO_SHAREMEM_SET, profile_type, data,
		p_profile_setting->hdr[profile_type].len_mode,
				   AUDIO_SIPC_WAIT_FOREVER);

	if (ret < 0)
		return -EIO;

	return 0;
}

static const char * const sprd_profile_name[] = {
	"audio_structure", "dsp_vbc", "cvs", "dsp_smartamp",
};

const char *vbc_get_profile_name(int profile_id)
{
	return sprd_profile_name[profile_id];
}

const size_t vbc_get_profile_name_len(int profile_id)
{
	return strlen(sprd_profile_name[profile_id]);
}

static void vbc_profile_try_apply(int profile_id)
{
	struct vbc_profile *p_profile_setting = &(p_audio_module->vbc_profile_setting);
	void *data;
	u32 mode_offset;

	pr_info("%s, profile_id:%d\n",
		       __func__, profile_id);
	mode_offset =
		(p_profile_setting->now_mode[profile_id] >> 24) & 0xff;
	mutex_lock(&(p_audio_module->load_mutex));
	/* get profile data wanted */
	data = (void *)((u8 *)(p_profile_setting->data[profile_id])
			+ p_profile_setting->hdr[profile_id].len_mode *
			mode_offset);
	pr_info("now_mode[%d]=%d,mode=%u, mode_offset=%u\n",
		       profile_id, p_profile_setting->now_mode[profile_id],
		       (p_profile_setting->now_mode[profile_id] >> 16) & 0xff,
		       mode_offset);
	/* update the para*/
	vbc_profile_set(data, profile_id,
			p_profile_setting->now_mode[profile_id]);

	mutex_unlock(&(p_audio_module->load_mutex));
}

int vbc_profile_loading(struct snd_soc_component *codec, int profile_id)
{
	int ret;
	const u8 *fw_data;
	//struct firmware fw;
	const struct firmware *fw;
	int offset;
	int len;
	struct vbc_profile *p_profile_setting = &(p_audio_module->vbc_profile_setting);

	pr_info("%s %s\n", __func__, vbc_get_profile_name(profile_id));
	mutex_lock(&(p_audio_module->load_mutex));
	p_profile_setting->is_loading[profile_id] = 1;

	/* request firmware for AUDIO profile */
	memset(p_audio_module->firmware_path, 0, sizeof(p_audio_module->firmware_path));
	//strcpy(p_audio_module->firmware_path, AUDIO_FIRMWARE_PATH_BASE);
	//strcat(p_audio_module->firmware_path, vbc_get_profile_name(profile_id));
	//ret = audio_load_firmware_data(&fw, &p_audio_module->firmware_path[0]);
	strscpy(p_audio_module->firmware_path, vbc_get_profile_name(profile_id),
		vbc_get_profile_name_len(profile_id));
	ret = request_firmware(&fw, &p_audio_module->firmware_path[0], codec->dev);
	if (ret) {
		pr_err("%s load firmware %s fail %d\n", __func__,
			   vbc_get_profile_name(profile_id), ret);
		mutex_unlock(&(p_audio_module->load_mutex));
		return ret;
	}

	fw_data = fw->data;
	unalign_memcpy(&p_profile_setting->hdr[profile_id], fw_data,
			   sizeof(p_profile_setting->hdr[profile_id]));
	pr_debug("&p_profile_setting->hdr[profile_id(%d)]",
			   profile_id);
	pr_debug(" =%#lx,phys=%#lx\n",
			   (unsigned long)&p_profile_setting->hdr[profile_id],
			   (unsigned long)
			   virt_to_phys(&p_profile_setting->hdr[profile_id]));
	if (strncmp
		(p_profile_setting->hdr[profile_id].magic,
		 VBC_PROFILE_FIRMWARE_MAGIC_ID,
		 VBC_PROFILE_FIRMWARE_MAGIC_LEN)) {
		pr_err("ERR:Firmware %s magic error!\n",
			   vbc_get_profile_name(profile_id));
		ret = -EINVAL;
		goto profile_out;
	}

	offset = sizeof(struct vbc_fw_header);
	len = p_profile_setting->hdr[profile_id].num_mode *
		p_profile_setting->hdr[profile_id].len_mode;
	if (p_profile_setting->data[profile_id] == NULL) {
		p_profile_setting->data[profile_id] = kzalloc(len, GFP_KERNEL);
		if (p_profile_setting->data[profile_id] == NULL) {
			ret = -ENOMEM;
			goto profile_out;
		}
	}

	if (len > (fw->size - offset))
		len = fw->size - offset;
	unalign_memcpy(p_profile_setting->data[profile_id],
			   fw_data + offset, len);
	pr_debug("p_profile_setting->data[profile_id (%d)]",
			   profile_id);

	pr_debug(" =%#lx,phys=%#lx\n",
			   (unsigned long)p_profile_setting->data[profile_id],
			   (unsigned long)
			   virt_to_phys(p_profile_setting->data[profile_id]));
	ret = 0;
	goto profile_out;

profile_out:

	//audio_release_firmware_data(&fw);
	release_firmware(fw);
	mutex_unlock(&(p_audio_module->load_mutex));
	pr_info("%s, return %i\n", __func__, ret);

	return ret;
}

static int vbc_profile_load_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct vbc_profile *p_profile_setting = &(p_audio_module->vbc_profile_setting);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int profile_idx = mc->reg - SND_VBC_PROFILE_START;

	ucontrol->value.integer.value[0] =
		p_profile_setting->is_loading[profile_idx];

	return 0;
}

static int vbc_profile_load_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	int ret;
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int profile_idx = mc->reg - SND_VBC_PROFILE_START;

	ret = ucontrol->value.integer.value[0];

	pr_debug("%s %s, %s\n",
			   __func__, vbc_get_profile_name(profile_idx),
			   (ret == 1) ? "load" : "idle");
	if (ret == 1)
		ret = vbc_profile_loading(codec, profile_idx);

	return ret;
}

static int vbc_profile_get(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	struct vbc_profile *p_profile_setting = &(p_audio_module->vbc_profile_setting);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int profile_idx = mc->reg - SND_VBC_PROFILE_START;

	ucontrol->value.integer.value[0] =
		p_profile_setting->now_mode[profile_idx];

	return 0;
}

static int vbc_profile_put(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	u32 ret;
	struct vbc_profile *p_profile_setting = &(p_audio_module->vbc_profile_setting);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	int profile_idx = mc->reg - SND_VBC_PROFILE_START;
	u32 mode_max_offset;
	u32 current_offset;

	mode_max_offset = p_profile_setting->hdr[profile_idx].num_mode;

	ret = ucontrol->value.integer.value[0];
	current_offset = ((ret >> 24) & 0xff);
	pr_info("%s %s, value=%#x,",
		       __func__, vbc_get_profile_name(profile_idx), ret);
	pr_info(" current_offset=%d, mode_max_offset=%d\n",
		       current_offset, mode_max_offset);
	/*
	 * value of now_mode:
	 * 16bit, 8bit , 8bit
	 * ((offset<<24)|(param_id<<16)|dsp_case)
	 * offset : bit 24-31
	 * param_id: 16-23
	 * dsp_case: 0-15
	 */
	if (current_offset < mode_max_offset)
		p_profile_setting->now_mode[profile_idx] = ret;

	if (p_profile_setting->data[profile_idx])
		vbc_profile_try_apply(profile_idx);

	return ret;
}

/******** EFFECT TEST ********/
static int audio_effect_enable_get(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	pr_info("%s, enter\n", __func__);
	ucontrol->value.integer.value[0] = audio_effect.state;
	return 0;
}

static int audio_effect_enable_put(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	struct effect_command_t effect_command = { 0 };
	int ret;

	pr_info("%s, enter\n", __func__);
	audio_effect.state = ucontrol->value.enumerated.item[0];
	if (audio_effect.state)
		effect_command.effect_cmd = EFFECT_CMD_ADD;
	else
		effect_command.effect_cmd = EFFECT_CMD_REMOVE;
	effect_command.effect_type = EFFECT_TYPE_STREAM_PLAYBACK;
	effect_command.effect_type_id = audio_effect.setting.fe_id;
	effect_command.effect_id = audio_effect.setting.type;
	effect_command.length = 0;

	pr_info("%s, effect_cmd=%d, effect_type_id=%d, effect_id=%d, length=%d\n",
		__func__, effect_command.effect_cmd, effect_command.effect_type_id,
		effect_command.effect_id, effect_command.length);

	ret = aud_send_cmd(AMSG_CH_EFFECT_CTRL, 0,
			-1, AP_CMD_EFFECT_CTRL,
			&effect_command, sizeof(effect_command),
			AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set audio_quality_param, ret=%d\n", __func__, ret);

	return 0;
}

static int audio_effect_volume_param_get(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	struct soc_bytes_ext *params = (void *)kcontrol->private_value;
	int len, size;

	pr_info("%s, enter\n", __func__);
	size = sizeof(struct audio_effect_volume);
	len = params->max * sizeof(ucontrol->value.bytes.data[0]);
	if (size > len) {
		pr_err("%s size > len\n", __func__);
		return -EINVAL;
	}
	unalign_memcpy(ucontrol->value.bytes.data, &effect_volume, size);
	return 0;
}

static int audio_effect_volume_param_put(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	struct soc_bytes_ext *params = (void *)kcontrol->private_value;
	struct effect_command_t effect_command = { 0 };
	struct audio_effect_volume_param *pValue;
	int len, size;
	int ret;

	pr_info("%s, enter\n", __func__);
	size = sizeof(struct audio_effect_volume);
	len = params->max * sizeof(ucontrol->value.bytes.data[0]);

	pr_info("%s, size=%d, len=%d\n", __func__, size, len);
	if (size > len) {
		pr_err("%s, size > len\n", __func__);
		return -EINVAL;
	}
	unalign_memcpy(&effect_volume, ucontrol->value.bytes.data, size);

	pr_info("%s, data0=%d, data1=%d, data2=%d, data3=%d, data4=%d, data5=%d, data6=%d, data7=%d\n",
		__func__, ucontrol->value.bytes.data[0], ucontrol->value.bytes.data[1],
		ucontrol->value.bytes.data[2], ucontrol->value.bytes.data[3],
		ucontrol->value.bytes.data[4], ucontrol->value.bytes.data[5],
		ucontrol->value.bytes.data[6], ucontrol->value.bytes.data[7]);
	pr_info("%s, data8=%d, data9=%d, data10=%d, data11=%d, data12=%d, data13=%d, data14=%d, data15=%d\n",
		__func__, ucontrol->value.bytes.data[8], ucontrol->value.bytes.data[9],
		ucontrol->value.bytes.data[10], ucontrol->value.bytes.data[11],
		ucontrol->value.bytes.data[12], ucontrol->value.bytes.data[13],
		ucontrol->value.bytes.data[14], ucontrol->value.bytes.data[15]);

	effect_command.effect_cmd = EFFECT_CMD_SET_PARAM;
	effect_command.effect_type = effect_volume.effect_type;
	effect_command.effect_type_id = effect_volume.fe_id;
	effect_command.effect_id = effect_volume.effect_id;
	effect_command.length = sizeof(struct audio_effect_volume_param);
	pValue = (struct audio_effect_volume_param *)effect_command.value;
	pValue->SD0_left_gain = effect_volume.left_vol;
	pValue->SD0_right_gain = effect_volume.right_vol;
	pValue->audio_output = 1;   // set 1 for test

	pr_info("%s, effect_cmd=%d, effec_type = %d, effect_type_id=%d, effect_id=%d, length=%d\n",
		__func__, effect_command.effect_type, effect_command.effect_cmd,
		effect_command.effect_type_id,
		effect_command.effect_id, effect_command.length);
	pr_info("%s, SD0_left_gain = %d, SD0_right_gain = %d\n", __func__,
		pValue->SD0_left_gain, pValue->SD0_right_gain);

	ret = aud_send_cmd(AMSG_CH_EFFECT_CTRL, 0,
			-1, AP_CMD_EFFECT_CTRL,
			&effect_command, sizeof(effect_command),
			AUDIO_SIPC_WAIT_FOREVER);
	if (ret < 0)
		pr_err("%s, Failed to set audio_quality_param, ret=%d\n", __func__, ret);

	return 0;
}

static int dsp_audio_aec_enable_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{

	ucontrol->value.integer.value[0] = p_audio_module->audio_aec_set;
	pr_info("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_audio_aec_enable_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 value;
	int ret;

	value = ucontrol->value.enumerated.item[0];
	pr_info("%s value = %d\n", __func__, value);

	p_audio_module->audio_aec_set = value;
	ret = dsp_audio_aec_set(value);
	if (ret != 0)
		pr_err("%s set audio_aec_set failed %d\n", __func__, ret);
	return 0;
}

static int dsp_audio_ns_enable_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->audio_ns_set;
	pr_info("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_audio_ns_enable_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 value;
	int ret;

	value = ucontrol->value.enumerated.item[0];
	pr_info("%s value = %d\n", __func__, value);

	p_audio_module->audio_ns_set = value;
	ret = dsp_audio_ns_set(value);
	if (ret != 0)
		pr_err("%s set audio_ns_set failed %d\n", __func__, ret);
	return 0;
}

static int audio_stream_playback_mute_get(struct snd_kcontrol *kcontrol,
			    struct snd_ctl_elem_value *ucontrol)
{
	return 0;
}

static int dsp_sw_mute_set(int fe_dai_id, int stream, int mute)
{
	struct effect_command_t effect_command = { 0 };
	struct audio_effect_mute_param *pValue;
	int ret = 0;

	pr_info("%s: fe_dai_id = %d, stream = %d, mute = %d\n",
		__func__, fe_dai_id, stream, mute);

	effect_command.effect_cmd = EFFECT_CMD_SET_PARAM;
	if (stream == SNDRV_PCM_STREAM_PLAYBACK)
		effect_command.effect_type = EFFECT_TYPE_STREAM_PLAYBACK;
	else
		effect_command.effect_type = EFFECT_TYPE_STREAM_RECORD;
	effect_command.effect_type_id = fe_dai_id;
	effect_command.effect_id = EFFECT_ID_MUTE;
	effect_command.length = sizeof(struct audio_effect_mute_param);
	pValue = (struct audio_effect_mute_param *)effect_command.value;
	pValue->mute_enable = mute;
	/* bit0: left channel, bit1: right channel */
	pValue->mute_mask = 0x3;
	/* 0x3c = 60: step is 6db */
	pValue->mute_speed = 0x3c;

	pr_info("%s, effect_cmd=%d, type=%d, type_id=%d, effect_id=%d, length=%d\n",
		__func__, effect_command.effect_cmd, effect_command.effect_type,
		effect_command.effect_type_id, effect_command.effect_id,
		effect_command.length);

	ret = aud_send_cmd(AMSG_CH_EFFECT_CTRL, 0,
			-1, AP_CMD_EFFECT_CTRL,
			&effect_command, sizeof(effect_command),
			AUDIO_SIPC_WAIT_FOREVER);
	return ret;
}

static int audio_stream_playback_mute_put(struct snd_kcontrol *kcontrol,
		       struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_card *card = snd_kcontrol_chip(kcontrol);
	int pcm_id, mute, fe_dai_id, mdg_id;
	int ret;

	pcm_id = (int)ucontrol->value.bytes.data[0];
	mute = (int)ucontrol->value.bytes.data[4];

	fe_dai_id = pcm_id_to_fe_id(card, pcm_id);
	if (fe_dai_id == -1) {
		pr_err("%s: can not convert pcm_id(%d) to fe dai id\n", __func__, pcm_id);
		return 0;
	}

	pr_info("%s: pcm_id = %d, fe_dai_id = %d, mute = %s\n", __func__,
		pcm_id, fe_dai_id, mute ? "true" : "false");

	/* check if support hw mute */
	mdg_id = fe_id_to_mdg_id(fe_dai_id);
	/* dsp sw stream mute */
	if (mdg_id == -1) {
		if (check_support_sw_mute(fe_dai_id))
			return dsp_sw_mute_set(fe_dai_id, SNDRV_PCM_STREAM_PLAYBACK, mute);
		pr_err("%s: dsp sw mute not support this fe (%d)\n", __func__, fe_dai_id);
	/* ap01/23/fm/hifi/uss use hw mute */
	} else {
		pr_info("%s mdg_id=%d, en = %d, step = %u", __func__, mdg_id, mute, 700);

		p_audio_module->vbc_mdg[mdg_id].mdg_id = mdg_id;
		p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_ctl = mute;
		p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_step = 700;

		if (mdg_id == VBC_FM_MDG)
			ret = dsp_audio_vbc_fm_mdg_enable_set(mdg_id, mute);
		else
			ret = dsp_audio_vbc_mdg_enable_set(mdg_id, mute, 700);
		if (ret != 0)
			pr_err("%s set vbc_mdg_enable failed %d\n", __func__, ret);

		if (mdg_id == VBC_AP01_MDG || mdg_id == VBC_AP23_MDG)
			mdelay(5);
	}

	return 0;
}

static int dsp_fm_type_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	u32 value;
	int ret;

	value = ucontrol->value.integer.value[0];
	if (value >= texts->items) {
		pr_err("ERR: %s,index outof bounds error\n", __func__);
		return -EINVAL;
	}

	value = ucontrol->value.enumerated.item[0];
	pr_info("%s value = %s\n", __func__, fm_type_sel_txt[value]);

	p_audio_module->fm_type_sel = value;
	ret = dsp_fm_type_set(value);
	if (ret != 0)
		pr_err("%s set dsp_fm_type failed %d\n", __func__, ret);
	return 0;
}

static int dsp_fm_type_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->fm_type_sel;
	pr_info("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int vts_mic_type_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	u32 value;

	value = ucontrol->value.integer.value[0];
	if (value >= texts->items) {
		pr_err("ERR: %s,index outof bounds error\n", __func__);
		return -EINVAL;
	}

	value = ucontrol->value.enumerated.item[0];
	pr_info("%s value = %s\n", __func__, vts_mic_type_sel_txt[value]);

	p_audio_module->vts_mic_type_sel = value;

	return 0;
}

static int vts_mic_type_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->vts_mic_type_sel;
	pr_info("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int vts_proc_in_ch_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->proc_in_channels_num;

	return 0;
}

static int vts_proc_in_ch_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 value;
	int ret;

	value = ucontrol->value.integer.value[0];

	p_audio_module->proc_in_channels_num = value;
	ret = dsp_proc_in_ch_set(value);

	return 0;
}

static int vts_proc_out_ch_get(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->proc_out_channels_num;

	return 0;
}

static int vts_proc_out_ch_put(struct snd_kcontrol *kcontrol,
				struct snd_ctl_elem_value *ucontrol)
{
	u32 value;
	int ret;

	value = ucontrol->value.integer.value[0];

	p_audio_module->proc_out_channels_num = value;
	ret = dsp_proc_out_ch_set(value);

	return 0;
}

static int dsp_hfvt_rx_ch_sel_get(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = p_audio_module->ch_type_sel;
	pr_info("%s value = %ld\n", __func__, ucontrol->value.integer.value[0]);

	return 0;
}

static int dsp_hfvt_rx_ch_sel_put(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	u32 value;
	int ret;

	if (ucontrol->value.integer.value[0] >= texts->items ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	value = ucontrol->value.integer.value[0];
	pr_info("%s value = %s\n", __func__, hfvt_rx_ch_type_txt[value]);

	p_audio_module->ch_type_sel = value;
	ret = dsp_ch_type_set(value);
	if (ret != 0)
		pr_err("%s set dsp_ch_type_set failed %d\n", __func__, ret);

	return 0;
}

static int audio_stream_capture_mute_get(struct snd_kcontrol *kcontrol,
			    struct snd_ctl_elem_value *ucontrol)
{
	return 0;
}

static int audio_stream_capture_mute_put(struct snd_kcontrol *kcontrol,
		       struct snd_ctl_elem_value *ucontrol)
{
	// not support yet

	return 0;
}

static void audio_module_proc_write(struct snd_info_entry *entry,
			   struct snd_info_buffer *buffer)
{
	char line[64];
	int32_t type, fe_id, value0, value1, value2, value3;
	int ret;

	while (!snd_info_get_line(buffer, line, sizeof(line))) {
		ret = audio_sscanf_s(line, "%d %d %d %d %d %d", &type, &fe_id,
			&value0, &value1, &value2, &value3);
		if (ret < 0) {
			pr_err("%s, sscanf error\n", __func__);
			break;
		} else if (ret != 6) {
			continue;
		}

		pr_info("%s, type:%d, fe_id:%d, value0:%d, value1:%d, value2:%d, value3:%d\n",
			__func__, type, fe_id, value0, value1, value2, value3);

		audio_effect.setting.type = type;
		audio_effect.setting.fe_id = fe_id;
		audio_effect.volume.left0 = value0;
		audio_effect.volume.right0 = value1;
		audio_effect.volume.left1 = value2;
		audio_effect.volume.right1 = value3;
	}
}

static void audio_module_proc_read(struct snd_info_entry *entry,
			  struct snd_info_buffer *buffer)
{
	pr_info("%s, not supported yet\n", __func__);
}

static void audio_module_proc_init(struct snd_card *card)
{
	struct snd_info_entry *entry;

	if (!snd_card_proc_new(card, "audio_module", &entry))
		snd_info_set_text_ops(entry, card, audio_module_proc_read);
	entry->c.text.write = audio_module_proc_write;
	entry->mode |= 0200;
}

static const DECLARE_TLV_DB_SCALE(dg_tlv, -9450, 150, 1);
static const DECLARE_TLV_DB_SCALE(mdg_tlv, -9450, 150, 1);

static struct snd_kcontrol_new audio_effect_controls[] = {
	/* AUDIO QUALITY */
	SND_SOC_BYTES_EXT("Audio Quality Enable", MAX_AQ_ENABLE_SIZE,
		audio_quality_enable_get, audio_quality_enable_put),
	SND_SOC_BYTES_EXT("Audio Quality Level", MAX_AQ_LEVEL_SIZE,
		audio_quality_level_get, audio_quality_level_put),
	SND_SOC_BYTES_TLV("Audio Quality Param", MAX_AQ_PARAM_SIZE,
		audio_quality_param_get, audio_quality_param_put),
	SND_SOC_BYTES_EXT("Effect Volume Param", MAX_EFFECT_VOLUME_SIZE,
		audio_effect_volume_param_get, audio_effect_volume_param_put),
	/* DOLBY */
	SOC_ENUM_EXT("Audio Dolby Input Type", dolby_input_enum,
		audio_dolby_input_type_get, audio_dolby_input_type_put),
	SOC_ENUM_EXT("Audio Dolby Output Type", dolby_output_enum,
		audio_dolby_output_type_get, audio_dolby_output_type_put),
	SOC_SINGLE_EXT("Audio Dolby Volume",
		SND_SOC_NOPM, 0,
		MAX_DOLBY_VOLUME, 0,
		audio_dolby_volume_get, audio_dolby_volume_put),
	SND_SOC_BYTES_TLV("Audio Quality Param Acquire", MAX_AQ_PARAM_SIZE,
		audio_quality_param_acquire_get, audio_quality_param_acquire_put),
	SOC_ENUM_EXT("Audio Digital Output Type", digital_output_enum,
		audio_digital_output_type_get, audio_digital_output_type_put),

	/* EFFECT TEST */
	SOC_SINGLE_BOOL_EXT("Effect Enable", 0,
		audio_effect_enable_get, audio_effect_enable_put),
};

static const DECLARE_TLV_DB_SCALE(offload_dg_tlv, 0, 150, 1);
static const DECLARE_TLV_DB_SCALE(hifi_dg_tlv, 0, 150, 1);
static const DECLARE_TLV_DB_SCALE(voice_volume_dg_tlv, 0, 150, 1);
static const DECLARE_TLV_DB_SCALE(hpg_tlv, -9450, 150, 0);

static struct snd_kcontrol_new audio_module_controls[] = {
	/* PARAM */
	SOC_SINGLE_EXT("Audio Structure Profile Update",
		SND_VBC_PROFILE_AUDIO_STRUCTURE, 0,
		2, 0,
		vbc_profile_load_get, vbc_profile_load_put),
	SOC_SINGLE_EXT("DSP VBC Profile Update",
		SND_VBC_PROFILE_DSP, 0,
		2, 0,
		vbc_profile_load_get, vbc_profile_load_put),
	SOC_SINGLE_EXT("CVS Profile Update",
		SND_VBC_PROFILE_NXP, 0,
		2, 0,
		vbc_profile_load_get, vbc_profile_load_put),
	SOC_SINGLE_EXT("DSP SMARTAMP Update",
		SND_VBC_PROFILE_IVS_SMARTPA, 0,
		2, 0,
		vbc_profile_load_get, vbc_profile_load_put),
	SOC_SINGLE_EXT("Audio Structure Profile Select",
		SND_VBC_PROFILE_AUDIO_STRUCTURE, 0,
		VBC_PROFILE_CNT_MAX, 0,
		vbc_profile_get, vbc_profile_put),
	SOC_SINGLE_EXT("DSP VBC Profile Select",
		SND_VBC_PROFILE_DSP, 0,
		VBC_PROFILE_CNT_MAX, 0,
		vbc_profile_get, vbc_profile_put),
	SOC_SINGLE_EXT("NXP Profile Select",
		SND_VBC_PROFILE_NXP, 0,
		VBC_PROFILE_CNT_MAX, 0,
		vbc_profile_get, vbc_profile_put),
	SOC_SINGLE_EXT("DSP FFSMARTAMP Select",
		SND_VBC_PROFILE_IVS_SMARTPA, 0,
		VBC_PROFILE_CNT_MAX, 0,
		vbc_profile_get, vbc_profile_put),

	/*CALL MUTE*/
	SOC_ENUM_EXT("VBC_UL_MUTE",
		vbc_call_mute_enum[VBC_UL_MUTE],
		vbc_call_mute_get, vbc_call_mute_put),
	SOC_ENUM_EXT("VBC_DL_MUTE",
		vbc_call_mute_enum[VBC_DL_MUTE],
		vbc_call_mute_get, vbc_call_mute_put),

	/* VOICE CAPTURE */
	SOC_ENUM_EXT("VBC_DSP_VOICE_CAPTURE_TYPE",
		dsp_voice_capture_enum,
		vbc_voice_capture_type_get, vbc_voice_capture_type_put),
	/* VOICE PCM PLAYBACK */
	SOC_ENUM_EXT("VBC_DSP_VOICE_PCM_PLAY_MODE",
		dsp_voice_pcm_play_enum,
		vbc_voice_pcm_play_mode_get, vbc_voice_pcm_play_mode_put),

	/* AUDIO ZOOM */
	SOC_SINGLE_BOOL_EXT("AUDIO_ZOOM_ST", 0,
		dsp_audio_zoom_st_get, dsp_audio_zoom_st_put),
	SOC_SINGLE_EXT("AUDIO_ZOOM_RATIO",
		SND_SOC_NOPM, 0, MAX_32_BIT, 0,
		dsp_audio_zoom_ratio_get, dsp_audio_zoom_ratio_put),
	SND_SOC_BYTES_EXT("AUDIO_ZOOM_FOCUS", 20,
		dsp_audio_zoom_focus_get, dsp_audio_zoom_focus_put),
	SOC_SINGLE_BOOL_EXT("AUDIO_ZOOM_FOCUS_ST", 0,
		dsp_audio_zoom_focus_st_get, dsp_audio_zoom_focus_st_put),
	SOC_SINGLE_BOOL_EXT("AUDIO_3D_CAP_ST", 0,
		dsp_audio_3d_cap_st_get, dsp_audio_3d_cap_st_put),

	/* IVSENCE & SMARTAMP */
	SOC_ENUM_EXT("IVSENCE_FUNC_DSP", ivsence_enum,
		     vbc_get_ivsence_func, vbc_put_ivsence_func),
	SOC_SINGLE_EXT("AUDIO_SMARTAMP_SPK",
		SND_SOC_NOPM, 0, MAX_32_BIT, 0,
		dsp_audio_smartamp_spk_get, dsp_audio_smartamp_spk_put),
	SOC_SINGLE_BOOL_EXT("AUDIO_ISC_SMARTAMP_SWITCH", 0,
		isc_smartamp_switch_get, isc_smartamp_switch_put),

	/* LOOPBACK */
	SOC_SINGLE_EXT("VBC_DSP_LOOPBACK_ARM_RATE",
		SND_SOC_NOPM, 0,
		MAX_32_BIT, 0,
		vbc_loopback_amr_rate_get,
		vbc_loopback_amr_rate_put),
	SOC_SINGLE_EXT("VBC_DSP_LOOPBACK_VOICE_FMT",
		SND_SOC_NOPM, 0,
		MAX_32_BIT, 0,
		vbc_loopback_voice_fmt_get,
		vbc_loopback_voice_fmt_put),
	SOC_SINGLE_EXT("VBC_DSP_LOOPBACK_LOOP_MODE", SND_SOC_NOPM, 0,
		MAX_32_BIT, 0,
		vbc_loopback_loop_mode_get,
		vbc_loopback_loop_mode_put),
	SOC_ENUM_EXT("VBC_DSP_LOOPBACK_TYPE",
		dsp_loopback_enum,
		vbc_loopback_type_get, vbc_loopback_type_put),

	/* VBC MUX DA/AD */
	SOC_ENUM_EXT("VBC_MUX_DA0_SEL", vbc_mux_da_sel_enum[0],
		vbc_mux_da_sel_get, vbc_mux_da_sel_put),
	SOC_ENUM_EXT("VBC_MUX_DA1_SEL", vbc_mux_da_sel_enum[1],
		vbc_mux_da_sel_get, vbc_mux_da_sel_put),
	SOC_ENUM_EXT("VBC_MUX_DA2_SEL", vbc_mux_da_sel_enum[2],
		vbc_mux_da_sel_get, vbc_mux_da_sel_put),
	SOC_ENUM_EXT("VBC_MUX_DA3_SEL", vbc_mux_da_sel_enum[3],
		vbc_mux_da_sel_get, vbc_mux_da_sel_put),
	SOC_ENUM_EXT("VBC_MUX_AD0_SEL", vbc_mux_ad_sel_enum[0],
		vbc_mux_ad_sel_get, vbc_mux_ad_sel_put),
	SOC_ENUM_EXT("VBC_MUX_AD1_SEL", vbc_mux_ad_sel_enum[1],
		vbc_mux_ad_sel_get, vbc_mux_ad_sel_put),
	SOC_ENUM_EXT("VBC_MUX_AD2_SEL", vbc_mux_ad_sel_enum[2],
		vbc_mux_ad_sel_get, vbc_mux_ad_sel_put),
	SOC_ENUM_EXT("VBC_MUX_AD3_SEL", vbc_mux_ad_sel_enum[3],
		vbc_mux_ad_sel_get, vbc_mux_ad_sel_put),
	SOC_ENUM_EXT("VBC_MUX_AD4_SEL", vbc_mux_ad_sel_enum[4],
		vbc_mux_ad_sel_get, vbc_mux_ad_sel_put),
	SOC_ENUM_EXT("VBC_MUX_AD5_SEL", vbc_mux_ad_sel_enum[5],
		vbc_mux_ad_sel_get, vbc_mux_ad_sel_put),

	/* VBC PLAYBACK & CAPTURE SELECT */
	SOC_ENUM_EXT("VBC_PLAYBACK_SEL", vbc_playback_sel_enum,
		vbc_playback_sel_get, vbc_playback_sel_put),
	SOC_ENUM_EXT("VBC_CAPTURE_SEL", vbc_capture_sel_enum,
		vbc_capture_sel_get, vbc_capture_sel_put),
	SOC_ENUM_EXT("VBC_AP01_Route_SEL", vbc_ap_route_sel_enum[0],
		vbc_ap_route_sel_get, vbc_ap_route_sel_put),
	SOC_ENUM_EXT("VBC_AP23_Route_SEL", vbc_ap_route_sel_enum[1],
		vbc_ap_route_sel_get, vbc_ap_route_sel_put),

	/* SYS IIS MUX */
	SOC_ENUM_EXT("SYS_IIS0", vbc_sys_iis_enum[SYS_IIS0],
		     sys_iis_sel_get, sys_iis_sel_put),
	SOC_ENUM_EXT("SYS_IIS1", vbc_sys_iis_enum[SYS_IIS1],
		     sys_iis_sel_get, sys_iis_sel_put),
	SOC_ENUM_EXT("SYS_IIS2", vbc_sys_iis_enum[SYS_IIS2],
		     sys_iis_sel_get, sys_iis_sel_put),
	SOC_ENUM_EXT("SYS_IIS3", vbc_sys_iis_enum[SYS_IIS3],
		     sys_iis_sel_get, sys_iis_sel_put),
	SOC_ENUM_EXT("SYS_IIS4", vbc_sys_iis_enum[SYS_IIS4],
		     sys_iis_sel_get, sys_iis_sel_put),
	SOC_ENUM_EXT("SYS_IIS5", vbc_sys_iis_enum[SYS_IIS5],
		     sys_iis_sel_get, sys_iis_sel_put),

	/* VBC FM UNMDG STEP */
	SOC_SINGLE_EXT("VBC_FM_MDG_STEP",
		VBC_FM_MDG, 0, MAX_32_BIT, 0,
		dsp_audio_fm_mdg_step_get, dsp_audio_fm_mdg_step_put),
	SOC_SINGLE_BOOL_EXT("VBC_FM_UNMUTE_SMOOTH", VBC_FM_MDG,
		dsp_audio_fm_mdg_enable_get, dsp_audio_fm_mdg_enable_put),

	/* VBC MDG ENABLE */
	SOC_DOUBLE_R_EXT_TLV("VBC_DA0_MDG1_SET",
			     0, 1, VBC_DA0_MDG1, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_DA0_MDG2_SET",
			     0, 1, VBC_DA0_MDG2, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_DA0_MDG3_SET",
			     0, 1, VBC_DA0_MDG3, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_DA0_MDG4_SET",
			     0, 1, VBC_DA0_MDG4, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_DA1_MDG1_SET",
			     0, 1, VBC_DA1_MDG1, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_DA1_MDG2_SET",
			     0, 1, VBC_DA1_MDG2, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_DA1_MDG3_SET",
			     0, 1, VBC_DA1_MDG3, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_DA1_MDG4_SET",
			     0, 1, VBC_DA1_MDG4, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_ULTRASOUND_MDG_SET",
			     0, 1, VBC_ULTRASOUND_MDG, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_HIFI_MDG_SET",
			     0, 1, VBC_HIFI_MDG, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_AP01_MDG_SET",
			     0, 1, VBC_AP01_MDG, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_AP23_MDG_SET",
			     0, 1, VBC_AP23_MDG, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VBC_ST_MDG_SET",
			     0, 1, VBC_ST_MDG, MDG_STP_MAX_VAL, 0,
			     dsp_audio_mdg_enable_get,
			     dsp_audio_mdg_enable_put, mdg_tlv),

	/* VBC SRC */
	SOC_ENUM_EXT("VBC_DA0_SRC_SEL", vbc_da_src_sel_enum[0],
		vbc_da_src_sel_get, vbc_da_src_sel_put),
	SOC_ENUM_EXT("VBC_DA1_SRC_SEL", vbc_da_src_sel_enum[1],
		vbc_da_src_sel_get, vbc_da_src_sel_put),
	SOC_ENUM_EXT("VBC_DA3_SRC_SEL", vbc_da_src_sel_enum[2],
		vbc_da_src_sel_get, vbc_da_src_sel_put),
	SOC_ENUM_EXT("VBC_DA7_SRC_SEL", vbc_da_src_sel_enum[3],
		vbc_da_src_sel_get, vbc_da_src_sel_put),

	/* VBC DG GAIN */
	SOC_DOUBLE_R_EXT_TLV("LARK VBC DAC0 DG Set",
		0, 1, VBC_DA0_DG, DA_DG_MAX_VAL, 0,
		vbc_dg_get, vbc_dg_put, dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("LARK VBC DAC1 DG Set",
		0, 1, VBC_DA1_DG, DA_DG_MAX_VAL, 0,
		vbc_dg_get, vbc_dg_put, dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("LARK VBC FM DG Set",
		0, 1, VBC_DA6_FM_DG, FM_ST_DG_MAX_VAL, 0,
		vbc_dg_get, vbc_dg_put, dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("LARK VBC ST DG Set",
		0, 1, VBC_DA7_ST_DG, FM_ST_DG_MAX_VAL, 0,
		vbc_dg_get, vbc_dg_put, dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("LARK VBC ADC0 DG Set",
		0, 1, VBC_AD0_DG, AD_DG_MAX_VAL, 0,
		vbc_dg_get, vbc_dg_put, dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("LARK VBC ADC1 DG Set",
		0, 1, VBC_AD1_DG, AD_DG_MAX_VAL, 0,
		vbc_dg_get, vbc_dg_put, dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("LARK VBC ADC2 DG Set",
		0, 1, VBC_AD2_DG, AD_DG_MAX_VAL, 0,
		vbc_dg_get, vbc_dg_put, dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("LARK VBC ADC3 DG Set",
		0, 1, VBC_AD3_DG, AD_DG_MAX_VAL, 0,
		vbc_dg_get, vbc_dg_put, dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("LARK VBC ADC4 DG Set",
		0, 1, VBC_AD4_DG, AD_DG_MAX_VAL, 0,
		vbc_dg_get, vbc_dg_put, dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("LARK VBC ADC5 DG Set",
		0, 1, VBC_AD5_DG, AD_DG_MAX_VAL, 0,
		vbc_dg_get, vbc_dg_put, dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("OFFLOAD DG Set",
		0, 1, OFFLOAD_DG, OFFLOAD_DG_MAX, 0,
		vbc_dg_get, vbc_dg_put, offload_dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("HIFI DG Set",
		0, 1, 0, HIFI_DG_MAX, 0,
		hifi_dg_get, hifi_dg_put, hifi_dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VOICE VOLUME DG Set",
		0, 1, VOICE_VOLUME_DG, VOICE_VOLUME_DG_MAX, 0,
		vbc_dg_get, vbc_dg_put, voice_volume_dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VOICE VOLUME UL DG Set",
		0, 1, VOICE_VOLUME_UL_DG, VOICE_VOLUME_DG_MAX, 0,
		vbc_dg_get, vbc_dg_put, voice_volume_dg_tlv),
	SOC_DOUBLE_R_EXT_TLV("VOICE VOLUME DL DG Set",
		0, 1, VOICE_VOLUME_DL_DG, VOICE_VOLUME_DG_MAX, 0,
		vbc_dg_get, vbc_dg_put, voice_volume_dg_tlv),

	/* VBC MIXER */
	SOC_ENUM_EXT("VBC_DA0_MIXER0", vbc_mixer_sel_enum[0],
		vbc_mixer_sel_get, vbc_mixer_sel_put),
	SOC_ENUM_EXT("VBC_DA0_MIXER1", vbc_mixer_sel_enum[1],
		vbc_mixer_sel_get, vbc_mixer_sel_put),
	SOC_ENUM_EXT("VBC_DA1_MIXER0", vbc_mixer_sel_enum[2],
		vbc_mixer_sel_get, vbc_mixer_sel_put),
	SOC_ENUM_EXT("VBC_DA1_MIXER1", vbc_mixer_sel_enum[3],
		vbc_mixer_sel_get, vbc_mixer_sel_put),
	SOC_ENUM_EXT("VBC_FM_MIXER", vbc_mixer_sel_enum[4],
		vbc_mixer_sel_get, vbc_mixer_sel_put),
	SOC_ENUM_EXT("VBC_ST_MIXER", vbc_mixer_sel_enum[5],
		vbc_mixer_sel_get, vbc_mixer_sel_put),

	/* VBC MUX Side Tone */
	SOC_SINGLE_EXT("VBC_MUX_ST",
		SND_SOC_NOPM, 0, MAX_32_BIT, 0,
		dsp_audio_mux_st_get, dsp_audio_mux_st_put),

	/* VBC DA OUT SEL */
	SOC_ENUM_EXT("VBC_DA0_OUT_SEL", vbc_da_mtx_sel_enum[0],
		vbc_da_out_sel_get, vbc_da_out_sel_put),
	SOC_ENUM_EXT("VBC_DA1_OUT_SEL", vbc_da_mtx_sel_enum[1],
		vbc_da_out_sel_get, vbc_da_out_sel_put),
	SOC_ENUM_EXT("VBC_DA2_OUT_SEL", vbc_da_mtx_sel_enum[2],
		vbc_da_out_sel_get, vbc_da_out_sel_put),
	SOC_ENUM_EXT("VBC_DA3_OUT_SEL", vbc_da_mtx_sel_enum[3],
		vbc_da_out_sel_get, vbc_da_out_sel_put),
	SOC_ENUM_EXT("VBC_DA4_OUT_SEL", vbc_da_mtx_sel_enum[4],
		vbc_da_out_sel_get, vbc_da_out_sel_put),
	SOC_ENUM_EXT("VBC_DA5_OUT_SEL", vbc_da_mtx_sel_enum[5],
		vbc_da_out_sel_get, vbc_da_out_sel_put),
	SOC_ENUM_EXT("VBC_DA6_OUT_SEL", vbc_da_mtx_sel_enum[6],
		vbc_da_out_sel_get, vbc_da_out_sel_put),
	SOC_ENUM_EXT("VBC_DA7_OUT_SEL", vbc_da_mtx_sel_enum[7],
		vbc_da_out_sel_get, vbc_da_out_sel_put),

	/* VBC AD IN SEL */
	SOC_ENUM_EXT("VBC_AD0_IN_SEL", vbc_ad_in_sel_enum[0],
		vbc_ad_in_sel_get, vbc_ad_in_sel_put),
	SOC_ENUM_EXT("VBC_AD1_IN_SEL", vbc_ad_in_sel_enum[1],
		vbc_ad_in_sel_get, vbc_ad_in_sel_put),
	SOC_ENUM_EXT("VBC_AD2_IN_SEL", vbc_ad_in_sel_enum[2],
		vbc_ad_in_sel_get, vbc_ad_in_sel_put),
	SOC_ENUM_EXT("VBC_AD3_IN_SEL", vbc_ad_in_sel_enum[3],
		vbc_ad_in_sel_get, vbc_ad_in_sel_put),
	SOC_ENUM_EXT("VBC_AD4_IN_SEL", vbc_ad_in_sel_enum[4],
		vbc_ad_in_sel_get, vbc_ad_in_sel_put),
	SOC_ENUM_EXT("VBC_AD5_IN_SEL", vbc_ad_in_sel_enum[5],
		vbc_ad_in_sel_get, vbc_ad_in_sel_put),
	SOC_ENUM_EXT("VBC_AD6_IN_SEL", vbc_ad_in_sel_enum[6],
		vbc_ad_in_sel_get, vbc_ad_in_sel_put),
	SOC_ENUM_EXT("VBC_AD7_IN_SEL", vbc_ad_in_sel_enum[7],
		vbc_ad_in_sel_get, vbc_ad_in_sel_put),

	/* VBC DA FS SEL */
	SOC_ENUM_EXT("VBC_DA0_FS_SEL", vbc_da_fs_sel_enum[0],
		vbc_da_fs_sel_get, vbc_da_fs_sel_put),
	SOC_ENUM_EXT("VBC_DA1_FS_SEL", vbc_da_fs_sel_enum[1],
		vbc_da_fs_sel_get, vbc_da_fs_sel_put),
	SOC_ENUM_EXT("VBC_DA2_FS_SEL", vbc_da_fs_sel_enum[2],
		vbc_da_fs_sel_get, vbc_da_fs_sel_put),
	SOC_ENUM_EXT("VBC_DA3_FS_SEL", vbc_da_fs_sel_enum[3],
		vbc_da_fs_sel_get, vbc_da_fs_sel_put),
	SOC_ENUM_EXT("VBC_DA4_FS_SEL", vbc_da_fs_sel_enum[4],
		vbc_da_fs_sel_get, vbc_da_fs_sel_put),
	SOC_ENUM_EXT("VBC_DA5_FS_SEL", vbc_da_fs_sel_enum[5],
		vbc_da_fs_sel_get, vbc_da_fs_sel_put),
	SOC_ENUM_EXT("VBC_DA6_FS_SEL", vbc_da_fs_sel_enum[6],
		vbc_da_fs_sel_get, vbc_da_fs_sel_put),
	SOC_ENUM_EXT("VBC_DA7_FS_SEL", vbc_da_fs_sel_enum[7],
		vbc_da_fs_sel_get, vbc_da_fs_sel_put),

	/* VBC VOLUME */
	SOC_SINGLE_EXT("VBC_VOLUME", SND_SOC_NOPM, 0,
		       MAX_32_BIT, 0,
		       vbc_volume_get, vbc_volume_put),

	/* HFVT TX SRC SEL */
	SOC_ENUM_EXT("HFVT_TX_SRC0", hfvt_tx_src_sel_enum[0],
		hfvt_tx_src_sel_get, hfvt_tx_src_sel_put),
	SOC_ENUM_EXT("HFVT_TX_SRC1", hfvt_tx_src_sel_enum[1],
		hfvt_tx_src_sel_get, hfvt_tx_src_sel_put),

	/*************************************************/
	/* usage of hfifo_vt rx kcontrol:                */
	/* 1. set output fifo, input type, output type   */
	/* 2. set rx src en (must be set last.)          */
	/*************************************************/
	/* 1. HFVT RX SRC OUTPUT FIFO SEL */
	SOC_ENUM_EXT("HFVT_AD0_SRC_FIFO_SEL", hfvt_rx_src_fifo_sel_enum[0],
		hfvt_rx_src_fifo_sel_get, hfvt_rx_src_fifo_sel_put),
	SOC_ENUM_EXT("HFVT_AD1_SRC_FIFO_SEL", hfvt_rx_src_fifo_sel_enum[1],
		hfvt_rx_src_fifo_sel_get, hfvt_rx_src_fifo_sel_put),
	SOC_ENUM_EXT("HFVT_AD2_SRC_FIFO_SEL", hfvt_rx_src_fifo_sel_enum[2],
		hfvt_rx_src_fifo_sel_get, hfvt_rx_src_fifo_sel_put),
	SOC_ENUM_EXT("HFVT_AD3_SRC_FIFO_SEL", hfvt_rx_src_fifo_sel_enum[3],
		hfvt_rx_src_fifo_sel_get, hfvt_rx_src_fifo_sel_put),
	SOC_ENUM_EXT("HFVT_AD4_SRC_FIFO_SEL", hfvt_rx_src_fifo_sel_enum[4],
		hfvt_rx_src_fifo_sel_get, hfvt_rx_src_fifo_sel_put),
	SOC_ENUM_EXT("HFVT_AD5_SRC_FIFO_SEL", hfvt_rx_src_fifo_sel_enum[5],
		hfvt_rx_src_fifo_sel_get, hfvt_rx_src_fifo_sel_put),

	/* 2. HFVT RX SRC INPUT TYPE SEL */
	SOC_ENUM_EXT("HFVT_AD0_SRC_IN_TYPE_SEL", hfvt_rx_src_in_type_sel_enum[0],
		hfvt_rx_src_in_type_sel_get, hfvt_rx_src_in_type_sel_put),
	SOC_ENUM_EXT("HFVT_AD1_SRC_IN_TYPE_SEL", hfvt_rx_src_in_type_sel_enum[1],
		hfvt_rx_src_in_type_sel_get, hfvt_rx_src_in_type_sel_put),
	SOC_ENUM_EXT("HFVT_AD2_SRC_IN_TYPE_SEL", hfvt_rx_src_in_type_sel_enum[2],
		hfvt_rx_src_in_type_sel_get, hfvt_rx_src_in_type_sel_put),
	SOC_ENUM_EXT("HFVT_AD3_SRC_IN_TYPE_SEL", hfvt_rx_src_in_type_sel_enum[3],
		hfvt_rx_src_in_type_sel_get, hfvt_rx_src_in_type_sel_put),
	SOC_ENUM_EXT("HFVT_AD4_SRC_IN_TYPE_SEL", hfvt_rx_src_in_type_sel_enum[4],
		hfvt_rx_src_in_type_sel_get, hfvt_rx_src_in_type_sel_put),
	SOC_ENUM_EXT("HFVT_AD5_SRC_IN_TYPE_SEL", hfvt_rx_src_in_type_sel_enum[5],
		hfvt_rx_src_in_type_sel_get, hfvt_rx_src_in_type_sel_put),

	/* 3. HFVT RX SRC OUTPUT TYPE SEL */
	SOC_ENUM_EXT("HFVT_AD0_SRC_OUT_TYPE_SEL", hfvt_rx_src_out_type_sel_enum[0],
		hfvt_rx_src_out_type_sel_get, hfvt_rx_src_out_type_sel_put),
	SOC_ENUM_EXT("HFVT_AD1_SRC_OUT_TYPE_SEL", hfvt_rx_src_out_type_sel_enum[1],
		hfvt_rx_src_out_type_sel_get, hfvt_rx_src_out_type_sel_put),
	SOC_ENUM_EXT("HFVT_AD2_SRC_OUT_TYPE_SEL", hfvt_rx_src_out_type_sel_enum[2],
		hfvt_rx_src_out_type_sel_get, hfvt_rx_src_out_type_sel_put),
	SOC_ENUM_EXT("HFVT_AD3_SRC_OUT_TYPE_SEL", hfvt_rx_src_out_type_sel_enum[3],
		hfvt_rx_src_out_type_sel_get, hfvt_rx_src_out_type_sel_put),
	SOC_ENUM_EXT("HFVT_AD4_SRC_OUT_TYPE_SEL", hfvt_rx_src_out_type_sel_enum[4],
		hfvt_rx_src_out_type_sel_get, hfvt_rx_src_out_type_sel_put),
	SOC_ENUM_EXT("HFVT_AD5_SRC_OUT_TYPE_SEL", hfvt_rx_src_out_type_sel_enum[5],
		hfvt_rx_src_out_type_sel_get, hfvt_rx_src_out_type_sel_put),

	/* 4. HFVT RX SRC EN */
	SOC_SINGLE_BOOL_EXT("HFVT_AD0_SRC_ENABLE", VBC_AD0,
		hfvt_rx_src_enable_get, hfvt_rx_src_enable_put),
	SOC_SINGLE_BOOL_EXT("HFVT_AD1_SRC_ENABLE", VBC_AD1,
		hfvt_rx_src_enable_get, hfvt_rx_src_enable_put),
	SOC_SINGLE_BOOL_EXT("HFVT_AD2_SRC_ENABLE", VBC_AD2,
		hfvt_rx_src_enable_get, hfvt_rx_src_enable_put),
	SOC_SINGLE_BOOL_EXT("HFVT_AD3_SRC_ENABLE", VBC_AD3,
		hfvt_rx_src_enable_get, hfvt_rx_src_enable_put),
	SOC_SINGLE_BOOL_EXT("HFVT_AD4_SRC_ENABLE", VBC_AD4,
		hfvt_rx_src_enable_get, hfvt_rx_src_enable_put),
	SOC_SINGLE_BOOL_EXT("HFVT_AD5_SRC_ENABLE", VBC_AD5,
		hfvt_rx_src_enable_get, hfvt_rx_src_enable_put),
	/* end of hfifo_vt rx src */

	/* VBC IIS CONFIG */
	SOC_SINGLE_EXT("VBC_IIS0_CONFIG", VBC_IIS0, 0,
		MAX_32_BIT, 0,
		vbc_iis_config_get, vbc_iis_config_put),
	SOC_SINGLE_EXT("VBC_IIS2_CONFIG", VBC_IIS2, 0,
		MAX_32_BIT, 0,
		vbc_iis_config_get, vbc_iis_config_put),

	/* VBC IIS TX CONFIG */
	SOC_SINGLE_EXT("VBC_IIS0_TX_CONFIG", VBC_IIS0, 0,
		MAX_32_BIT, 0,
		vbc_iis_tx_cfg_get, vbc_iis_tx_cfg_put),
	SOC_SINGLE_EXT("VBC_IIS2_TX_CONFIG", VBC_IIS2, 0,
		MAX_32_BIT, 0,
		vbc_iis_tx_cfg_get, vbc_iis_tx_cfg_put),

	/* VBC IIS RX CONFIG */
	SOC_SINGLE_EXT("VBC_IIS0_RX_CONFIG", VBC_IIS0, 0,
		MAX_32_BIT, 0,
		vbc_iis_rx_cfg_get, vbc_iis_rx_cfg_put),
	SOC_SINGLE_EXT("VBC_IIS2_RX_CONFIG", VBC_IIS2, 0,
		MAX_32_BIT, 0,
		vbc_iis_rx_cfg_get, vbc_iis_rx_cfg_put),

	/* VBC IIS RTX ENABLE CONFIG */
	SOC_SINGLE_EXT("VBC_IIS0_RTX_ENABLE_CONFIG", VBC_IIS0, 0,
		MAX_32_BIT, 0,
		vbc_iis_rtx_enable_get, vbc_iis_rtx_enable_put),
	SOC_SINGLE_EXT("VBC_IIS2_RTX_ENABLE_CONFIG", VBC_IIS2, 0,
		MAX_32_BIT, 0,
		vbc_iis_rtx_enable_get, vbc_iis_rtx_enable_put),

	/* VBC IIS TX SELECT CONFIG */
	SOC_ENUM_EXT("VBC_IIS0_TX_SEL", vbc_iis_tx_enum[VBC_IIS0],
		vbc_iis_tx_sel_get, vbc_iis_tx_sel_put),
	SOC_ENUM_EXT("VBC_IIS2_TX_SEL", vbc_iis_tx_enum[VBC_IIS2],
		vbc_iis_tx_sel_get, vbc_iis_tx_sel_put),

	/* VBC IIS RX SELECT CONFIG */
	SOC_ENUM_EXT("VBC_IIS0_RX_SEL", vbc_iis_rx_enum[VBC_IIS0],
		vbc_iis_rx_sel_get, vbc_iis_rx_sel_put),
	SOC_ENUM_EXT("VBC_IIS2_RX_SEL", vbc_iis_rx_enum[VBC_IIS2],
		vbc_iis_rx_sel_get, vbc_iis_rx_sel_put),

	/* VBC IIS SRC */
	SOC_ENUM_EXT("VBC_SRC_BT_DAC", vbc_iis_src_tx_enum[VBC_IIS_SRC0],
		vbc_iis_src_tx_mode_get, vbc_iis_src_tx_mode_put),
	SOC_ENUM_EXT("VBC_SRC_BT_ADC", vbc_iis_src_rx_enum[VBC_IIS_SRC0],
		vbc_iis_src_rx_mode_get, vbc_iis_src_rx_mode_put),

	/* VBC HDR MODE */
	SOC_SINGLE_BOOL_EXT("hdr_mode_en", 0,
			    vbc_get_hdr_mode, vbc_put_hdr_mode),

	/* HEADSET_DNS_MODE */
	SOC_SINGLE_BOOL_EXT("HEADSET_DNS_MODE", 0,
			    vbc_get_dns_mode, vbc_put_dns_mode),

	SOC_SINGLE_BOOL_EXT("VOICE VOLUME RAMP SET", 0,
		dsp_voice_volume_ramp_enable_get, dsp_voice_volume_ramp_enable_put),

	/* audio nec & ns */
	SOC_SINGLE_BOOL_EXT("AUDIO_AEC_SET", 0,
		dsp_audio_aec_enable_get, dsp_audio_aec_enable_put),
	SOC_SINGLE_BOOL_EXT("AUDIO_NS_SET", 0,
		dsp_audio_ns_enable_get, dsp_audio_ns_enable_put),

	/* HP_CROSSTALK */
	SOC_SINGLE_BOOL_EXT("HP_3P_CROSSTALK_EN", 0,
			    dsp_hp_3p_crosstalk_en_get, dsp_hp_3p_crosstalk_en_put),
	SOC_SINGLE_BOOL_EXT("HP_4P_CROSSTALK_EN", 0,
			    dsp_hp_4p_crosstalk_en_get, dsp_hp_4p_crosstalk_en_put),
	SOC_DOUBLE_R_EXT_TLV("HP_3P_CROSSTALK_GAIN",
			     0, 1, 0, MIXERDG_MAX_VAL, 0,
			     dsp_hp_3p_crosstalk_gain_get,
			     dsp_hp_3p_crosstalk_gain_put, hpg_tlv),
	SOC_DOUBLE_R_EXT_TLV("HP_4P_CROSSTALK_GAIN",
			     0, 1, 0, MIXERDG_MAX_VAL, 0,
			     dsp_hp_4p_crosstalk_gain_get,
			     dsp_hp_4p_crosstalk_gain_put, hpg_tlv),

	/* AI NR */
	SOC_SINGLE_EXT("VOICE_AI_NR_MODE",
		       SND_SOC_NOPM, 0,
		       MAX_32_BIT, 0,
		       vbc_audio_voice_ai2_get,
		       vbc_audio_voice_ai2_put),

	/* stream mute */
	SND_SOC_BYTES_EXT("Audio Stream Playback Mute", 8,
		audio_stream_playback_mute_get, audio_stream_playback_mute_put),
	SND_SOC_BYTES_EXT("Audio Stream Capture Mute", 8,
		audio_stream_capture_mute_get, audio_stream_capture_mute_put),

	/* AUD DUMP */
	SOC_ENUM_EXT("AUD_DUMP_TYPE", dsp_aud_dump_enum,
		aud_dump_type_get, aud_dump_type_put),

	/* AGDSP_REBOOT */
	SOC_SINGLE_BOOL_EXT("AGDSP_REBOOT_STATUS", 0,
		agdsp_reboot_status_get, agdsp_reboot_status_put),

	/* BYPASS RECORD EFFECT */
	SOC_SINGLE_BOOL_EXT("BYPASS_RECORD_EFFECT", 0,
		audio_bypass_record_effect_get, audio_bypass_record_effect_put),

	SOC_SINGLE_BOOL_EXT("VOICE VOLUME UL SET", 0,
		dsp_voice_volume_ul_enable_get, dsp_voice_volume_ul_enable_put),
	SOC_SINGLE_BOOL_EXT("VOICE VOLUME DL SET", 0,
		dsp_voice_volume_dl_enable_get, dsp_voice_volume_dl_enable_put),

	/* A2DP & BLE */
	SND_SOC_BYTES_EXT("BT_OFFLOAD_PARAS", sizeof(struct btenc_param_t),
		bt_offload_paras_get, bt_offload_paras_put),

	/* fm type sel */
	SOC_ENUM_EXT("FM_TYPE_SEL", dsp_fm_type_enum, dsp_fm_type_get, dsp_fm_type_put),

	/* vts mic type sel */
	SOC_ENUM_EXT("VTS_MIC_TYPE_SEL", vts_mic_type_enum, vts_mic_type_get, vts_mic_type_put),

	/* vts proc channels num */
	SOC_SINGLE_EXT("VTS_PROC_IN_CHAN_NUM", SND_SOC_NOPM, 0, MAX_32_BIT, 0,
		vts_proc_in_ch_get, vts_proc_in_ch_put),
	SOC_SINGLE_EXT("VTS_PROC_OUT_CHAN_NUM", SND_SOC_NOPM, 0, MAX_32_BIT, 0,
		vts_proc_out_ch_get, vts_proc_out_ch_put),

	/* hfvt rx ch sel */
	SOC_ENUM_EXT("HFVT_RX_CH_TYPE", hfvt_rx_ch_type_enum,
		     dsp_hfvt_rx_ch_sel_get, dsp_hfvt_rx_ch_sel_put),
};

static int vbc_turning_profile_loading(const u8 *profile_data, size_t profile_size, int profile_id)
{
	const u8 *fw_data;
	int offset = 0;
	size_t len = 0;
	int ret = 0;
	struct vbc_profile *p_profile_setting = &(p_audio_module->vbc_profile_setting);

	fw_data = profile_data;
	unalign_memcpy(&p_profile_setting->hdr[profile_id], fw_data,
						sizeof(p_profile_setting->hdr[profile_id]));
	pr_info("%s, &p_profile_setting->hdr[profile_id(%d)]", __func__, profile_id);
	pr_info(" =%#lx,phys=%#lx\n", (unsigned long)&p_profile_setting->hdr[profile_id],
				(unsigned long)virt_to_phys(&p_profile_setting->hdr[profile_id]));

	if (strncmp(p_profile_setting->hdr[profile_id].magic,
			VBC_PROFILE_FIRMWARE_MAGIC_ID, VBC_PROFILE_FIRMWARE_MAGIC_LEN)) {
		pr_err("%s,ERR: %s magic error!\n", __func__, vbc_get_profile_name(profile_id));
		ret = -EINVAL;
		goto profile_out;
	}

	offset = sizeof(struct vbc_fw_header);
	len = (size_t)(p_profile_setting->hdr[profile_id].num_mode) *
		p_profile_setting->hdr[profile_id].len_mode;
	if (len > MAX_VBC_DATA_SIZE) {
		pr_err("%s, Error: len(%lu) larger than max size(%d)\n", __func__,
			len, MAX_VBC_DATA_SIZE);
		ret = -ENOMEM;
		goto profile_out;
	}
	if (p_profile_setting->data[profile_id] == NULL) {
		p_profile_setting->data[profile_id] = kzalloc(len, GFP_KERNEL);
		if (p_profile_setting->data[profile_id] == NULL) {
			ret = -ENOMEM;
			goto profile_out;
		}
	}

	if (len > (profile_size - offset))
		len = profile_size - offset;
	unalign_memcpy(p_profile_setting->data[profile_id], fw_data + offset, len);
	pr_info("p_profile_setting->data[profile_id (%d)]", profile_id);

	pr_info(" =%#lx,phys=%#lx\n", (unsigned long)p_profile_setting->data[profile_id],
				(unsigned long)virt_to_phys(p_profile_setting->data[profile_id]));
	ret = 0;
	goto profile_out;

profile_out:
	pr_info("%s, return %i\n", __func__, ret);
	return ret;
}

static int vbc_turning_profile_get(u8 *profile_data, size_t profile_size, int profile_id)
{
	u8 *fw_data;
	int offset = 0;
	size_t len = 0;
	int ret = 0;
	struct vbc_profile *p_profile_setting = &(p_audio_module->vbc_profile_setting);

	fw_data = profile_data;
	if (profile_size <= sizeof(p_profile_setting->hdr[profile_id])) {
		unalign_memcpy(fw_data, &p_profile_setting->hdr[profile_id], profile_size);
		pr_info("%s, only get profile %s party header! size=%lu\n", __func__,
			vbc_get_profile_name(profile_id), profile_size);
		ret = profile_size;
	} else {
		unalign_memcpy(fw_data, &p_profile_setting->hdr[profile_id],
					sizeof(p_profile_setting->hdr[profile_id]));

		offset = sizeof(struct vbc_fw_header);
		len = (size_t)(p_profile_setting->hdr[profile_id].num_mode) *
			p_profile_setting->hdr[profile_id].len_mode;
		if (p_profile_setting->data[profile_id] != NULL) {
			if (profile_size - offset >= len) {
				unalign_memcpy(fw_data + offset,
					p_profile_setting->data[profile_id], len);
				pr_info("%s, get profile %s full header and data! header=%d, data=%lu, require size %lu\n",
					__func__, vbc_get_profile_name(profile_id), offset,
					len, profile_size);
				ret = offset + len;
			} else {
				unalign_memcpy(fw_data + offset,
					p_profile_setting->data[profile_id], profile_size - offset);
				pr_info("%s, get profile %s header and party data! header=%d, data=%lu, data size %lu\n",
					__func__, vbc_get_profile_name(profile_id), offset,
					profile_size - offset, len);
				ret = profile_size;
			}
		} else {
			pr_err("%s, profile %s data is NULL!\n", __func__,
				vbc_get_profile_name(profile_id));
			ret = -ENOMEM;
		}
	}

	return ret;
}

static int vbc_turning_ndp_open(struct inode *inode, struct file *file)
{
	pr_info("%s(): opened !\n", __func__);
	return 0;
}

static ssize_t vbc_turning_ndp_write(struct file *file, const char __user *data_p,
				size_t data_size, loff_t *ppos, int profile_id)
{
	void *buf_p = NULL;
	int ret = 0;

	if (data_p == NULL) {
		pr_err("%s, Error: data_p is NULL\n", __func__);
		return -EINVAL;
	}

	if (data_size == 0) {
		pr_err("%s, Error: size is 0\n", __func__);
		return -EINVAL;
	}

	if (data_size > MAX_VBC_DATA_SIZE) {
		pr_err("%s, Error: size(%lu) larger than max size(%d)\n", __func__,
			data_size, MAX_VBC_DATA_SIZE);
		return -EINVAL;
	}

	pr_info("%s, eq turning data_p = %p, size =%ld, profile id = %d\n", __func__,
		data_p, data_size, profile_id);
	buf_p = vmalloc(data_size);
	if (buf_p == NULL) {
		pr_err("%s, Error: vmalloc eq data buffer failed, size=%ld\n", __func__, data_size);
		return -ENOMEM;
	}

	if (copy_from_user(buf_p, data_p, data_size)) {
		pr_err("%s: Error: arg protection error\n", __func__);
		vfree(buf_p);
		buf_p = NULL;
		return -EACCES;
	}

	ret = vbc_turning_profile_loading((const u8 *)buf_p, data_size, profile_id);
	if (ret < 0) {
		vfree(buf_p);
		buf_p = NULL;
		pr_err("%s: Error: load eq from turning failed, ret=%d.\n", __func__, ret);
		return ret;
	}

	vfree(buf_p);
	buf_p = NULL;
	pr_info("%s: load eq from turning success.\n", __func__);
	return data_size;
}

static ssize_t vbc_turning_ndp_read(struct file *file, char __user *data_p,
				size_t data_size, loff_t *ppos, int profile_id)
{
	void *buf_p = NULL;
	int ret = 0;

	if (data_p == NULL) {
		pr_err("%s, Error: data_p is NULL\n", __func__);
		return -EINVAL;
	}

	if (data_size == 0) {
		pr_err("%s, Error: size is 0\n", __func__);
		return -EINVAL;
	}

	pr_info("%s, eq turning data_p = %p, size =%ld, profile id = %d\n", __func__,
		data_p, data_size, profile_id);
	buf_p = vmalloc(data_size);
	if (buf_p == NULL) {
		pr_err("%s, Error: vmalloc eq data buffer failed, size=%ld\n", __func__, data_size);
		return -ENOMEM;
	}

	ret = vbc_turning_profile_get((u8 *)buf_p, data_size, profile_id);
	if (ret < 0) {
		vfree(buf_p);
		buf_p = NULL;
		pr_err("%s: Error: get eq to upper layer failed, ret=%d.\n", __func__, ret);
		return ret;
	}

	if (copy_to_user(data_p, buf_p, data_size)) {
		pr_err("%s: Error: arg protection error\n", __func__);
		vfree(buf_p);
		buf_p = NULL;
		return -EACCES;
	}

	vfree(buf_p);
	buf_p = NULL;
	pr_info("%s: get eq to upper layer success, size %d.\n", __func__, ret);
	return ret;
}

static int vbc_turning_ndp_release(struct inode *inode, struct file *file)
{
	pr_info("Enter into %s()\n", __func__);

	return 0;
}

static ssize_t vbc_turning_structure_write(struct file *file, const char __user *data_p,
					size_t data_size, loff_t *ppos)
{
	return vbc_turning_ndp_write(file, data_p, data_size, ppos,
					SND_VBC_PROFILE_AUDIO_STRUCTURE);
}

static ssize_t vbc_turning_DSP_write(struct file *file, const char __user *data_p,
				size_t data_size, loff_t *ppos)
{
	return vbc_turning_ndp_write(file, data_p, data_size, ppos, SND_VBC_PROFILE_DSP);
}

static ssize_t vbc_turning_NXP_write(struct file *file, const char __user *data_p,
				size_t data_size, loff_t *ppos)
{
	return vbc_turning_ndp_write(file, data_p, data_size, ppos, SND_VBC_PROFILE_NXP);
}

static ssize_t vbc_turning_SMARTPA_write(struct file *file, const char __user *data_p,
					size_t data_size, loff_t *ppos)
{
	return vbc_turning_ndp_write(file, data_p, data_size, ppos, SND_VBC_PROFILE_IVS_SMARTPA);
}

static ssize_t vbc_turning_structure_read(struct file *file, char __user *data_p,
					size_t data_size, loff_t *ppos)
{
	return vbc_turning_ndp_read(file, data_p, data_size, ppos, SND_VBC_PROFILE_AUDIO_STRUCTURE);
}

static ssize_t vbc_turning_DSP_read(struct file *file, char __user *data_p,
				size_t data_size, loff_t *ppos)
{
	return vbc_turning_ndp_read(file, data_p, data_size, ppos, SND_VBC_PROFILE_DSP);
}

static ssize_t vbc_turning_NXP_read(struct file *file, char __user *data_p, size_t data_size,
				    loff_t *ppos)
{
	return vbc_turning_ndp_read(file, data_p, data_size, ppos, SND_VBC_PROFILE_NXP);
}

static ssize_t vbc_turning_SMARTPA_read(struct file *file, char __user *data_p,
					size_t data_size, loff_t *ppos)
{
	return vbc_turning_ndp_read(file, data_p, data_size, ppos, SND_VBC_PROFILE_IVS_SMARTPA);
}

static ssize_t vbc_turning_SMARTPA_effect_write(struct file *file, const char __user *data_p,
					size_t data_size, loff_t *ppos)
{
	struct effect_command_smartpa_t *effect_command = NULL;
	phys_addr_t mem_addr;
	void __iomem *mem_addr_v;
	int para_size = 0, ret = 0;

	if (data_p == NULL) {
		pr_err("%s, Error: data_p is NULL\n", __func__);
		return -EINVAL;
	}

	if (data_size == 0) {
		pr_err("%s, Error: size is 0\n", __func__);
		return -EINVAL;
	}

	pr_info("%s, eq turning data_p = %p, size =%ld\n", __func__, data_p, data_size);

	para_size = data_size + sizeof(struct effect_command_smartpa_t);
	mem_addr = audio_mem_alloc(DDR32, &para_size);
	if (!mem_addr)
		return -ENOMEM;

	mem_addr_v = audio_mem_vmap(mem_addr, para_size, 1);

	pr_info("%s, effect turning mem_addr = %lld, mem_addr_v = %p\n",
		__func__, mem_addr, mem_addr_v);

	effect_command = mem_addr_v;
	effect_command->effect_cmd = EFFECT_CMD_SET_PARAM;
	effect_command->effect_type = EFFECT_TYPE_OUTPUT;
	effect_command->effect_type_id = BE_DAI_ID_VBC_DA0_NONE_CODEC;
	effect_command->effect_id = EFFECT_ID_SMARTPA;
	effect_command->effect_param_type = AUDIO_SMARTPA_PARAM_WHOLE;
	effect_command->length = data_size;

	if (copy_from_user(effect_command->value, data_p, data_size)) {
		pr_err("%s:copy param Error: arg protection error\n", __func__);
		audio_mem_free(DDR32, mem_addr, para_size);
		return -EACCES;
	}

	ret = aud_send_cmd_no_param(AMSG_CH_EFFECT_CTRL, AP_CMD_EFFECT_CTRL, 0, -1,
			mem_addr, 0, AUDIO_SIPC_WAIT_FOREVER);
	if (ret != 0) {
		audio_mem_free(DDR32, mem_addr, para_size);
		pr_err("%s aud_send_cmd failed\n", __func__);
		return -EFAULT;
	}

	audio_mem_free(DDR32, mem_addr, para_size);

	pr_info("%s() is done and exit\n", __func__);
	return data_size;
}

static ssize_t vbc_turning_SMARTPA_effect_read(struct file *file, char __user *data_p,
					size_t data_size, loff_t *ppos)
{
	return 0;
}

static const struct file_operations audio_turning_fops[AUD_TURNING_PRO_CNTS] = {
	//SND_VBC_PROFILE_AUDIO_STRUCTURE
	{
	.owner	= THIS_MODULE,
	.open	= vbc_turning_ndp_open,
	.write	= vbc_turning_structure_write,
	.read	= vbc_turning_structure_read,
	.release	= vbc_turning_ndp_release,
	},
	//SND_VBC_PROFILE_DSP
	{
	.owner	= THIS_MODULE,
	.open	= vbc_turning_ndp_open,
	.write	= vbc_turning_DSP_write,
	.read	= vbc_turning_DSP_read,
	.release	= vbc_turning_ndp_release,
	},
	//SND_VBC_PROFILE_NXP
	{
	.owner	= THIS_MODULE,
	.open	= vbc_turning_ndp_open,
	.write	= vbc_turning_NXP_write,
	.read	= vbc_turning_NXP_read,
	.release	= vbc_turning_ndp_release,
	},
	//SND_VBC_PROFILE_IVS_SMARTPA
	{
	.owner	= THIS_MODULE,
	.open	= vbc_turning_ndp_open,
	.write	= vbc_turning_SMARTPA_write,
	.read	= vbc_turning_SMARTPA_read,
	.release	= vbc_turning_ndp_release,
	},
	//SND_VBC_PROFILE_EFF_SMARTPA
	{
	.owner	= THIS_MODULE,
	.open	= vbc_turning_ndp_open,
	.write	= vbc_turning_SMARTPA_effect_write,
	.read	= vbc_turning_SMARTPA_effect_read,
	.release	= vbc_turning_ndp_release,
	},
};

struct aud_turning_info {
	u8	ready;
	dev_t devid;
	struct cdev turing_cdev;
	struct class *turing_class;
	struct device *turing_device;
};

struct aud_turning_info aud_turning[AUD_TURNING_PRO_CNTS] = {0};

static void vbc_turning_ndp_exit(void)
{
	u8 index = 0;

	pr_info("Enter into %s()\n", __func__);
	for (index = 0; index < AUD_TURNING_PRO_CNTS; index++) {
		if (aud_turning[index].ready) {
			if (aud_turning[index].turing_class != NULL) {
				device_destroy(aud_turning[index].turing_class,
					       aud_turning[index].devid);
				class_destroy(aud_turning[index].turing_class);
			}
			cdev_del(&aud_turning[index].turing_cdev);
			unregister_chrdev_region(aud_turning[index].devid, 1);
			aud_turning[index].turing_device = NULL;
			aud_turning[index].turing_class = NULL;
			aud_turning[index].ready = 0;
		}
	}
}

static int vbc_turning_ndp_init(void)
{
	int result = 0;
	dev_t devid = 0;
	unsigned int major = 0;
	unsigned int minor = 0;
	u8 index = 0;
	char ndp_name[32];

	result = alloc_chrdev_region(&devid,
			AUD_TURNING_MINOR_START, AUD_TURNING_PRO_CNTS, AUDIO_TURNING_PATH_BASE);
	if (result < 0) {
		pr_err("%s,alloc_chrdev_region failed! result: %d\n", __func__, result);
		goto INIT_FAILED;
	}
	major = MAJOR(devid);
	minor = MINOR(devid);
	pr_info("%s,alloc dev id 0x%x, major =%d, minor = %d!\n", __func__, devid, major, minor);

	for (index = 0; index < AUD_TURNING_PRO_CNTS; index++) {
		aud_turning[index].devid = MKDEV(major, minor+index);
		pr_info("%s, alloc dev id %d for NO.%d!\n", __func__,
			aud_turning[index].devid, index);
		cdev_init(&aud_turning[index].turing_cdev, &audio_turning_fops[index]);
		aud_turning[index].turing_cdev.owner = THIS_MODULE;

		result = cdev_add(&aud_turning[index].turing_cdev, aud_turning[index].devid, 1);
		if (result < 0) {
			pr_err("%s,cdev_add failed! result: %d\n", __func__, result);
			cdev_del(&aud_turning[index].turing_cdev);
			unregister_chrdev_region(aud_turning[index].devid, 1);
			goto INIT_FAILED;
		}

		memset(&ndp_name[0], 0, sizeof(char) * 32);
		sprintf(&ndp_name[0], "%s%d", AUDIO_TURNING_PATH_BASE, index);
		pr_info("%s,ndp_name = %s !\n", __func__, ndp_name);
		aud_turning[index].turing_class = class_create(ndp_name);
		if (IS_ERR(aud_turning[index].turing_class)) {
			pr_err("%s, class_create failed!\n", __func__);
			cdev_del(&aud_turning[index].turing_cdev);
			unregister_chrdev_region(aud_turning[index].devid, 1);
			goto INIT_FAILED;
		}

		aud_turning[index].turing_device = device_create(aud_turning[index].turing_class,
						NULL, aud_turning[index].devid, NULL, ndp_name);
		if (IS_ERR(aud_turning[index].turing_device)) {
			pr_err("%s,device_create failed!\n", __func__);
			class_destroy(aud_turning[index].turing_class);
			aud_turning[index].turing_class = NULL;
			cdev_del(&aud_turning[index].turing_cdev);
			unregister_chrdev_region(aud_turning[index].devid, 1);
			goto INIT_FAILED;
		}

		aud_turning[index].ready = 1;
	}

	pr_info("%s: success.\n", __func__);

	return 0;

INIT_FAILED:
	vbc_turning_ndp_exit();
	return result;
}

static void vbc_to_dsp_params_init(void)
{
	for (int mdg_id = 0; mdg_id < VBC_MDG_MAX; mdg_id++) {
		p_audio_module->vbc_mdg[mdg_id].mdg_id = mdg_id;
		p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_step = 0x2BC;
		p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_ctl = 0;
		p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_en_r = 1;
		p_audio_module->vbc_mdg[mdg_id].vbc_mdg_ctrl.mdg_en_l = 1;
	}

	p_audio_module->vbc_mdg[VBC_FM_MDG].vbc_mdg_ctrl.mdg_ctl = 1;

	for (int dg_id = VBC_DA0_DG; dg_id < VBC_DA6_FM_DG; dg_id++) {
		p_audio_module->vbc_dg[dg_id].dg_id = dg_id;
		p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_step = 0x4;
		p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_left = 0x1000;
		p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_right = 0x1000;
		p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_en = 1;
	}

	for (int dg_id = VBC_DA6_FM_DG; dg_id < VBC_DG_MAX; dg_id++) {
		p_audio_module->vbc_dg[dg_id].dg_id = dg_id;
		p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_step = 0x4;
		p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_left = 0x0;
		p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_right = 0x0;
		p_audio_module->vbc_dg[dg_id].vbc_dg_ctrl.dg_en = 1;
	}

	p_audio_module->vbc_dg[VBC_DA6_FM_DG].vbc_dg_ctrl.dg_left = 0x7F;
	p_audio_module->vbc_dg[VBC_DA6_FM_DG].vbc_dg_ctrl.dg_right = 0x7F;

	for (int mixer_id = 0; mixer_id < VBC_MIXER_MAX; mixer_id++) {
		p_audio_module->vbc_mixer[mixer_id].mixer_id = mixer_id;
		p_audio_module->vbc_mixer[mixer_id].mixer_ops = NOT_MIX;
	}

	for (int src_id = 0; src_id < VBC_SRC_MAX; src_id++) {
		p_audio_module->vbc_src[src_id].src_id = src_id;
		p_audio_module->vbc_src[src_id].src_mode = VBC_DA_SRC_DISABLE;
	}
}

static void audio_effect_init(void)
{
	memset(&audio_quality, 0, sizeof(struct audio_quality_priv));
	memset(&effect_volume, 0, sizeof(struct audio_effect_volume));
	memset(&audio_dolby, 0, sizeof(struct audio_dolby_priv));
	/* set default dolby output type to pcm */
	audio_dolby.output_type = AUDIO_OUTPUT_TYPE_PCM_2_0;
}

int audio_module_control_add(struct snd_soc_card *card)
{
	int ret = 0;

	if (p_audio_module)
		ret = snd_soc_add_card_controls(card, audio_module_controls,
				ARRAY_SIZE(audio_module_controls));
	if (AUDIO_EFFECT_KCTR)
		ret |= snd_soc_add_card_controls(card, audio_effect_controls,
				ARRAY_SIZE(audio_effect_controls));
	if (ret < 0) {
		pr_err("%s, cannot add control\n", __func__);
		return ret;
	}
	pr_info("%s, audio module add control success\n", __func__);

	audio_module_proc_init(card->snd_card);

	return ret;
}
EXPORT_SYMBOL(audio_module_control_add);

u32 get_audio_digital_output_type(void)
{
	return audio_dolby.digital_type;
}
EXPORT_SYMBOL(get_audio_digital_output_type);

u32 get_audio_dolby_output_type(void)
{
	return audio_dolby.output_type;
}
EXPORT_SYMBOL(get_audio_dolby_output_type);

const struct audio_module_priv *get_audio_module_private_data(void)
{
	return p_audio_module;
}
EXPORT_SYMBOL(get_audio_module_private_data);

static const struct of_device_id audio_module_kctrl_of_match[] = {
	{.compatible = "unisoc,audio-module-kctrl",},
	{},
};

MODULE_DEVICE_TABLE(of, audio_module_kctrl_of_match);

static int audio_module_kctrl_drv_probe(struct platform_device *pdev)
{
	int ret;
	struct audio_module_priv *audio_module;
	struct pinctrl *pctrl;

	pr_info("%s: enter\n", __func__);

	audio_module = devm_kzalloc(&pdev->dev, sizeof(struct audio_module_priv),
				 GFP_KERNEL);
	if (audio_module == NULL)
		return -ENOMEM;
	platform_set_drvdata(pdev, audio_module);

	pctrl = devm_pinctrl_get(&pdev->dev);
	if (IS_ERR(pctrl)) {
		pr_err("ERR: %s :get pinctrl failed\n", __func__);
		return -ENODEV;
	}
	audio_module->pctrl = pctrl;
	mutex_init(&(audio_module->load_mutex));
	/* vbc hp crosstalk gain */
	audio_module->hp_3p_crosstalk_gain.gain0 = HP_CROSSTALK_GAIN_DEFAULT;
	audio_module->hp_3p_crosstalk_gain.gain1 = HP_CROSSTALK_GAIN_DEFAULT;
	audio_module->hp_4p_crosstalk_gain.gain0 = HP_CROSSTALK_GAIN_DEFAULT;
	audio_module->hp_4p_crosstalk_gain.gain1 = HP_CROSSTALK_GAIN_DEFAULT;
	/* vts record channel sel */
	audio_module->proc_in_channels_num = 2;
	audio_module->proc_out_channels_num = 2;

	vbc_turning_ndp_init();

	p_audio_module = audio_module;

	vbc_to_dsp_params_init();
	audio_effect_init();

	ret = aud_ipc_ch_open(AMSG_CH_VBC_CTL);
	ret = aud_ipc_ch_open(AMSG_CH_EFFECT_CTRL);
	ret |= aud_ipc_ch_open(AMSG_CH_DOLBY_CTRL);
	ret |= aud_ipc_ch_open(AMSG_CH_EFFECT_BY_RESERVE_MEM);

	pr_info("%s: exit\n", __func__);
	return ret;
}

static int audio_module_kctrl_drv_remove(struct platform_device *pdev)
{
	struct audio_module_priv *audio_module = platform_get_drvdata(pdev);

	aud_ipc_ch_close(AMSG_CH_DOLBY_CTRL);
	aud_ipc_ch_close(AMSG_CH_EFFECT_CTRL);
	aud_ipc_ch_close(AMSG_CH_VBC_CTL);

	devm_kfree(&pdev->dev, audio_module);
	p_audio_module = NULL;
	platform_set_drvdata(pdev, NULL);
	return 0;
}

struct platform_driver audio_module_kctrl_driver = {
	.driver = {
		.name = "audio-module-kctrl",
		.owner = THIS_MODULE,
		.of_match_table = audio_module_kctrl_of_match,
	},

	.probe = audio_module_kctrl_drv_probe,
	.remove = audio_module_kctrl_drv_remove,
};

MODULE_DESCRIPTION("UNISOC Audio Module Kctrl Driver");
MODULE_LICENSE("GPL");
