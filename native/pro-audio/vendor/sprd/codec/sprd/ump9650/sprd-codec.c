// SPDX-License-Identifier: GPL-2.0-only
/*
 * sound/soc/sprd/codec/sprd/ump9620/sprd-codec.c
 *
 * SPRD-CODEC -- SpreadTrum Tiger intergrated codec.
 *
 * Copyright (C) 2021 SpreadTrum Ltd.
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
#define pr_fmt(fmt) pr_sprd_fmt("ump9650")""fmt

#include <linux/atomic.h>
#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/nvmem-consumer.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/regulator/consumer.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/stat.h>
#include <linux/string.h>
#include <linux/sysfs.h>
#include <linux/pm_runtime.h>

#if defined(CONFIG_ZTE_FEATURE_MIC_DOA)
#include <linux/input.h>
#endif

#include <sound/core.h>
#include <sound/soc.h>
#include <sound/soc-dapm.h>
#include <sound/tlv.h>

#include "sprd-audio.h"
#include "sprd-asoc-card-utils.h"
#include "sprd-asoc-common.h"
#include "sprd-codec.h"
#include "sprd-headset-ump9650.h"

#define SOC_REG(r) ((unsigned short)(r))
#define FUN_REG(f) ((unsigned short)(-((f) + 1)))
#include "aud_topa_rf.h"

#define SPRD_CODEC_AP_BASE_HI (SPRD_CODEC_AP_BASE & 0xFFFF0000)

#define UNSUPPORTED_AD_RATE SNDRV_PCM_RATE_44100

#define SDM_RAMP_MAX 0x2000

/* Timeout (us) of polling the status */
#define DAC_CAL_DONE_TIMEOUT	(500 * 8)
#define DAC_CAL_POLL_DELAY_US	500

#define RCV_DVLD_DONE_TIMEOUT	(500 * 8)
#define RCV_DVLD_POLL_DELAY_US	500

enum CODEC_DAI_ID {
	SPRD_CODEC_SPK_DAI_ID,
	SPRD_CODEC_HP_DAI_ID,
	SPRD_CODEC_MIC_DAI_ID,
};

enum PA_SHORT_T {
	PA_SHORT_NONE, /* PA output normal */
	PA_SHORT_VBAT, /* PA output P/N short VBAT */
	PA_SHORT_GND, /* PA output P/N short GND */
	PA_SHORT_CHECK_FAILED, /* error when do the check */
	PA_SHORT_MAX
};

enum CP_SHORT_T {
	CP_SHORT_NONE,
	FLYP_SHORT_POWER,
	FLYP_SHORT_GND,
	FLYN_SHORT_POWER,
	FLYN_SHORT_GND,
	VCPM_SHORT_POWER,
	VCPN_SHORT_GND,
	CP_SHORT_MAX
};

enum {
	SPRD_CODEC_DC_OS_SWITCH_ORDER = 3,
	SPRD_CODEC_DA_AO_PATH_ORDER = 11,
	SPRD_CODEC_ANA_MIXER_ORDER = 93,
	SPRD_CODEC_DEPOP_ORDER = 96,
	SPRD_CODEC_DC_OS_ORDER = 97,
	SPRD_CODEC_TOPA_DA_PATH = 98,
	SPRD_CODEC_BUF_SWITCH_ORDER = 99,
	SPRD_CODEC_DA_EN_ORDER = 101,
	SPRD_CODEC_SDA_EN_ORDER = 102,
	SPRD_CODEC_SWITCH_ORDER = 103,
	SPRD_CODEC_DA_LDO_ORDER = 106,
	SPRD_CODEC_RCV_EN_ORDER = 108,
	SPRD_CODEC_AO_EN_ORDER = 109,
	SPRD_CODEC_HP_EN_ORDER = 110,
	SPRD_CODEC_HP_RE_CALI_ORDER = 111,
	SPRD_CODEC_MIXER_ORDER = 115,/* Must be the last one */
};

enum {
	SPRD_CODEC_PLAYBACK,
	SPRD_CODEC_CAPTRUE,
	SPRD_CODEC_CAPTRUE1,
	SPRD_CODEC_CHAN_MAX,
};

enum {
	PSG_STATE_BOOST_NONE,
	PSG_STATE_BOOST_LARGE_GAIN,
	PSG_STATE_BOOST_SMALL_GAIN,
	PSG_STATE_BOOST_BYPASS,
};

static const char *sprd_codec_chan_name[SPRD_CODEC_CHAN_MAX] = {
	"DAC SPK",
	"DAC HP",
	"ADC",
};

enum IVSENCE_DMIC_TYPE {
	NONE,
	DMIC0,
	DMIC1,
	DMIC0_1,
	DMIC_TYPE_MAX
};

/*
 * only HW_CAL_MODE means do dac cali,
 * AA chip chose NOT_CAL or SW_CAL_MODE
 */
enum DA_BUF_CAL_MODE_TYPE {
	HW_CAL_MODE,
	SW_CAL_MODE,
	NOT_CAL,
	CAL_MODE_MAX
};

static const char * const da_buf_cal_mode_txt[CAL_MODE_MAX] = {
	[HW_CAL_MODE] = TO_STRING(HW_CAL_MODE),
	[SW_CAL_MODE] = TO_STRING(SW_CAL_MODE),
	[NOT_CAL] = TO_STRING(NOT_CAL),
};

enum HP_CHANNEL_TYPE {
	HP_LR_TYPE,
	HP_R_TYPE,
	HP_L_TYPE,
	HP_TYPE_MAX
};

static const char * const hp_chn_type_txt[HP_TYPE_MAX] = {
	[HP_LR_TYPE] = TO_STRING(HP_LR_TYPE),
	[HP_R_TYPE] = TO_STRING(HP_R_TYPE),
	[HP_L_TYPE] = TO_STRING(HP_L_TYPE),
};

enum SPK_CHANNEL_TYPE {
	SPK_DAS_TYPE,
	SPK_HPL_TYPE,
	SPK_HPR_TYPE,
	SPK_TYPE_MAX
};

static const char * const spk_chn_type_txt[SPK_TYPE_MAX] = {
	[SPK_DAS_TYPE] = TO_STRING(SPK_DAS_TYPE),
	[SPK_HPL_TYPE] = TO_STRING(SPK_HPL_TYPE),
	[SPK_HPR_TYPE] = TO_STRING(SPK_HPR_TYPE),
};

enum INVERT_MODE_TYPE {
	NORMAL_MODE,
	INVERT_MODE,
	INVERT_MODE_MAX
};

static const char * const ivsence_dmic_type_txt[DMIC_TYPE_MAX] = {
	[NONE] = TO_STRING(NONE),
	[DMIC0] = TO_STRING(DMIC0),
	[DMIC1] = TO_STRING(DMIC1),
	[DMIC0_1] = TO_STRING(DMIC0_1),
};

static const struct soc_enum ivsence_dmic_sel_enum =
	SOC_ENUM_SINGLE_EXT(4, ivsence_dmic_type_txt);

enum TOPA_ADC01_SEL_TYPE {
	MIC1_MIC2_TYPE,
	MIC2_MIC1_TYPE,
	MIC1_MIC3_TYPE_HDR,
	MIC3_MIC1_TYPE,
	MIC2_MIC3_TYPE,
	MIC3_MIC2_TYPE,
	HP_ONLY_MIC1_TYPE,
	HP_ONLY_MIC2_TYPE,
	ADC01_SEL_MAX
};

static const char * const topa_adc01_sel_type_txt[ADC01_SEL_MAX] = {
	[MIC1_MIC2_TYPE] = TO_STRING(MIC1_MIC2_TYPE),
	[MIC2_MIC1_TYPE] = TO_STRING(MIC2_MIC1_TYPE),
	[MIC1_MIC3_TYPE_HDR] = TO_STRING(MIC1_MIC3_TYPE_HDR),
	[MIC3_MIC1_TYPE] = TO_STRING(MIC3_MIC1_TYPE),
	[MIC2_MIC3_TYPE] = TO_STRING(MIC2_MIC3_TYPE),
	[MIC3_MIC2_TYPE] = TO_STRING(MIC3_MIC2_TYPE),
	[HP_ONLY_MIC1_TYPE] = TO_STRING(HP_ONLY_MIC1_TYPE),
	[HP_ONLY_MIC2_TYPE] = TO_STRING(HP_ONLY_MIC2_TYPE),
};

static const struct soc_enum topa_adc01_sel_enum =
	SOC_ENUM_SINGLE_EXT(ADC01_SEL_MAX, topa_adc01_sel_type_txt);

static inline const char *sprd_codec_chan_get_name(int chan_id)
{
	return sprd_codec_chan_name[chan_id];
}

struct inter_pa {
	/* FIXME little endian */
	u32 DTRI_F_sel:3;
	u32 is_DEMI_mode:1;
	u32 is_classD_mode:1;
	u32 EMI_rate:3;
	u32 RESV:25;
};

struct pa_setting {
	union {
		struct inter_pa setting;
		u32 value;
	};
	int set;
};

static int sprd_pga_put(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol);
static int sprd_pga_get(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol);
static int sprd_mixer_get(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol);
static int sprd_mixer_put(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol);
static int sprd_codec_spk_pga_get(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol);
static int sprd_codec_spk_pga_put(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol);
static int sprd_codec_rcv_pga_get(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol);
static int sprd_codec_rcv_pga_put(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol);
static unsigned int sprd_codec_read(struct snd_soc_component *codec,
				    unsigned int reg);

#if defined(CONFIG_ZTE_SND_SOC_AW87XXX) || defined(CONFIG_ZTE_SND_SOC_AW87XXX_AW87381_AW87565)
extern int aw87xxx_add_codec_controls(void *codec);
#endif
#if defined (CONFIG_ZTE_SND_SOC_FS1599) || defined(CONFIG_ZTE_SND_SOC_CODEC_FS1815N)
extern int fsm_add_codec_controls(struct snd_soc_component *codec);
#endif

static unsigned long sprd_codec_aon_base;

enum {
	CODEC_PATH_DA0 = 0,
	CODEC_PATH_DA1,
	CODEC_PATH_DA2,
	CODEC_PATH_AD0,
	CODEC_PATH_AD1,
	CODEC_PATH_AD2,
	CODEC_PATH_MAX
};

enum {
	MIC1_BIAS_CAP_MODE = 0,
	MIC2_BIAS_CAP_MODE,
	MIC3_BIAS_CAP_MODE,
	HMIC_BIAS_CAP_MODE,
	MICBIAS_CAP_MODE_MAX
};

enum {
	MIC1_PATH_CAP_MODE = 0,
	MIC2_PATH_CAP_MODE,
	MIC3_PATH_CAP_MODE,
	MICPATH_CAP_MODE_MAX
};

enum {
	LRCLK_SEL_DAC,
	LRCLK_SEL_ADC,
	LRCLK_SEL_ADC1,
	LRCLK_SEL_MAX
};

struct fgu {
	unsigned int vh;
	unsigned int dvh;
	unsigned int vl;
	unsigned int dvl;
	unsigned int high_thrd;
	unsigned int low_thrd;
};

/* codec private data */
struct sprd_codec_priv {
	struct snd_soc_component *codec;
	int dp_irq;
	struct completion completion_dac_mute;

	struct pa_setting inter_pa;

	struct regulator *main_mic;
	struct regulator *head_mic;
	struct regulator *vb;
	struct regulator *bg;
	struct regulator *dahpl_chn;
	struct regulator *bias;

	int psg_state;
	struct fgu fgu;

	u32 fixed_sample_rate[CODEC_PATH_MAX];
	u32 lrclk_sel[LRCLK_SEL_MAX];
	u32 lrdat_sel;
	unsigned int replace_rate;
	enum PA_SHORT_T pa_short_stat;
	enum CP_SHORT_T cp_short_stat;

	u32 startup_cnt;
	struct mutex digital_enable_mutex;
	u32 digital_enable_count;
	u16 dac_switch;
	u16 adc_switch;
	u32 neg_cp_efuse;
	u32 fgu_4p2_efuse;
	u32 aud_bg_cali_efuse;
	u32 hp_mix_mode;
	u32 spk_dg;
	u32 rcv_dg;
	u32 spk_fall_dg;
	struct mutex dig_access_mutex;
	bool dig_access_en;
	bool user_dig_access_dis;
	bool user_dig_access_dis_check;
	enum IVSENCE_DMIC_TYPE ivsence_dmic_type;
	u8 drv_soft_t;
	u16 das_input_mux;
	bool daldo_bypass;
	enum DA_BUF_CAL_MODE_TYPE daaol_buf_dccal;
	enum DA_BUF_CAL_MODE_TYPE daaor_buf_dccal;
	enum DA_BUF_CAL_MODE_TYPE dahpl_buf_dccal;
	enum DA_BUF_CAL_MODE_TYPE dahpr_buf_dccal;
	enum INVERT_MODE_TYPE dahp_os_inv;
	enum TOPA_ADC01_SEL_TYPE adc01_chn_switch;
	u16 dahp_os_d;
	enum HP_CHANNEL_TYPE hp_chn_type;
	/* from step 7, backup way to solve pop issue */
	bool rcv_pop_ramp;
	struct regmap *aon_top_apb;
	struct regmap *audcp_aon_apb;/* baseaddr: 0x56390000 */
	struct regmap *aon_apb_rf;/* 0x64900000 */
	struct regmap *dvfs_apb;/* 0x56250000 */
	u32 clk26m_sinout_pmic_reg;
	u32 clk26m_sinout_pmic_mask;
	u32 ana_chip_id;
	u32 ana_chip_ver_id;
	u32 micbias_cap_mode[MICBIAS_CAP_MODE_MAX];
	u32 micpath_cap_mode[MICPATH_CAP_MODE_MAX];
	bool bias_en;
	enum SPK_CHANNEL_TYPE spkl_chn_type;
	enum SPK_CHANNEL_TYPE spkr_chn_type;
	bool impd_en;
	bool spk_unmute_flag;
	bool adie_dns_bypass;
#if defined(CONFIG_ZTE_FEATURE_MIC_DOA)
	struct input_dev *idev;
#endif
};

static const char * const das_input_mux_texts[] = {
	"L+R", "L*2", "R*2", "ZERO"
};

static SOC_ENUM_SINGLE_DECL(
	das_input_mux_enum, SND_SOC_NOPM,
	0, das_input_mux_texts);

static const DECLARE_TLV_DB_SCALE(adc_tlv, 0, 300, 0);
static const DECLARE_TLV_DB_SCALE(hp_tlv, -2400, 300, 1);
static const DECLARE_TLV_DB_SCALE(ear_tlv, -2400, 300, 1);
/* todo: remap it, ANA_CDC9[14:12] */
static const DECLARE_TLV_DB_SCALE(ao_tlv, 0, 150, 0);
static const DECLARE_TLV_DB_SCALE(dac_tlv, -1500, 75, 0);

static const char * const lrclk_sel_text[] = {
	"normal", "invert"
};

static const struct soc_enum lrclk_sel_enum =
	SOC_ENUM_SINGLE_EXT(2, lrclk_sel_text);

static const struct soc_enum da_buf_dccal_mode_enum =
	SOC_ENUM_SINGLE_EXT(CAL_MODE_MAX, da_buf_cal_mode_txt);

static const struct soc_enum hp_chn_type_enum =
	SOC_ENUM_SINGLE_EXT(HP_TYPE_MAX, hp_chn_type_txt);

static const struct soc_enum spk_chn_type_enum =
	SOC_ENUM_SINGLE_EXT(SPK_TYPE_MAX, spk_chn_type_txt);

static const char * const codec_hw_info[] = {
	CODEC_HW_INFO
};

static const struct soc_enum codec_info_enum =
	SOC_ENUM_SINGLE_EXT(ARRAY_SIZE(codec_hw_info), codec_hw_info);

#define SPRD_CODEC_PGA_M(xname, xreg, xshift, max, tlv_array) \
	SOC_SINGLE_EXT_TLV(xname, xreg, xshift, max, 0, \
		sprd_pga_get, sprd_pga_put, tlv_array)

#define SPRD_CODEC_PGA_MAX_INVERT(xname, xreg, xshift, max, tlv_array) \
	SOC_SINGLE_EXT_TLV(xname, xreg, xshift, max, 1, \
		sprd_pga_get, sprd_pga_put, tlv_array)

#define SPRD_CODEC_MIXER(xname, xreg, xshift)\
	SOC_SINGLE_EXT(xname, xreg, xshift, 1, 0, \
		sprd_mixer_get, sprd_mixer_put)

#define SPRD_CODEC_AD_MIXER(xname, xreg, xshift)\
	SOC_SINGLE_EXT(xname, xreg, xshift, 1, 0, \
		snd_soc_dapm_get_volsw, snd_soc_dapm_put_volsw)

static const struct snd_kcontrol_new ao_gain_controls[] = {
	SOC_SINGLE_EXT_TLV("AO Playback Volume", SOC_REG(ANA_CDC8), AO_G_S,
			   15, 0, sprd_codec_spk_pga_get,
			   sprd_codec_spk_pga_put, ao_tlv),
};

static const struct snd_kcontrol_new ear_pga_controls[] = {
	SOC_SINGLE_EXT_TLV("EAR Playback Volume", SOC_REG(ANA_CDC8), RCV_G_S,
			   15, 0, sprd_codec_rcv_pga_get,
			   sprd_codec_rcv_pga_put, ear_tlv),
};

static const struct snd_kcontrol_new hpl_pga_controls[] = {
	SPRD_CODEC_PGA_MAX_INVERT("HPL Playback Volume",
				  SOC_REG(ANA_CDC8), HPL_G_S, 15, hp_tlv),
};

static const struct snd_kcontrol_new hpr_pga_controls[] = {
	SPRD_CODEC_PGA_MAX_INVERT("HPR Playback Volume",
				  SOC_REG(ANA_CDC8), HPR_G_S, 15, hp_tlv),
};

static const struct snd_kcontrol_new adc_1_pga_controls[] = {
	SPRD_CODEC_PGA_M("ADC_1 Capture Volume",
			 SOC_REG(ANA_CDC2), ADPGA_1_G_S, 7, adc_tlv),
};

static const struct snd_kcontrol_new adc_2_pga_controls[] = {
	SPRD_CODEC_PGA_M("ADC_2 Capture Volume",
			 SOC_REG(ANA_CDC2), ADPGA_2_G_S, 7, adc_tlv),
};

static const struct snd_kcontrol_new adc_3_pga_controls[] = {
	SPRD_CODEC_PGA_M("ADC_3 Capture Volume",
			 SOC_REG(ANA_CDC2), ADPGA_3_G_S, 7, adc_tlv),
};

static const struct snd_kcontrol_new vad_ad_pga_controls[] = {
	SPRD_CODEC_PGA_M("VAD Capture Volume",
			 SOC_REG(ANA_RSV3), VAD_PGA_G_S, 7, adc_tlv),
};

static const struct snd_kcontrol_new dac_pga_controls[] = {
	SPRD_CODEC_PGA_MAX_INVERT("DAC Playback Volume",
				  SOC_REG(ANA_DAC0), DA_IG_S, 3, dac_tlv),
};

/* ADC_1 Mixer */
static const struct snd_kcontrol_new adc_1_mixer_controls[] = {
	SPRD_CODEC_AD_MIXER("MIC1PGA_1 Switch", SOC_REG(ANA_CDC1),
			    SMIC1PGA_1_S),
	SPRD_CODEC_AD_MIXER("HPMICPGA_1 Switch", SOC_REG(ANA_CDC1),
			    SHMICPGA_1_S),
};

/* ADC_2 Mixer */
static const struct snd_kcontrol_new adc_2_mixer_controls[] = {
	SPRD_CODEC_AD_MIXER("MIC2PGA_2 Switch", SOC_REG(ANA_CDC1),
			    SMIC2PGA_2_S),
	SPRD_CODEC_AD_MIXER("HPMICPGA_2 Switch", SOC_REG(ANA_CDC1),
			    SHMICPGA_2_S),
};

/* ADC_3 Mixer */
static const struct snd_kcontrol_new adc_3_mixer_controls[] = {
	SPRD_CODEC_AD_MIXER("MIC3PGA_3 Switch", SOC_REG(ANA_CDC1),
			    SMIC3PGA_3_S),
	SPRD_CODEC_AD_MIXER("HPMICPGA_3 Switch", SOC_REG(ANA_CDC1),
			    SHMICPGA_3_S),
};

/* HPL Mixer */
static const struct snd_kcontrol_new hpl_mixer_controls[] = {
	SPRD_CODEC_MIXER("DACLHPL Switch", SND_SOC_NOPM, SDALHPL_HPL_S),
	SPRD_CODEC_MIXER("DACRHPL Switch", SND_SOC_NOPM, 0),
	SPRD_CODEC_MIXER("ADCLHPL Switch", SND_SOC_NOPM, 0),
	SPRD_CODEC_MIXER("ADCRHPL Switch", SND_SOC_NOPM, 0),
};

/* HPR Mixer */
static const struct snd_kcontrol_new hpr_mixer_controls[] = {
	SPRD_CODEC_MIXER("DACLHPR Switch", SND_SOC_NOPM, 0),
	SPRD_CODEC_MIXER("DACRHPR Switch", SND_SOC_NOPM, SDARHPR_HPR_S),
	SPRD_CODEC_MIXER("ADCLHPR Switch", SND_SOC_NOPM, 0),
	SPRD_CODEC_MIXER("ADCRHPR Switch", SND_SOC_NOPM, 0),
};

/* AO Mixer */
static const struct snd_kcontrol_new dacao_mixer_controls[] = {
	SPRD_CODEC_MIXER("AOL Switch", SND_SOC_NOPM, SDAAOL_AO_S),
	SPRD_CODEC_MIXER("AOR Switch", SND_SOC_NOPM, SDAAOR_AO_S),
	SPRD_CODEC_MIXER("ADCLAOL Switch", SND_SOC_NOPM, 0),
	SPRD_CODEC_MIXER("ADCRAOL Switch", SND_SOC_NOPM, 0),
};

static const struct snd_kcontrol_new ear_hpl_mixer_controls[] = {
	SPRD_CODEC_MIXER("DACHPL Switch", SND_SOC_NOPM, SDAHPL_RCV_S),
};

static const struct snd_kcontrol_new ear_aol_mixer_controls[] = {
	SPRD_CODEC_MIXER("DACAOL Switch", SND_SOC_NOPM, SDAAOL_RCV_S),
};

static const struct snd_kcontrol_new loop_controls[] = {
	SOC_SINGLE_EXT("switch", SND_SOC_NOPM, 0,
		       1, 0, snd_soc_dapm_get_volsw, snd_soc_dapm_put_volsw),
	SOC_SINGLE_EXT("switch", SND_SOC_NOPM, 0,
		       1, 0, snd_soc_dapm_get_volsw, snd_soc_dapm_put_volsw),
	SOC_SINGLE_EXT("switch", SND_SOC_NOPM, 0,
		       1, 0, snd_soc_dapm_get_volsw, snd_soc_dapm_put_volsw),
	SOC_SINGLE_EXT("switch", SND_SOC_NOPM, 0,
		       1, 0, snd_soc_dapm_get_volsw, snd_soc_dapm_put_volsw),
};

static const struct snd_kcontrol_new da_mode_switch =
	SOC_DAPM_SINGLE_VIRT("Switch", 1);

static const struct snd_kcontrol_new virt_output_switch =
	SOC_DAPM_SINGLE_VIRT("Switch", 1);

static const struct snd_kcontrol_new aud_adc_switch[] = {
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
};

static const struct snd_kcontrol_new dac_ao_hp_switch[] = {
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
};

static const struct snd_kcontrol_new vad_ad_mic_switch[] = {
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
};

static const struct snd_kcontrol_new vad_ad_virt_switch[] = {
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
	SOC_DAPM_SINGLE_VIRT("Switch", 1),
};

static const struct snd_kcontrol_new hp_virt_switch =
	SOC_DAPM_SINGLE_VIRT("Switch", 1);


static int sprd_codec_clk26m_sinout(struct sprd_codec_priv *sprd_codec,
				    bool clk_on)
{
	unsigned int regval = 0;
	int ret = 0;

	regmap_read(sprd_codec->aon_top_apb, sprd_codec->clk26m_sinout_pmic_reg,
		    &regval);
	sp_asoc_pr_dbg("%s clk26m_sinout_pmic, ret %d, access value 0x%x\n",
		       __func__, ret, regval);
	ret = regmap_update_bits(sprd_codec->aon_top_apb,
		sprd_codec->clk26m_sinout_pmic_reg,
		sprd_codec->clk26m_sinout_pmic_mask,
		clk_on ? sprd_codec->clk26m_sinout_pmic_mask : 0);
	regmap_read(sprd_codec->aon_top_apb, sprd_codec->clk26m_sinout_pmic_reg,
		    &regval);
	sp_asoc_pr_dbg("%s update clk26m_sinout_pmic, ret %d, access value 0x%x\n",
		       __func__, ret, regval);

	return ret;
}

static const u16 ocp_pfm_cfg_table[16] = {
	0x0406, 0x1618, 0x292b, 0x3a3b, 0x4344, 0x5457, 0x6668, 0x787a,
	0x8082, 0x9095, 0xa4a7, 0xb6b8, 0xc0c0, 0xd0d3, 0xe3e5, 0xf5f6
};

static int sprd_codec_power_get(struct device *dev, struct regulator **regu,
				const char *id)
{
	if (!*regu) {
		*regu = regulator_get(dev, id);
		if (IS_ERR(*regu)) {
			pr_err("ERR:Failed to request %ld: %s\n",
			       PTR_ERR(*regu), id);
			*regu = 0;
			return -1;
		}
	}
	return 0;
}

static int sprd_codec_power_put(struct regulator **regu)
{
	if (*regu) {
		regulator_set_mode(*regu, REGULATOR_MODE_NORMAL);
		regulator_disable(*regu);
		regulator_put(*regu);
		*regu = 0;
	}
	return 0;
}

static void codec_digital_reg_restore(struct snd_soc_component *codec)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	mutex_lock(&sprd_codec->digital_enable_mutex);
	if (sprd_codec->digital_enable_count)
		arch_audio_codec_digital_reg_enable_v2(codec->dev);
	mutex_unlock(&sprd_codec->digital_enable_mutex);
}

static int dig_access_disable_put(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	bool disable = !!ucontrol->value.integer.value[0];

	mutex_lock(&sprd_codec->dig_access_mutex);
	pr_info("%s, disable = %d, dig_access_en = %d\n", __func__,
		disable, sprd_codec->dig_access_en);

	if (disable == sprd_codec->user_dig_access_dis) {
		mutex_unlock(&sprd_codec->dig_access_mutex);
		return 0;
	}
	if (disable) {
		sp_asoc_pr_info("%s, disable agdsp access\n", __func__);
		dev_err(codec->dev, "%s, dev->power.usage_count = %d\n", __func__,
			atomic_read(&codec->dev->power.usage_count));
		sprd_codec->user_dig_access_dis = disable;
		pm_runtime_mark_last_busy(codec->dev);
		pm_runtime_put_autosuspend(codec->dev);
		dev_err(codec->dev, "%s, dev->power.usage_count = %d\n", __func__,
			atomic_read(&codec->dev->power.usage_count));
	} else {
		sp_asoc_pr_info("%s, enable agdsp access\n", __func__);
		dev_err(codec->dev, "%s, dev->power.usage_count = %d\n", __func__,
			atomic_read(&codec->dev->power.usage_count));
		if (pm_runtime_get_sync(codec->dev) < 0) {
			dev_err(codec->dev, "%s, agdsp_access_enable failed!\n", __func__);
			mutex_unlock(&sprd_codec->dig_access_mutex);
			return -EIO;
		}
		dev_err(codec->dev, "%s, dev->power.usage_count = %d\n", __func__,
			atomic_read(&codec->dev->power.usage_count));
		codec_digital_reg_restore(codec);
		sprd_codec->user_dig_access_dis = disable;
	}

	mutex_unlock(&sprd_codec->dig_access_mutex);

	return 0;
}

static int dig_access_disable_get(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->user_dig_access_dis;

	return 0;
}

static int dig_access_disable_check_put(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	bool check = !!ucontrol->value.integer.value[0];

	mutex_lock(&sprd_codec->dig_access_mutex);
	pr_info("%s, check = %d, sprd_codec->user_dig_access_dis = %d\n",
		__func__, check, sprd_codec->user_dig_access_dis);
	if (check && sprd_codec->user_dig_access_dis) {
		sp_asoc_pr_info("%s, need to fix up power usage_count = %d\n",
				__func__, atomic_read(&codec->dev->power.usage_count));
		pm_runtime_get_sync(codec->dev);
		pm_runtime_get_sync(codec->dev);
		sprd_codec->user_dig_access_dis = false;
	}
	mutex_unlock(&sprd_codec->dig_access_mutex);

	sprd_codec->user_dig_access_dis_check = check;

	return 0;
}

static int dig_access_disable_check_get(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->user_dig_access_dis_check;

	return 0;
}

static const char *get_event_name(int event)
{
	const char *ev_name;

	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		ev_name = "PRE_PMU";
		break;
	case SND_SOC_DAPM_POST_PMU:
		ev_name = "POST_PMU";
		break;
	case SND_SOC_DAPM_PRE_PMD:
		ev_name = "PRE_PMD";
		break;
	case SND_SOC_DAPM_POST_PMD:
		ev_name = "POST_PMD";
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		return 0;
	}

	return ev_name;
}

/* unit: ms */
static void sprd_codec_wait(u32 wait_time)
{
	pr_debug("%s %d ms\n", __func__, wait_time);

	if (wait_time < 0)
		return;
	if (wait_time < 20)
		usleep_range(wait_time * 1000, wait_time * 1000 + 200);
	else
		msleep(wait_time);
}

static int sprd_codec_read_efuse(struct platform_device *pdev,
				 const char *cell_name, u32 *data)
{
	struct nvmem_cell *cell;
	u32 calib_data = 0;
	void *buf;
	size_t len;

	cell = nvmem_cell_get(&pdev->dev, cell_name);
	if (IS_ERR(cell))
		return PTR_ERR(cell);

	buf = nvmem_cell_read(cell, &len);
	nvmem_cell_put(cell);

	if (IS_ERR(buf))
		return PTR_ERR(buf);

	memcpy(&calib_data, buf, min(len, sizeof(u32)));
	*data = calib_data;
	kfree(buf);

	return 0;
}

static int sprd_pga_get(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_dapm_context *dapm =
		 snd_soc_dapm_kcontrol_dapm(kcontrol);
	struct snd_soc_component *codec = snd_soc_dapm_to_component(dapm);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	unsigned int mask = BIT(fls(mc->max)) - 1;
	unsigned int val;

	val = snd_soc_component_read(codec, mc->reg);
	val = (val >> mc->shift) & mask;

	ucontrol->value.integer.value[0] = val;
	return 0;
}

static int sprd_pga_put(struct snd_kcontrol *kcontrol,
			struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_dapm_context *dapm =
		 snd_soc_dapm_kcontrol_dapm(kcontrol);
	struct snd_soc_component *codec = snd_soc_dapm_to_component(dapm);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	unsigned int mask = BIT(fls(mc->max)) - 1;
	unsigned int val = ucontrol->value.integer.value[0];

	snd_soc_component_update_bits(codec, mc->reg,
			    mask << mc->shift,
			    val << mc->shift);

	return 0;
}

static int sprd_codec_spk_pga_get(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_dapm_context *dapm =
		 snd_soc_dapm_kcontrol_dapm(kcontrol);
	struct snd_soc_component *codec = snd_soc_dapm_to_component(dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->spk_dg;
	return 0;
}

static int sprd_codec_spk_pga_put(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_dapm_context *dapm =
		 snd_soc_dapm_kcontrol_dapm(kcontrol);
	struct snd_soc_component *codec = snd_soc_dapm_to_component(dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	sprd_codec->spk_dg = ucontrol->value.integer.value[0];
	if (sprd_codec->psg_state > PSG_STATE_BOOST_LARGE_GAIN)
		ucontrol->value.integer.value[0] = sprd_codec->spk_fall_dg;

	sp_asoc_pr_info("%s Speaker path keep unmute %s\n", __func__,
					STR_ON_OFF(sprd_codec->spk_unmute_flag));

	if (sprd_codec->spk_unmute_flag)
		sprd_pga_put(kcontrol, ucontrol);

	return 0;
}

static int sprd_codec_rcv_pga_get(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_dapm_context *dapm =
		 snd_soc_dapm_kcontrol_dapm(kcontrol);
	struct snd_soc_component *codec = snd_soc_dapm_to_component(dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->rcv_dg;
	return 0;
}

static int sprd_codec_rcv_pga_put(struct snd_kcontrol *kcontrol,
				  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_dapm_context *dapm =
		 snd_soc_dapm_kcontrol_dapm(kcontrol);
	struct snd_soc_component *codec = snd_soc_dapm_to_component(dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	sprd_codec->rcv_dg = ucontrol->value.integer.value[0];

	sp_asoc_pr_info("%s RCV path keep unmute %s\n", __func__,
					STR_ON_OFF(sprd_codec->spk_unmute_flag));

	if (sprd_codec->spk_unmute_flag)
		sprd_pga_put(kcontrol, ucontrol);

	return 0;
}

static int sprd_mixer_get(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_dapm_context *dapm =
		 snd_soc_dapm_kcontrol_dapm(kcontrol);
	struct snd_soc_component *codec = snd_soc_dapm_to_component(dapm);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	unsigned int val;

	val = sprd_codec->dac_switch & (1 << mc->shift);
	ucontrol->value.integer.value[0] = val;

	sp_asoc_pr_info("dac switch 0x%x,shift %d, get %d\n",
			sprd_codec->dac_switch, mc->shift,
			(int)ucontrol->value.integer.value[0]);

	return 0;
}

static int sprd_mixer_put(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_dapm_context *dapm =
		 snd_soc_dapm_kcontrol_dapm(kcontrol);
	struct snd_soc_component *codec = snd_soc_dapm_to_component(dapm);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	unsigned int val;

	val = 1 << mc->shift;
	if (ucontrol->value.integer.value[0])
		sprd_codec->dac_switch |= val;
	else
		sprd_codec->dac_switch &= ~val;

	sp_asoc_pr_info("dac switch 0x%x,shift %d,set %d\n",
			sprd_codec->dac_switch, mc->shift,
			(int)ucontrol->value.integer.value[0]);

	snd_soc_dapm_put_volsw(kcontrol, ucontrol);
	return 0;
}

static int sprd_codec_reg_read_poll_timeout(struct snd_soc_component *codec,
					    unsigned int addr,
					    unsigned int check1,
					    unsigned int check2,
					    unsigned int sleep_us,
					    unsigned int timeout_us)
{
	ktime_t timeout = ktime_add_us(ktime_get(), timeout_us);
	unsigned int cond;
	int val;

	might_sleep_if(sleep_us);
	for (;;) {
		val = snd_soc_component_read(codec, addr);
		if (val < 0)
			break;

		cond = ((val & check1) && (val & check2));
		if (cond)
			break;

		if (timeout_us && ktime_compare(ktime_get(), timeout) > 0) {
			val = snd_soc_component_read(codec, addr);
			if (val >= 0)
				cond = ((val & check1) && (val & check2));
			sp_asoc_pr_info("%s val %d 0x%x, check1 0x%x, check2 0x%x, cond 0x%x\n",
					__func__, val, val, check1, check2,
					cond);
			break;
		}
		if (sleep_us)
			usleep_range((sleep_us >> 2) + 1, sleep_us);
	}

	return (val < 0) ? val : (cond ? 0 : -ETIMEDOUT);
}

static void update_switch(struct snd_soc_component *codec, u32 path, u32 on)
{
	u32 val = 0;
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	if (on)
		val = sprd_codec->dac_switch & path;
	sp_asoc_pr_info("%s path 0x%x, on %d, dac_switch 0x%x, val 0x%x\n",
			__func__, path, on, sprd_codec->dac_switch, val);
	snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC9), path, val);
}

static inline void sprd_codec_vcm_v_sel(struct snd_soc_component *codec, int v_sel)
{
/* yintang marked for compiling.
 * int mask;
 * int val;
 * sp_asoc_pr_dbg("VCM Set %d\n", v_sel);
 * mask = VB_V_MASK << VB_V;
 * val = (v_sel << VB_V) & mask;
 * snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU1), mask, val);
 */
}

static void sprd_daao_thd_n(struct snd_soc_component *codec)
{
	snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC2), DAAO_BUF_ITRIM,
			    0);
}

static void sprd_dac_path_set(struct snd_soc_component *codec)
{
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG1),
				BIT_RG_AUD_DAC_MODE(0x3),
				BIT_RG_AUD_DAC_MODE(0x0));
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG0),
				BIT_RG_CLK_DAC_SOFT_RST,
				BIT_RG_CLK_DAC_SOFT_RST);
	udelay(10);
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG0),
				BIT_RG_CLK_DAC_SOFT_RST, 0);
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG3),
				BIT_RG_DNS_DLY_SEL(0x3),
				BIT_RG_DNS_DLY_SEL(0x0));

	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG1),
				BIT_RG_AUD_DA0_PATH_DATA_SEL, 0);
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG1),
				BIT_RG_AUD_DA1_PATH_DATA_SEL, 0);
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG1),
				BIT_RG_AUD_DA2_PATH_DATA_SEL, 0);

	//ET
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG3),
				BIT_RG_DAC01_DEM_BYPASS, 0);
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG3),
				BIT_RG_DAC2_DEM_BYPASS, 0);
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ET2),
				BIT_RG_AUD_ET_HOLD_MS(0xFFFF),
				BIT_RG_AUD_ET_HOLD_MS(0x1388));
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ET3),
				BIT_RG_AUD_ET_MAX_SET(0x7F),
				BIT_RG_AUD_ET_MAX_SET(0x20));
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ET3),
				BIT_RG_AUD_ET_VTRIG(0x7F),
				BIT_RG_AUD_ET_VTRIG(0xF));
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ET0),
				BIT_RG_AUD_ET_MAX_SEL(0x7),
				BIT_RG_AUD_ET_MAX_SEL(0x3));
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ET0),
				BIT_RG_AUD_CP_V_AUTO, 0);
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ET0),
				BIT_RG_AUD_CP_VIN_S, BIT_RG_AUD_CP_VIN_S);
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ET0),
				BIT_RG_AUD_DALR_ET_EN, BIT_RG_AUD_DALR_ET_EN);
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ET0),
				BIT_RG_AUD_DAS_ET_EN, 0);
}

static int daao_os_event(struct snd_soc_dapm_widget *w,
			 struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		sprd_dac_path_set(codec);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG0),
				BIT_RG_DAC_SPK_EN, BIT_RG_DAC_SPK_EN);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG0),
				BIT_RG_DAC_HPR_EN, BIT_RG_DAC_HPR_EN);

		sprd_daao_thd_n(codec);

		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC2), DAAO_OS_EN,
				    DAAO_OS_EN);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC2), DAAO_OS_INV, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC2), DAAO_OS_D(0x7),
				    DAAO_OS_D(0x0));
		break;
	case SND_SOC_DAPM_POST_PMU:
		break;
	case SND_SOC_DAPM_PRE_PMD:
		break;
	case SND_SOC_DAPM_POST_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC2), DAAO_OS_EN, 0);
		break;
	default:
		break;
	}

	return 0;
}

static inline void sprd_codec_inter_pa_init(struct sprd_codec_priv *sprd_codec)
{
	sprd_codec->inter_pa.setting.DTRI_F_sel = 0x2;
	sprd_codec->spk_fall_dg = 0x1;
}

static void sprd_hp_thd_n(struct snd_soc_component *codec)
{
	int val, mask;

	pr_info("%s in\n", __func__);

	val = DALDO_V(0x3) | DALDO_TRIM(0xf);
	mask = DALDO_V(0x3) | DALDO_TRIM(0xf);

	snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), DAHP_BUF_ITRIM,
			DAHP_BUF_ITRIM);
	snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC0), mask, val);
}

static int codec_widget_event(struct snd_soc_dapm_widget *w,
			      struct snd_kcontrol *kcontrol, int event)
{
	sp_asoc_pr_dbg("'%s' %s\n", w->name, get_event_name(event));
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
	case SND_SOC_DAPM_POST_PMU:
		break;
	case SND_SOC_DAPM_PRE_PMD:
	case SND_SOC_DAPM_POST_PMD:
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		break;
	}

	return 0;
}

static int ao_en_event(struct snd_soc_dapm_widget *w,
		       struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);

	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
	case SND_SOC_DAPM_POST_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC10), AO_EN, AO_EN);
		/* test, wait lineout to stable */
		/* mdelay(1); */
		break;
	case SND_SOC_DAPM_PRE_PMD:
	case SND_SOC_DAPM_POST_PMD:
		/* test, wait ucp1301 close completely */
		/* mdelay(1); */
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC10), AO_EN, 0);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		break;
	}

	return 0;
}

static int sdaaol_ao_event(struct snd_soc_dapm_widget *w,
			   struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	update_switch(codec, SDAAOL_AO, on);

	return 0;
}

static int sdaaor_ao_event(struct snd_soc_dapm_widget *w,
			   struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	update_switch(codec, SDAAOR_AO, on);

	return 0;
}

static int fdin_dvld_check_event(struct snd_soc_dapm_widget *w, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	int on = !!SND_SOC_DAPM_EVENT_ON(event);
	int j;

	/* check further, do something in PMD? */
	if (sprd_codec->rcv_pop_ramp && on) {
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC8),
				    RCV_G(0xf),
				    RCV_G(0x4));
		for (j = 3; j >= 0; j--) {
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC8),
					    RCV_G(0xf), RCV_G(j));
			usleep_range(100, 110);
		}
	}

	sp_asoc_pr_info("%s on %d\n", __func__, on);
	if (!on)
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC10), RCV_EN, 0);

	return 0;
}

static int dahpl_chn_en(struct snd_soc_component *codec, bool on_off)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	static int count_en;
	int ret = 0;

	if (on_off) {
		ret = regulator_enable(sprd_codec->dahpl_chn);
		if (ret) {
			pr_err("%s dahpl_chn regulator enable failed",
			       __func__);
			return ret;
		}
		count_en++;
	} else {
		regulator_disable(sprd_codec->dahpl_chn);
		count_en--;
	}
	pr_info("%s on_off %d, count_en %d", __func__, on_off, count_en);

	return 0;
}

static int sdaaol_rcv_event(struct snd_soc_dapm_widget *w,
			    struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	update_switch(codec, SDAAOL_RCV, on);
	fdin_dvld_check_event(w, event);

	return 0;
}

static int sdahpl_rcv_event(struct snd_soc_dapm_widget *w,
			    struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	update_switch(codec, SDAHPL_RCV, on);
	fdin_dvld_check_event(w, event);

	return 0;
}

static int sdm_dc_os_event(struct snd_soc_dapm_widget *w,
			   struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	if (on)
		sprd_codec_audif_dc_os_set(codec, 0);

	return 0;
}

static int dahp_os_event(struct snd_soc_dapm_widget *w,
			 struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	u16 val;
	int ret = 0;

	sp_asoc_pr_info("'%s' %s, dahp_os_inv %d, dahp_os_d %d\n",
			w->name, get_event_name(event), sprd_codec->dahp_os_inv,
			sprd_codec->dahp_os_d);

	switch (event) {
	case SND_SOC_DAPM_POST_PMU:
		sprd_dac_path_set(codec);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG0),
				BIT_RG_DAC_HPL_EN, BIT_RG_DAC_HPL_EN);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG0),
				BIT_RG_DAC_HPR_EN, BIT_RG_DAC_HPR_EN);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), DAHP_OS_EN,
				    DAHP_OS_EN);
		sprd_hp_thd_n(codec);
		if (sprd_codec->dahp_os_inv == INVERT_MODE)
			snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1),
					    DAHP_OS_INV, DAHP_OS_INV);

		if (sprd_codec->dahp_os_d)
			val = sprd_codec->dahp_os_d;
		else
			val = 0x0;
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), DAHP_OS_D(0x7),
				    DAHP_OS_D(val));
		break;
	case SND_SOC_DAPM_PRE_PMD:
	case SND_SOC_DAPM_POST_PMD:
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int drv_soft_t_event(struct snd_soc_dapm_widget *w,
			    struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s, drv_soft_t %d\n", w->name,
			get_event_name(event), sprd_codec->drv_soft_t);
	switch (event) {
	case SND_SOC_DAPM_POST_PMU:
		/* needn't to update regs when drv_soft_t is 0 */
		if (sprd_codec->drv_soft_t)
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC12),
					    DRV_SOFT_T(0x7),
					    DRV_SOFT_T(sprd_codec->drv_soft_t));
		//new add
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC12), DRV_CPDLY_PD | HPSW_NEGV_SEL,
				    DRV_CPDLY_PD | HPSW_NEGV_SEL);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC12), HP_RSV(0x1f),
				    HP_RSV(0x2));
		break;
	case SND_SOC_DAPM_PRE_PMD:
		/* check further */
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static enum DA_BUF_CAL_MODE_TYPE
get_dccal_mode(struct sprd_codec_priv *sprd_codec,
	       enum DA_BUF_CAL_MODE_TYPE mode)
{
	enum DA_BUF_CAL_MODE_TYPE dccal_mode;

	dccal_mode = mode;

	sp_asoc_pr_info("dccal select %s %s %s\n",
			da_buf_cal_mode_txt[dccal_mode],
			(mode == dccal_mode) ? "" : "from",
			(mode == dccal_mode) ? "" : da_buf_cal_mode_txt[mode]);
	return dccal_mode;
}

static int daaol_en_event(struct snd_soc_dapm_widget *w,
			  struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	enum DA_BUF_CAL_MODE_TYPE dccal_mode;
	bool need_check_cali = false;
	int ret = 0;

	sp_asoc_pr_info("%s '%s' %s\n", __func__, w->name, get_event_name(event));
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
	case SND_SOC_DAPM_POST_PMU:
		dccal_mode = get_dccal_mode(sprd_codec,
					    sprd_codec->daaol_buf_dccal);
		switch (dccal_mode) {
		case HW_CAL_MODE:
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAAOL_BUF_CAL_MODE_SEL, 0);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAAOL_BUF_DCCAL_EN,
					    DAAOL_BUF_DCCAL_EN);
			need_check_cali = true;
			break;
		case SW_CAL_MODE:
		case NOT_CAL:
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAAOL_BUF_DCCAL_EN, 0);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAAOL_BUF_CAL_MODE_SEL,
					    DAAOL_BUF_CAL_MODE_SEL);
			break;
		default:
			ret = -EINVAL;
			pr_err("daaol_buf_dccal error %d\n",
			       sprd_codec->daaol_buf_dccal);
		}
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC2),
				    DAAOL_EN, DAAOL_EN);

		if (need_check_cali) {
			udelay(10);
			ret = sprd_codec_reg_read_poll_timeout(codec,
				SOC_REG(ANA_CDC7),
				DAAOL_VRPBUF_CAL_DONE,
				DAAOL_VRNBUF_CAL_DONE,
				DAC_CAL_POLL_DELAY_US,
				DAC_CAL_DONE_TIMEOUT);
			if (ret)
				pr_err("%s check cal_done failed %d\n",
				       __func__, ret);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_DACAL6),
					    0xFFFF, 0x1034);
		}
		break;
	case SND_SOC_DAPM_PRE_PMD:
	case SND_SOC_DAPM_POST_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DACAL6),
					    0xFFFF, 0x0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC2),
				    DAAOL_EN, 0);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int daaor_en_event(struct snd_soc_dapm_widget *w,
			  struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	enum DA_BUF_CAL_MODE_TYPE dccal_mode;
	bool need_check_cali = false;
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
	case SND_SOC_DAPM_POST_PMU:
		dccal_mode = get_dccal_mode(sprd_codec,
					    sprd_codec->daaor_buf_dccal);
		switch (dccal_mode) {
		case HW_CAL_MODE:
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAAOR_BUF_CAL_MODE_SEL, 0);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAAOR_BUF_DCCAL_EN,
					    DAAOR_BUF_DCCAL_EN);
			need_check_cali = true;
			break;
		case SW_CAL_MODE:
		case NOT_CAL:
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAAOR_BUF_DCCAL_EN, 0);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAAOR_BUF_CAL_MODE_SEL,
					    DAAOR_BUF_CAL_MODE_SEL);
			break;
		default:
			ret = -EINVAL;
			pr_err("daaor_buf_dccal %d error\n",
			       sprd_codec->daaor_buf_dccal);
		}
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC2),
				    DAAOR_EN, DAAOR_EN);

		if (need_check_cali) {
			udelay(10);
			ret = sprd_codec_reg_read_poll_timeout(codec,
					SOC_REG(ANA_CDC7),
					DAAOR_VRPBUF_CAL_DONE,
					DAAOR_VRNBUF_CAL_DONE,
					DAC_CAL_POLL_DELAY_US,
					DAC_CAL_DONE_TIMEOUT);
			if (ret)
				pr_err("%s check cal_done failed %d\n",
				       __func__, ret);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_DACAL7),
					    0xFFFF, 0x1C30);
		}
		break;
	case SND_SOC_DAPM_PRE_PMD:
	case SND_SOC_DAPM_POST_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DACAL7),
					    0xFFFF, 0x0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC2),
				    DAAOR_EN, 0);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static void hp_dac_re_cali(struct snd_soc_component *codec, int hp_vrn, int hp_vrp, int reg)
{
	int vrp_new = 0x0, vrn_new = 0x0;
	int vrp = 0x0, vrn = 0x0;

	vrn = sprd_codec_read(codec, SOC_REG(ANA_CDC20)) & 0x1ff;
	pr_info("%s vrn = 0x%x\n", __func__, vrn);
	if (vrn >= (0x1ff - hp_vrn))
		vrn_new = 0x1ff;
	else if ((vrn >= 0x1c0 && vrn < (0x1ff - hp_vrn)))
		vrn_new = vrn + hp_vrn;
	else if ((vrn >= (0x180 + hp_vrn) && vrn <= 0x1bf))
		vrn_new = vrn - hp_vrn;
	else if ((vrn >= 0x180 && vrn < (0x180 + hp_vrn))) {
		vrn_new = hp_vrn - (vrn - 0x180) + 0x1c0;
	} else if (vrn < 0x180) {
		vrn_new = 0x1c0;
	} else {
		pr_warn("%s wrong vrn : 0x%x\n", __func__, vrn);
		return;
	}
	snd_soc_component_update_bits(codec, SOC_REG(reg), 0xFFFF, (hp_vrn << 8));
	vrn = sprd_codec_read(codec, SOC_REG(ANA_CDC20)) & 0x1ff;
	pr_info("read vrn: %s vrn 0x%x, vrn_new 0x%x\n", __func__, vrn, vrn_new);
	if (vrn_new == vrn)
		pr_info("%s hp vrn re cali success!\n", __func__);
	else
		pr_err("%s hp vrn re cali failed!\n", __func__);

	vrp = sprd_codec_read(codec, SOC_REG(ANA_CDC19)) & 0x1ff;
	pr_info("%s vrp = 0x%x\n", __func__, vrp);
	if (vrp >= (0x1ff - hp_vrp))
		vrp_new = 0x1ff;
	else if (vrp >= 0x1c0 && vrp < (0x1ff - hp_vrp))
		vrp_new = vrp + hp_vrp;
	else if (vrp >= (0x180 + hp_vrp) && vrp <= 0x1bf)
		vrp_new = vrp - hp_vrp;
	else if (vrp >= 0x180 && vrp < (0x180 + hp_vrp))
		vrp_new = hp_vrp - (vrp - 0x180) + 0x1c0;
	else if (vrp < 0x180)
		vrp_new = 0x1c0;
	else {
		pr_warn("%s wrong vrp : 0x%x\n", __func__, vrp);
		return;
	}
	snd_soc_component_update_bits(codec, SOC_REG(reg), 0xFFFF, (hp_vrn << 8) | hp_vrp);
	vrp = sprd_codec_read(codec, SOC_REG(ANA_CDC19)) & 0x1ff;
	pr_info("read vrp: %s vrp 0x%x, vrp_new 0x%x\n", __func__, vrp, vrp_new);
	if (vrp_new == vrp)
		pr_info("%s hp vrp re cali success!\n", __func__);
	else
		pr_err("%s hp vrp re cali failed!\n", __func__);
}

#define DAHPL_VRPBUF_OFFSET	0x28
#define DAHPL_VRNBUF_OFFSET	0x10
#define DAHPR_VRPBUF_OFFSET	0x29
#define DAHPR_VRNBUF_OFFSET	0x1C

static void hp_chn_en(struct snd_soc_component *codec, bool hp_en)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	unsigned int hp_en_type;

	switch (sprd_codec->hp_chn_type) {
	case HP_LR_TYPE:
		hp_en_type = HPL_EN | HPR_EN;
		break;
	case HP_R_TYPE:
		hp_en_type = HPR_EN;
		break;
	case HP_L_TYPE:
		hp_en_type = HPL_EN;
		break;
	default:
		hp_en_type = HPL_EN | HPR_EN;
	}

	if (hp_en)
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC10), hp_en_type,
			hp_en_type);
	else
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC10), hp_en_type,
			0);
}


static int hp_re_cali_event(struct snd_soc_dapm_widget *w,
			  struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	enum DA_BUF_CAL_MODE_TYPE dccal_mode;
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
	case SND_SOC_DAPM_POST_PMU:
		dccal_mode = get_dccal_mode(sprd_codec,
					    sprd_codec->dahpl_buf_dccal);
		switch (dccal_mode) {
		case HW_CAL_MODE:
			hp_chn_en(codec, false);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), DAHPL_EN,
				    DAHPL_EN);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAHPL_BUF_CAL_MODE_SEL, 0);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAHPL_BUF_DCCAL_EN,
					    DAHPL_BUF_DCCAL_EN);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC15),
				DAL_VRPBUF_CALI(0x1ff), DAL_VRPBUF_CALI(0x0));
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC16),
				DAL_VRNBUF_CALI(0x1ff), DAL_VRNBUF_CALI(0x0));
			snd_soc_component_update_bits(codec, SOC_REG(ANA_DACAL4),
				0xFFFF, 0);

			udelay(1000);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), 0xFFFF, 0);
			udelay(1000);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), DAHP_OS_EN,
				    DAHP_OS_EN);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), DAHPL_EN,
				    DAHPL_EN);
			udelay(1000);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC6),
				DA_BUF_CALO_SEL(0x3), DA_BUF_CALO_SEL(0));
			ret = sprd_codec_reg_read_poll_timeout(codec,
					SOC_REG(ANA_CDC7),
					DAHPL_VRPBUF_CAL_DONE,
					DAHPL_VRNBUF_CAL_DONE,
					DAC_CAL_POLL_DELAY_US,
					DAC_CAL_DONE_TIMEOUT);
			if (ret)
				pr_info("%s check cal_done failed %d\n",
				       __func__, ret);
			hp_dac_re_cali(codec, DAHPL_VRNBUF_OFFSET, DAHPL_VRPBUF_OFFSET, ANA_DACAL4);

			snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), DAHPR_EN,
				    DAHPR_EN);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
				DAHPR_BUF_CAL_MODE_SEL, 0);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
				DAHPR_BUF_DCCAL_EN, DAHPR_BUF_DCCAL_EN);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC17),
				DAR_VRPBUF_CALI(0x1ff), DAR_VRPBUF_CALI(0x0));
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC18),
				DAR_VRNBUF_CALI(0x1ff), DAR_VRNBUF_CALI(0x0));
			snd_soc_component_update_bits(codec, SOC_REG(ANA_DACAL5),
				0xFFFF, 0);

			udelay(1000);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), DAHPR_EN,
				    DAHPR_EN);
			udelay(1000);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC6),
				DA_BUF_CALO_SEL(0x3), DA_BUF_CALO_SEL(1));
			ret = sprd_codec_reg_read_poll_timeout(codec,
					SOC_REG(ANA_CDC7),
					DAHPR_VRPBUF_CAL_DONE,
					DAHPR_VRNBUF_CAL_DONE,
					DAC_CAL_POLL_DELAY_US,
					DAC_CAL_DONE_TIMEOUT);
			if (ret)
				pr_info("%s check cal_done failed %d\n",
				       __func__, ret);
			hp_dac_re_cali(codec, DAHPR_VRNBUF_OFFSET, DAHPR_VRPBUF_OFFSET, ANA_DACAL5);

			hp_chn_en(codec, true);
			break;
		case SW_CAL_MODE:
		case NOT_CAL:
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAHPL_BUF_DCCAL_EN, 0);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAHPL_BUF_CAL_MODE_SEL,
					    DAHPL_BUF_CAL_MODE_SEL);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAHPR_BUF_DCCAL_EN, 0);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC5),
					    DAHPR_BUF_CAL_MODE_SEL,
					    DAHPR_BUF_CAL_MODE_SEL);
			break;
		default:
			ret = -EINVAL;
			pr_err("%s cal mode %d error\n", __func__,
			       sprd_codec->dahpl_buf_dccal);
		}
		break;
	case SND_SOC_DAPM_PRE_PMD:
	case SND_SOC_DAPM_POST_PMD:
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int dahpl_en_event(struct snd_soc_dapm_widget *w,
			  struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
	case SND_SOC_DAPM_POST_PMU:
		dahpl_chn_en(codec, true);
		break;
	case SND_SOC_DAPM_PRE_PMD:
	case SND_SOC_DAPM_POST_PMD:
		dahpl_chn_en(codec, false);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int dahpr_en_event(struct snd_soc_dapm_widget *w,
			  struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
	case SND_SOC_DAPM_POST_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), DAHPR_EN,
				    DAHPR_EN);
		usleep_range(20, 30);
		break;
	case SND_SOC_DAPM_PRE_PMD:
	case SND_SOC_DAPM_POST_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), DAHPR_EN, 0);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static void sprd_codec_power_disable(struct snd_soc_component *codec)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ADEBUG();

	arch_audio_codec_analog_disable();
	sprd_codec_audif_clk_enable(codec, 0);
	regulator_set_mode(sprd_codec->vb, REGULATOR_MODE_STANDBY);
}

static void sprd_codec_power_enable(struct snd_soc_component *codec)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	int ret = 0;

	ADEBUG();

	arch_audio_codec_analog_enable();
	sprd_codec_audif_clk_enable(codec, 1);

	ret = regulator_enable(sprd_codec->bg);
	if (ret) {
		pr_err("%s bg regulator enable failed",
			    __func__);
		return;
	}
	regulator_set_mode(sprd_codec->vb, REGULATOR_MODE_NORMAL);
}

static void sprd_codec_ap_adc_power_on(struct snd_soc_component *codec, bool on)
{
	if (!on) {
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC3),
				    PGA_ADC_IBIAS_SEL(0xf),
				    PGA_ADC_IBIAS_SEL(0));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC3),
				    PGA_ADC_VCMI_V(0x3), PGA_ADC_VCMI_V(0x3));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC3), ADC_VREFP_V(0x3),
				    ADC_VREFP_V(0x3));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC21),
				    VAD_ADPGA_IBIAS_EN, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL1), DIG_OSC_LDO_EN,
				    0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL1), DIG_OSC_EN, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL1), DIG_CLK_OSC_EN,
				    0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL1), DIG_CLK_INTC_EN,
				    DIG_CLK_INTC_EN);
		return;
	}

	//mode setting
	snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC3), PGA_ADC_IBIAS_SEL(0xf),
			    PGA_ADC_IBIAS_SEL(0xc));
	snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC3), PGA_ADC_VCMI_V(0x3),
			    PGA_ADC_VCMI_V(0x1));//check further, why this value can't be set
	snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC3), ADC_VREFP_V(0x3),
			    ADC_VREFP_V(0x1));//check further, why this value can't be set
	snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC21), VAD_ADPGA_IBIAS_EN,
			    VAD_ADPGA_IBIAS_EN);
	snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL1), DIG_OSC_LDO_EN,
			    DIG_OSC_LDO_EN);
	snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL1), DIG_OSC_EN,
			    DIG_OSC_EN);
	snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL1), DIG_CLK_OSC_EN,
			    DIG_CLK_OSC_EN);
}

static int micbias_set_cap_mode(struct snd_soc_component *codec)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	int ret = 0;
	unsigned long mic1bias_cap_mode = sprd_codec->micbias_cap_mode[MIC1_BIAS_CAP_MODE] ?
					MIC1_BIAS_CAPMODE_SEL : (~MIC1_BIAS_CAPMODE_SEL);
	unsigned long mic2bias_cap_mode = sprd_codec->micbias_cap_mode[MIC2_BIAS_CAP_MODE] ?
					MIC2_BIAS_CAPMODE_SEL : (~MIC2_BIAS_CAPMODE_SEL);
	unsigned long mic3bias_cap_mode = sprd_codec->micbias_cap_mode[MIC3_BIAS_CAP_MODE] ?
					MIC3_BIAS_CAPMODE_SEL : (~MIC3_BIAS_CAPMODE_SEL);
	unsigned long hmicbias_cap_mode = sprd_codec->micbias_cap_mode[HMIC_BIAS_CAP_MODE] ?
					HMIC_BIAS_CAPMODE_SEL : (~HMIC_BIAS_CAPMODE_SEL);

	ret = snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU1),
			MIC1_BIAS_CAPMODE_SEL | MIC2_BIAS_CAPMODE_SEL |
			MIC3_BIAS_CAPMODE_SEL | HMIC_BIAS_CAPMODE_SEL,
			mic1bias_cap_mode | mic2bias_cap_mode |
			mic3bias_cap_mode | hmicbias_cap_mode);

	sp_asoc_pr_info("%s Set micbias capture mode as mic1 %d, mic2 %d, mic3 %d, hpmic %d\n",
		__func__, sprd_codec->micbias_cap_mode[MIC1_BIAS_CAP_MODE],
		sprd_codec->micbias_cap_mode[MIC2_BIAS_CAP_MODE],
		sprd_codec->micbias_cap_mode[MIC3_BIAS_CAP_MODE],
		sprd_codec->micbias_cap_mode[HMIC_BIAS_CAP_MODE]);

	return ret;
}

static int analog_power_event(struct snd_soc_dapm_widget *w,
			      struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	int ret = 0;
	unsigned int val;

	pr_info("%s '%s' %s\n", __func__, w->name, get_event_name(event));

	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		ret = sprd_codec_clk26m_sinout(sprd_codec, true);
		if (ret)
			pr_err("%s set clk26m_sinout_pmic fail\n", __func__);
		sprd_codec_power_enable(codec);

		val = BG_FST_EN;
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU3), val, val);
		usleep_range(500, 510);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU3), val, 0);

		val = VCMI_SEL;
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU0), val, val);

		micbias_set_cap_mode(codec);

		break;
	case SND_SOC_DAPM_POST_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU0), VCMI_SEL, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU3), BG_FST_EN, BG_FST_EN);
		sprd_codec_power_disable(codec);
		ret = sprd_codec_clk26m_sinout(sprd_codec, false);
		if (ret)
			pr_err("%s clean clk26m_sinout_pmic fail\n", __func__);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int audio_dcl_event(struct snd_soc_dapm_widget *w,
			   struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	int ret = 0;
	unsigned int val;

	/*
	 * check further, negative effects?
	 * RSTN_AUD_DCL_32K RSTN_AUD_DIG_DRV_SOFT for hp, rcv, lineout
	 * RSTN_AUD_HPDPOP for hp, RSTN_AUD_DIG_DCL for hp, rcv
	 * RSTN_AUD_DIG_INTC for hp, rcv
	 */
	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));

	switch (event) {
	case SND_SOC_DAPM_POST_PMU:
		val = RSTN_AUD_DCL_32K | RSTN_AUD_DIG_DRV_SOFT |
			RSTN_AUD_HPDPOP | RSTN_AUD_DIG_DCL;
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL0), val, val);

		val = RSTN_AUD_DIG_INTC;
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL1), val, val);
		usleep_range(180, 200);

		val = DAHP_DSEL_R2L | DAHP_DSEL_L2R;
		if (sprd_codec->lrdat_sel)
			snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC3), val, val);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int daldo_en_event(struct snd_soc_dapm_widget *w,
			  struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	u32 val;
	u32 mask;

	sp_asoc_pr_info("'%s' %s, daldo_bypass %d\n", w->name,
			get_event_name(event), sprd_codec->daldo_bypass);

	/* invert for temp */
	if (!sprd_codec->daldo_bypass)
		val = DALDO_EN;
	else
		val = DALDO_BYPASS;

	mask = DALDO_EN | DALDO_BYPASS;

	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
	case SND_SOC_DAPM_POST_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC0), mask, val);
		usleep_range(600, 610);
		break;
	case SND_SOC_DAPM_PRE_PMD:
	case SND_SOC_DAPM_POST_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC0), mask, 0);
		break;
	default:
		break;
	}

	return 0;
}

static int chan_event(struct snd_soc_dapm_widget *w,
		      struct snd_kcontrol *kcontrol, int event)
{
	int chan_id = FUN_REG(w->reg);
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_info("%s %s\n", sprd_codec_chan_get_name(chan_id),
					STR_ON_OFF(on));

	return 0;
}

static void sprd_codec_init_fgu(struct sprd_codec_priv *sprd_codec)
{
	struct fgu *fgu = &sprd_codec->fgu;

	fgu->vh = 3300;
	fgu->vl = 3250;
	fgu->dvh = 50;
	fgu->dvl = 50;
}

void sprd_codec_intc_irq(struct snd_soc_component *codec, u32 int_shadow)
{
	u32 val_s, val_n, val_fgu;

	val_n = PA_DCCAL_INT_SHADOW_STATUS |
		PA_CLK_CAL_INT_SHADOW_STATUS |
		RCV_DPOP_INT_SHADOW_STATUS |
		HPR_DPOP_INT_SHADOW_STATUS |
		HPL_DPOP_INT_SHADOW_STATUS |
		IMPD_DISCHARGE_INT_SHADOW_STATUS |
		IMPD_CHARGE_INT_SHADOW_STATUS |
		IMPD_BIST_INT_SHADOW_STATUS;
	val_s = HPR_SHUTDOWN_INT_SHADOW_STATUS |
		HPL_SHUTDOWN_INT_SHADOW_STATUS |
		AO_SHUTDOWN_INT_SHADOW_STATUS |
		EAR_SHUTDOWN_INT_SHADOW_STATUS;
	val_fgu = FGU_LOW_LIMIT_INT_SHADOW_STATUS;

	/* For such int, nothing need to be done, just keep current status */
	if (int_shadow & val_s) {
		sp_asoc_pr_info("IRQ shut down int_shadow 0x%x\n",
				int_shadow);
		return;
	}

	/* For such int, clear and enable it again.*/
	if (int_shadow & val_n)
		sp_asoc_pr_info("IRQ clear and enable, int_shadow 0x%x\n",
				int_shadow);

	/* Int cannot be cleared within about 200ms, so here we should
	 * wait 200ms to avoid Int trigger continuesely.
	 */
	sprd_codec_wait(250);
}

static int ear_switch_event(struct snd_soc_dapm_widget *w,
			    struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));

	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC13), RCV_CUR, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC10), RCV_EN, RCV_EN);
		/* check further, need to do something in PMD? */
		break;
	case SND_SOC_DAPM_PRE_PMD:
	case SND_SOC_DAPM_POST_PMD:
		/* snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC10), RCV_EN, 0); */
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int hp_depop_event(struct snd_soc_dapm_widget *w,
			  struct snd_kcontrol *kcontrol, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	u32 val, mask;
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	if (on) {
		val = HP_DPOP_EN | HP_DPOP_AUTO_EN;
		ret = snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL5), val, val);

		val = HP_DPOP_CHG_OFF_PD | HPL_DPOP_CHG | HPR_DPOP_CHG;
		ret = snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL5), val, 0);

		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL7), HP_DCV_VAL1(0xf),
				    HP_DCV_VAL1(0x1));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL8), HP_DCV_VAL2(0xf),
				    HP_DCV_VAL2(0x6));

		mask = HP_DPOP_FDIN_EN | HP_DPOP_FDOUT_EN;
		ret = snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL5), mask, mask);

		usleep_range(1000, 1100);
	}

	return ret;
}

static int dac_setting_event(struct snd_soc_dapm_widget *w,
		       struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));

	switch (event) {
	case SND_SOC_DAPM_POST_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CLK2),
				CLK_DAC_PN_SEL, CLK_DAC_PN_SEL);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CLK2),
				CLK3_RSV(0x3), CLK3_RSV(0x2));
		break;
	case SND_SOC_DAPM_PRE_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CLK2),
				CLK_DAC_PN_SEL, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CLK2),
				CLK3_RSV(0x3), 0);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

void sprd_topa_adc01_sel_mic(struct snd_soc_component *codec)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	unsigned int adc0_sel, adc1_sel, adc2_sel;

	switch (sprd_codec->adc01_chn_switch) {
	case MIC1_MIC2_TYPE:
		adc0_sel = ADC_SEL_MIC1;
		adc1_sel = ADC_SEL_MIC2;
		adc2_sel = ADC_SEL_MIC3;
		break;
	case MIC2_MIC1_TYPE:
		adc0_sel = ADC_SEL_MIC2;
		adc1_sel = ADC_SEL_MIC1;
		adc2_sel = ADC_SEL_MIC3;
		break;
	case MIC1_MIC3_TYPE_HDR:
		adc0_sel = ADC_SEL_MIC1;
		adc1_sel = ADC_SEL_MIC3;
		adc2_sel = ADC_SEL_MIC2;
		break;
	case MIC3_MIC1_TYPE:
		adc0_sel = ADC_SEL_MIC3;
		adc1_sel = ADC_SEL_MIC1;
		adc2_sel = ADC_SEL_MIC2;
		break;
	case MIC2_MIC3_TYPE:
		adc0_sel = ADC_SEL_MIC2;
		adc1_sel = ADC_SEL_MIC3;
		adc2_sel = ADC_SEL_MIC1;
		break;
	case MIC3_MIC2_TYPE:
		adc0_sel = ADC_SEL_MIC3;
		adc1_sel = ADC_SEL_MIC2;
		adc2_sel = ADC_SEL_MIC1;
		break;
	case HP_ONLY_MIC1_TYPE:
		adc0_sel = ADC_SEL_MIC1;
		adc1_sel = ADC_SEL_MIC1;
		adc2_sel = ADC_SEL_MIC3;
		break;
	case HP_ONLY_MIC2_TYPE:
		adc0_sel = ADC_SEL_MIC2;
		adc1_sel = ADC_SEL_MIC2;
		adc2_sel = ADC_SEL_MIC3;
		break;
	default:
		adc0_sel = ADC_SEL_MIC1;
		adc1_sel = ADC_SEL_MIC2;
		adc2_sel = ADC_SEL_MIC3;
	}

	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ADC_CFG1),
				BIT_RG_IFA_AD0_DATA_SEL(0x3),
				BIT_RG_IFA_AD0_DATA_SEL(adc0_sel));
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ADC_CFG1),
				BIT_RG_IFA_AD1_DATA_SEL(0x3),
				BIT_RG_IFA_AD1_DATA_SEL(adc1_sel));
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ADC_CFG1),
				BIT_RG_IFA_AD2_DATA_SEL(0x3),
				BIT_RG_IFA_AD2_DATA_SEL(adc2_sel));
}

void sprd_codec_micpath_cap_mode_set(struct snd_soc_component *codec, bool clk_en)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	unsigned int mic1_cap, mic2_cap, mic3_cap;

	mic1_cap = sprd_codec->micpath_cap_mode[MIC1_PATH_CAP_MODE];
	mic2_cap = sprd_codec->micpath_cap_mode[MIC2_PATH_CAP_MODE];
	mic3_cap = sprd_codec->micpath_cap_mode[MIC3_PATH_CAP_MODE];

	if ((!mic1_cap || !mic2_cap || !mic3_cap) && clk_en)
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CLK2),
					PGA_48K_EN, PGA_48K_EN);
	else
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CLK2), PGA_48K_EN, 0);

	if (!clk_en)
		return;

	snd_soc_component_update_bits(codec, SOC_REG(ANA_PGA0),
			ADPGA1_CCAP_SEL(0x1f), ADPGA1_CCAP_SEL(0x1f));
	snd_soc_component_update_bits(codec, SOC_REG(ANA_PGA1),
			ADPGA2_CCAP_SEL(0x1f), ADPGA2_CCAP_SEL(0x1f));
	snd_soc_component_update_bits(codec, SOC_REG(ANA_RSV9),
			ADPGA3_CCAP_SEL(0x1f), ADPGA3_CCAP_SEL(0x1f));

	if (mic1_cap)
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PGA0),
			ADPGA1_MODE_SEL | ADPGA1_REG_EN, 0);
	else
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PGA0),
			ADPGA1_MODE_SEL | ADPGA1_REG_EN,
			ADPGA1_MODE_SEL | ADPGA1_REG_EN);

	if (mic2_cap)
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PGA1),
			ADPGA2_MODE_SEL | ADPGA2_REG_EN, 0);
	else
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PGA1),
			ADPGA2_MODE_SEL | ADPGA2_REG_EN,
			ADPGA2_MODE_SEL | ADPGA2_REG_EN);

	if (mic3_cap)
		snd_soc_component_update_bits(codec, SOC_REG(ANA_RSV9),
			ADPGA3_MODE_SEL | ADPGA3_REG_EN, 0);
	else
		snd_soc_component_update_bits(codec, SOC_REG(ANA_RSV9),
			ADPGA3_MODE_SEL | ADPGA3_REG_EN,
			ADPGA3_MODE_SEL | ADPGA3_REG_EN);
}

static int adc_1_event(struct snd_soc_dapm_widget *w,
		       struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));

	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ADC_CFG0), BIT_RG_ADC0_EN,
				    BIT_RG_ADC0_EN);


		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_1_CLK_RST,
				    ADC_1_CLK_RST);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_1_CLK_RST, 0);
		/*
		 * ADC_x_RST should keep be 0-1-0,
		 * and 1 state should keep 20 cycle of 6.5M clock at least.
		 */
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_1_RST, 0);
		udelay(4);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_1_RST,
				    ADC_1_RST);
		udelay(4);
		break;
	case SND_SOC_DAPM_POST_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_1_CLK_EN,
				    ADC_1_CLK_EN);
		sprd_codec_wait(6);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_1_RST, 0);
		break;
	case SND_SOC_DAPM_POST_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_1_RST,
					ADC_1_RST);
		udelay(4);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_1_CLK_EN, 0);
		udelay(4);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int adc_2_event(struct snd_soc_dapm_widget *w,
		       struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));

	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ADC_CFG0), BIT_RG_ADC1_EN,
				    BIT_RG_ADC1_EN);


		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0),
				    ADC_2_CLK_RST, ADC_2_CLK_RST);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_2_CLK_RST, 0);

		/*
		 * ADC_x_RST should keep be 0-1-0,
		 * and 1 state should keep 20 cycle of 6.5M clock at least.
		 */
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_2_RST, 0);
		udelay(4);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_2_RST,
				    ADC_2_RST);
		udelay(4);
		break;
	case SND_SOC_DAPM_POST_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_2_CLK_EN,
				    ADC_2_CLK_EN);
		sprd_codec_wait(6);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_2_RST, 0);
		break;
	case SND_SOC_DAPM_POST_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_2_RST,
					ADC_2_RST);
		udelay(4);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_2_CLK_EN, 0);
		udelay(4);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int adc_3_event(struct snd_soc_dapm_widget *w,
		       struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));

	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ADC_CFG0), BIT_RG_ADC2_EN,
				    BIT_RG_ADC2_EN);

		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC1),
				    ADC_3_CLK_RST, ADC_3_CLK_RST);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC1), ADC_3_CLK_RST, 0);

		/*
		 * ADC_x_RST should keep be 0-1-0,
		 * and 1 state should keep 20 cycle of 6.5M clock at least.
		 */
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_3_RST, 0);
		udelay(4);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_3_RST,
				    ADC_3_RST);
		udelay(4);
		break;
	case SND_SOC_DAPM_POST_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_3_CLK_EN,
				    ADC_3_CLK_EN);
		sprd_codec_wait(6);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_3_RST, 0);
		break;
	case SND_SOC_DAPM_POST_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_3_RST,
					ADC_3_RST);
		udelay(4);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), ADC_3_CLK_EN, 0);
		udelay(4);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int adc_setting_event(struct snd_soc_dapm_widget *w,
		       struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));

	switch (event) {
	case SND_SOC_DAPM_POST_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_RCL0), RCCAL_OP_SEL(0x3), 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PRBS), 0xFFFF, 0x0021);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_VAD3), AD_LPFVCM_SW(0xf),
				AD_LPFVCM_SW(0x1));
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ADC_CFG0),
				BIT_RG_CLK_ADC_SOFT_RST,
				BIT_RG_CLK_ADC_SOFT_RST);
		udelay(10);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ADC_CFG0),
				BIT_RG_CLK_ADC_SOFT_RST, 0);

		snd_soc_component_update_bits(codec, SOC_REG(ANA_RSV5), 0xFFFF, 0xF2F9);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_ADC0), 0xFFFF, 0x7000);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_ADC3), 0xFFFF, 0x888B);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_ADC4), 0xFFFF, 0xF3C0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_ADC5), 0xFFFF, 0x008C);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CLK2),
					CLK_DCL_32K_PN_SEL, CLK_DCL_32K_PN_SEL);

		sprd_codec_micpath_cap_mode_set(codec, true);
	break;
	case SND_SOC_DAPM_PRE_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_RCL0), RCCAL_OP_SEL(0x3),
				RCCAL_OP_SEL(0x1));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PRBS), 0xFFFF, 0x0002);
		sprd_codec_micpath_cap_mode_set(codec, false);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int vad_ad_event(struct snd_soc_dapm_widget *w,
			struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	bool on = !!SND_SOC_DAPM_EVENT_ON(event);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));

	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		sprd_codec_ap_adc_power_on(codec, on);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_RSV5), 0xFFFF, 0xF2F9);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_ADC0), 0xFFFF, 0x7000);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_ADC3), 0xFFFF, 0x888B);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_ADC4), 0xFFFF, 0xF3C0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_ADC5), 0xFFFF, 0x008C);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_VTS_CFG1),
					BIT_RG_VTSADC_MANUAL_MODE, BIT_RG_VTSADC_MANUAL_MODE);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_VTS_CFG1),
					BIT_RG_VTSADC_MANUAL_MODE_SEL, BIT_RG_VTSADC_MANUAL_MODE_SEL);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_VTS_CFG1), BIT_RG_VTSADC_MODE_SWITCH, 0);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_VTS_CFG0), BIT_RG_AUD_VTS_MODE, 0);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_VTS_CFG0),
					BIT_RG_VTS_CLK_SOFT_RST, BIT_RG_VTS_CLK_SOFT_RST);
		udelay(10);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_VTS_CFG0), BIT_RG_VTS_CLK_SOFT_RST, 0);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_VTS_CFG0),
					BIT_RG_AUD_VTS_ADC_CLK_EN, BIT_RG_AUD_VTS_ADC_CLK_EN);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_VTS_CFG0),
					BIT_RG_AUD_VTS_EN, BIT_RG_AUD_VTS_EN);


		snd_soc_component_update_bits(codec, SOC_REG(ANA_RSV3),
				    VAD_AD_CLK_RST, VAD_AD_CLK_RST);
		udelay(10);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_RSV3), VAD_AD_CLK_RST, 0);

		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC21), VAD_ADC_RST, VAD_ADC_RST);
		break;
	case SND_SOC_DAPM_POST_PMU:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC21), VAD_ADC_RST, 0);
		sprd_codec_wait(20);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int sprd_ivsense_src_event(struct snd_soc_dapm_widget *w,
				  struct snd_kcontrol *kcontrol, int event)
{
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		break;
	case SND_SOC_DAPM_POST_PMD:
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static void osc_3m_clk_cal(struct snd_soc_component *codec, bool on)
{
	if (!on) {
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL3),
				    OSC_CY_N2(0xff), OSC_CY_N2(0));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL3),
				    OSC_CY_N3(0xff), OSC_CY_N3(0));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL4),
				    OSC_CY_N1(0x1f), OSC_CY_N1(0));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL4),
				    OSC_N1(0x1ff), OSC_N1(0));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL4),
				    OSC_LDO_BIAS_SEL(0x3),
				    OSC_LDO_BIAS_SEL(0));

		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL2),
				    CLK_2M_OUT_SEL_RSV(0x3), CLK_2M_OUT_SEL_RSV(0));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL2),
				    OSC_CAL(0xfff), OSC_CAL(0));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL2),
				    OSC_CAL_EN(0x3), OSC_CAL_EN(0));
		return;
	}

	//snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_VAD_CTL), BIT_AUD_SCLK_OUT_EN, BIT_AUD_SCLK_OUT_EN);//why not used in normal recording
	//snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_VAD_CTL),
	//		    BIT_AUD_SCLK_OUT_EN, 0);//peter ask to do, the default value is 0, remove?
	//snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL1), DCL_EN, DCL_EN);//check further, it is controlled on "DCL" widget

	snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL3), OSC_CY_N2(0xff),
			    OSC_CY_N2(0x3));
	snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL3), OSC_CY_N3(0xff),
			    OSC_CY_N3(0x3));
	snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL4), OSC_CY_N1(0x1f),
			    OSC_CY_N1(0x0));
	snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL4), OSC_N1(0x1ff),
			    OSC_N1(0x0));
	snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL4), OSC_LDO_BIAS_SEL(0x3),
			    OSC_LDO_BIAS_SEL(0x2));

	snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL2), CLK_2M_OUT_SEL_RSV(0x3),
			    CLK_2M_OUT_SEL_RSV(0));
	snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL2), OSC_CAL(0xfff),
			    OSC_CAL(0xcaa));
	snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL2), OSC_CAL_EN(0x3),
			    OSC_CAL_EN(0x1));
}

static int vad_clk_power_event(struct snd_soc_dapm_widget *w,
				  struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	bool on = !!SND_SOC_DAPM_EVENT_ON(event);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		ret = pm_runtime_get_sync(codec->dev);
		if (ret < 0) {
			dev_err(codec->dev, "%s, agdsp_access_enable failed\n", __func__);
			return ret;
		}
		/* ANA_PMU0(0x0000), ANA_CLK0(0x0068), ANA_RSV3(0x00cc), ANA_DCL1(0x0100) */
		pr_info("%s set vad regs\n", __func__);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU4), OSC_RESERVED(0x3F),
				    OSC_RESERVED(0x20));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CLK2), CLK_DCL_32K_PN_SEL | CLK_VAD_EN,
				    CLK_DCL_32K_PN_SEL | CLK_VAD_EN);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC2),
				    VAD_VCM_VEF_BUF_EN, VAD_VCM_VEF_BUF_EN);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC21), VAD_LOWPOWER(0x3),
				    VAD_LOWPOWER(0x2));  /* other bits setting */
		osc_3m_clk_cal(codec, on); /* ANA_DCL2(0x0104), ANA_DCL3(0x0108), ANA_DCL4(0x010c) */
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DBG0), VADPGA_CCAP_SEL(0x1F),
				    VADPGA_CCAP_SEL(0x1F));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_VAD0), 0xFFFF,
				    VAD_CAP_BIT1(0x10) | VAD_CAP_BIT2(0x10) | VAD_CHANNEL_SEL(0x2) | VAD_CLK_SEL | VAD_GAIN_BIT(0x6));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_VAD1), 0xFFFF,
				    VAD_HPWR_MODE_EN | VAD_IDAC2(0x4) | VAD_IDAC_SEL(0x8) | VAD_VTOI_EN | VAD_VTOI_REF_SEL);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_VAD2), 0xFFFF,
				    VAD_IBSEL_OP1(0x3) | VAD_IBSEL_OP2(0x3) | VAD_IBSEL_OP3(0x3) | VAD_IBSEL_VCOMP(0x8));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_VAD3), 0xFFFF,
				    VCAS_SEL(0x10) | AD_LPFVCM_SW(0x1) | AD_OP1_1BIT(0x1) | AD_OP1_SMFB_SEL | AD_OP2_1BIT(0x1) | AD_OP2_R_SEL);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_VAD4), 0xFFFF,
				    AD_OP3_1BIT(0x2) | AD_OP3_R_SEL | AD_RES_22K_SEL | VAD_RESERVED(0xF));

		pm_runtime_mark_last_busy(codec->dev);
		pm_runtime_put_autosuspend(codec->dev);
		break;
	case SND_SOC_DAPM_POST_PMU:
		break;
	case SND_SOC_DAPM_PRE_PMD:
		break;
	case SND_SOC_DAPM_POST_PMD:
		ret = pm_runtime_get_sync(codec->dev);
		if (ret < 0) {
			dev_err(codec->dev, "%s, agdsp_access_enable failed\n", __func__);
			return ret;
		}
		osc_3m_clk_cal(codec, on);
		sprd_codec_ap_adc_power_on(codec, on);

		pm_runtime_mark_last_busy(codec->dev);
		pm_runtime_put_autosuspend(codec->dev);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}
	return ret;
}

static inline int adie_audio_codec_adie_loop_path_sel(
		struct snd_soc_component *codec, int on)
{
	int ret = 0;

	if (on) {
		ret = snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DBG_CFG0),
					  BIT_RG_AUD_LOOP_MIC_ADC_SEL(0x3),
					  BIT_RG_AUD_LOOP_MIC_ADC_SEL(0x1));
		ret = snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DBG_CFG0),
					  BIT_RG_IV_MIC_LOOP_DATA_SEL,
					  BIT_RG_IV_MIC_LOOP_DATA_SEL);
	}
	else {
		ret = snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DBG_CFG0),
					  BIT_RG_AUD_LOOP_MIC_ADC_SEL(0x3),
					  BIT_RG_AUD_LOOP_MIC_ADC_SEL(0x0));
	}
	return ret;
}

static int adie_loop_event(struct snd_soc_dapm_widget *w,
			   struct snd_kcontrol *kcontrol, int event)
{

	int ret = 0;
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));

	switch (event) {
	case SND_SOC_DAPM_POST_PMU:
		/* enable loop clock */
		ret = adie_audio_codec_adie_loop_path_sel(codec, 1);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DBG_CFG0),
				    BIT_RG_AUDIO_ADIE_LOOP_EN,
				    BIT_RG_AUDIO_ADIE_LOOP_EN);
		break;
	case SND_SOC_DAPM_POST_PMD:
		/* disable loop clock */
		ret = adie_audio_codec_adie_loop_path_sel(codec, 0);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DBG_CFG0),
				    BIT_RG_AUDIO_ADIE_LOOP_EN, 0);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
		break;
	}

	return ret;
}

static void hp_dpop_dvld_check(struct snd_soc_component *codec, bool on_off,
			       unsigned int dvld_type)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	char type_str[sizeof("HP_LR_TYPE")] = "";
	int i = 0, state;

	strncpy(type_str, hp_chn_type_txt[sprd_codec->hp_chn_type],
		sizeof("HP_LR_TYPE"));
	while (i++ < 20) {
		state = snd_soc_component_read(codec, SOC_REG(ANA_STS1));

		/* if on, DVLD must be 1 */
		if (on_off && ((state & dvld_type) == dvld_type))
			break;
		/* if !on, DVLD must be 0 */
		else if (!on_off && ((state & dvld_type) == 0))
			break;

		/* check further */
		sprd_codec_wait(10);
	}

	sp_asoc_pr_info("%s %s DPOP %s, i %d, ANA_STS1 0x%x, dvld_type 0x%x\n",
			__func__, type_str, (i >= 20) ? "failed" : "sucessed",
			i, state, dvld_type);
}

static int hp_chn_en_event(struct snd_soc_dapm_widget *w,
			   struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	unsigned int sda_type, dpop_type, hp_en_type;
	int on = !!SND_SOC_DAPM_EVENT_ON(event);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s, type: %s\n", w->name,
			get_event_name(event),
			hp_chn_type_txt[sprd_codec->hp_chn_type]);

	switch (sprd_codec->hp_chn_type) {
	case HP_LR_TYPE:
		sda_type = SDALHPL_HPL | SDARHPR_HPR;
		dpop_type = HPL_DPOP_DVLD | HPR_DPOP_DVLD;
		hp_en_type = HPL_EN | HPR_EN;
		break;
	case HP_R_TYPE:
		sda_type = SDARHPR_HPR;
		dpop_type = HPR_DPOP_DVLD;
		hp_en_type = HPR_EN;
		break;
	case HP_L_TYPE:
		sda_type = SDALHPL_HPL;
		dpop_type = HPL_DPOP_DVLD;
		hp_en_type = HPL_EN;
		break;
	default:
		sda_type = SDALHPL_HPL | SDARHPR_HPR;
		dpop_type = HPL_DPOP_DVLD | HPR_DPOP_DVLD;
		hp_en_type = HPL_EN | HPR_EN;
		pr_err("%s hp chn type error, using HP_LR_TYPE\n", __func__);
	}

	switch (event) {
	case SND_SOC_DAPM_POST_PMU:
		update_switch(codec, sda_type, on);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC10),
				    hp_en_type, hp_en_type);
		hp_dpop_dvld_check(codec, on, dpop_type);
		break;
	case SND_SOC_DAPM_PRE_PMD:
		update_switch(codec, sda_type, on);
		hp_dpop_dvld_check(codec, on, dpop_type);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC10),
				    hp_en_type, 0);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

static int cp_ad_cmp_cali_event(struct snd_soc_dapm_widget *w,
				struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));

	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
//new chg
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL10),
				    CP_AD_CMP_CAL_AVG(0xFFFF),
				    CP_AD_CMP_CAL_AVG(1));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL10),
				    CP_AD_CMP_AUTO_CAL_EN, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL11),
				    CP_AD_CMP_AUTO_CAL_RANGE, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU0),
				    CP_AD_EN, CP_AD_EN);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL10),
				    CP_AD_CMP_CAL_EN, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL10),
				    CP_POS_SOFT_T(0x3),
				    CP_POS_SOFT_T(3));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL10),
				    CP_NEG_SOFT_T(0x3),
				    CP_NEG_SOFT_T(3));
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL10),
				    CP_NEG_SOFT_T(0x7),
				    CP_NEG_SOFT_T(0));
		sprd_codec_wait(3);
		break;
	case SND_SOC_DAPM_POST_PMD:
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
	}

	return ret;
}

/* check further, all regs needed here? */
static int cp_event(struct snd_soc_dapm_widget *w,
		    struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	u32 neg_cp = 0;
	int ret = 0;

	sp_asoc_pr_dbg("'%s' %s\n", w->name, get_event_name(event));
	pr_info("%s '%s' %s\n", __func__, w->name, get_event_name(event));
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		/* CP positive power on */
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL10),
				    CP_POS_SOFT_EN, CP_POS_SOFT_EN);
		/* CP negative power on */
		neg_cp = (sprd_codec->neg_cp_efuse >> 7) & 0xff;
		/* set negative voltalge to 1.62 by ASIC suggest */
		neg_cp = (neg_cp * 162) / 165;
		neg_cp = 0xe1;
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL14),
				    CP_NEG_HV(0xFFFF), CP_NEG_HV(neg_cp));
		neg_cp = (neg_cp * 110) / 165;
		neg_cp = 0x9e;
		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL14),
				    CP_NEG_LV(0xFFFF), CP_NEG_LV(neg_cp));
		sp_asoc_pr_dbg("%s ANA_DCL14 0x%x\n", __func__,
			       arch_audio_codec_read(ANA_DCL14));
		sp_asoc_pr_info("%s SOC_REG(ANA_DCL14): 0x%x ANA_DCL14: 0x%x val: 0x%x\n",
			__func__, SOC_REG(ANA_DCL14), ANA_DCL14, arch_audio_codec_read(ANA_DCL14));

		snd_soc_component_update_bits(codec, SOC_REG(ANA_DCL10),
				    CP_NEG_SOFT_EN, CP_NEG_SOFT_EN);
		/* wait 100us by guidline */
		usleep_range(100, 110);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU7),
			CP_NEG_PD_VNEG | CP_NEG_PD_FLYN | CP_NEG_PD_FLYP, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU0),
				    CP_AD_EN, CP_AD_EN);
		usleep_range(50, 80);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU0), CP_EN, CP_EN);
		sprd_codec_wait(1);

		break;
	case SND_SOC_DAPM_POST_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU0),
				    CP_AD_EN | CP_EN, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU7),
			CP_NEG_PD_VNEG | CP_NEG_PD_FLYN | CP_NEG_PD_FLYP,
			CP_NEG_PD_VNEG | CP_NEG_PD_FLYN | CP_NEG_PD_FLYP);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
		break;
	}

	sp_asoc_pr_dbg("%s ret %d\n", __func__, ret);
	return ret;
}

static int sprd_codec_dns_bypass_get(struct snd_kcontrol *kcontrol,
				       struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->adie_dns_bypass;

	return 0;
}

static int sprd_codec_dns_bypass_put(struct snd_kcontrol *kcontrol,
				       struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	sprd_codec->adie_dns_bypass = !!ucontrol->value.integer.value[0];

	if (!sprd_codec->adie_dns_bypass) {
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC11),
				    HPL_G_BP_EN,
				    HPL_G_BP_EN);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC11),
				    HPR_G_BP_EN,
				    HPR_G_BP_EN);
	} else {
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC11),
				    HPL_G_BP_EN, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC11),
				    HPR_G_BP_EN, 0);
	}

	sp_asoc_pr_info("%s Adie dns bypass %s\n", __func__,
			STR_ON_OFF(sprd_codec->adie_dns_bypass));

	return 0;
}

static int dns_event(struct snd_soc_dapm_widget *w,
				struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *codec = snd_soc_dapm_to_component(w->dapm);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	int ret = 0;

	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		if (!sprd_codec->adie_dns_bypass) {
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC11),
					    HPL_G_BP_EN,
					    HPL_G_BP_EN);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC11),
					    HPR_G_BP_EN,
					    HPR_G_BP_EN);
		} else {
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC11),
					    HPL_G_BP_EN, 0);
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC11),
					    HPR_G_BP_EN, 0);
		}
		break;
	case SND_SOC_DAPM_POST_PMD:
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC11),
				    HPL_G_BP_EN, 0);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC11),
				    HPR_G_BP_EN, 0);
		break;
	default:
		pr_err("%s invalid event error 0x%x\n", __func__, event);
		ret = -EINVAL;
		break;
	}

	return ret;
}


static int hpl_gain_event(struct snd_soc_dapm_widget *w,
				struct snd_kcontrol *kcontrol, int event)
{
	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	change_hpl_g();
	return 0;
}

static int hpr_gain_event(struct snd_soc_dapm_widget *w,
				struct snd_kcontrol *kcontrol, int event)
{
	sp_asoc_pr_info("'%s' %s\n", w->name, get_event_name(event));
	change_hpr_g();
	return 0;
}

#define REGU_CNT 2
static void cp_short_check(struct sprd_codec_priv *sprd_codec)
{
	struct snd_soc_component *codec;
	const char *regu_id[REGU_CNT] = {"BG", "BIAS"};
	struct device *dev;
	struct regulator *regu[REGU_CNT];
	unsigned int regu_mode[REGU_CNT];
	int ret = 0;
	int i;
	int mask1, mask2;
	unsigned int idx;
	unsigned int flag;
	unsigned int val1[] = {
		CP_NEG_PD_VNEG | CP_NEG_PD_FLYN,
		CP_NEG_PD_VNEG | CP_NEG_PD_FLYN,
		CP_NEG_PD_VNEG | CP_NEG_PD_FLYP,
		CP_NEG_PD_VNEG | CP_NEG_PD_FLYP,
		CP_NEG_PD_FLYP | CP_NEG_PD_FLYN,
		CP_NEG_PD_FLYP | CP_NEG_PD_FLYN,
	};
	unsigned int val2[] = {
		CP_NEG_SHDT_FLYP_EN | CP_NEG_SHDT_PGSEL,
		CP_NEG_SHDT_FLYP_EN,
		CP_NEG_SHDT_FLYN_EN | CP_NEG_SHDT_PGSEL,
		CP_NEG_SHDT_FLYN_EN,
		CP_NEG_SHDT_VCPN_EN | CP_NEG_SHDT_PGSEL,
		CP_NEG_SHDT_VCPN_EN,
	};

	pr_info("%s in %d\n", __func__, __LINE__);

	codec = sprd_codec ? sprd_codec->codec : NULL;
	if (!codec) {
		return;
	}
	dev = codec->dev;

	if (codec == NULL) {
		pr_err("%s, codec is NULL!", __func__);
		return;
	}

	/* Enable VB, BG & BIAS */
	for (i = 0; i < REGU_CNT; i++) {
		regu[i] = regulator_get(dev, regu_id[i]);
		if (IS_ERR(regu[i])) {
			pr_err("error, Failed to request %ld %s\n",
			       PTR_ERR(regu[i]), regu_id[i]);
			goto REGULATOR_CLEAR;
		}
		ret = regulator_enable(regu[i]);
		if (ret) {
			pr_err("%s, regulator_enable failed", __func__);
			regulator_put(regu[i]);
			goto REGULATOR_CLEAR;
		}
		regu_mode[i] = regulator_get_mode(regu[i]);
		regulator_set_mode(regu[i], REGULATOR_MODE_NORMAL);
	}
	usleep_range(100, 150);

	snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU7),
			    CP_NEG_CLIMIT_EN, CP_NEG_CLIMIT_EN);
	usleep_range(50, 100);

	mask1 = CP_NEG_PD_VNEG | CP_NEG_PD_FLYN | CP_NEG_PD_FLYP;
	mask2 = CP_NEG_SHDT_VCPN_EN | CP_NEG_SHDT_FLYP_EN |
		CP_NEG_SHDT_FLYN_EN | CP_NEG_SHDT_PGSEL;
	for (idx = 0; idx < ARRAY_SIZE(val1); idx++) {
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU7), mask1, val1[idx]);
		snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU8), mask2, val2[idx]);
		sprd_codec_wait(20);
		flag = snd_soc_component_read(codec, SOC_REG(ANA_STS5)) &
			BIT(CP_NEG_SH_FLAG);
		if (flag) {
			sprd_codec->cp_short_stat = idx + 1;
			break;
		}
	}
	snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU7), mask1, mask1);
	snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU8), mask2, 0);

	/* Disable VB, BG & BIAS */
REGULATOR_CLEAR:
	for (i -= 1; i >= 0; i--) {
		regulator_set_mode(regu[i], regu_mode[i]);
		regulator_disable(regu[i]);
		regulator_put(regu[i]);
	}
}

static void sprd_codec_aud_bg_cali_set(struct sprd_codec_priv *sprd_codec)
{
	struct snd_soc_component *codec;
	unsigned int value;

	codec = sprd_codec ? sprd_codec->codec : NULL;
	if (!codec) {
		pr_info("%s in !codec NULL %d\n", __func__, __LINE__);
		return;
	}

	snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU2),
			    BG_CAL(0xF), BG_CAL(sprd_codec->aud_bg_cali_efuse >> 8));
	value = snd_soc_component_read(codec, SOC_REG(ANA_PMU2));
	pr_info("%s, ANA_PMU2 0x%x\n", __func__, value);
}

#if defined(CONFIG_ZTE_FEATURE_MIC_DOA)
static u16 mic_doa_angle;
static int sprd_codec_mic_doa_get(struct snd_kcontrol *kcontrol,
				   struct snd_ctl_elem_value *ucontrol)
{
	ucontrol->value.integer.value[0] = mic_doa_angle;
	sp_asoc_pr_info("mic doa angle get %ld\n",
			ucontrol->value.integer.value[0]);
	return 0;
}

static int sprd_codec_mic_doa_put(struct snd_kcontrol *kcontrol,
				   struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	sp_asoc_pr_info("mic doa angle put %ld\n",
			ucontrol->value.integer.value[0]);
	mic_doa_angle = ucontrol->value.integer.value[0];
	if(mic_doa_angle == 0) {
		input_report_key(sprd_codec->idev, KEY_DOWN, 1);
		input_sync(sprd_codec->idev);
		input_report_key(sprd_codec->idev, KEY_DOWN, 0);
		input_sync(sprd_codec->idev);
	} else if(mic_doa_angle == 1) {
		input_report_key(sprd_codec->idev, KEY_LEFT, 1);
		input_sync(sprd_codec->idev);
		input_report_key(sprd_codec->idev, KEY_LEFT, 0);
		input_sync(sprd_codec->idev);
	} else if(mic_doa_angle == 2) {
		input_report_key(sprd_codec->idev, KEY_RIGHT, 1);
		input_sync(sprd_codec->idev);
		input_report_key(sprd_codec->idev, KEY_RIGHT, 0);
		input_sync(sprd_codec->idev);
	} else {
		sp_asoc_pr_info("mic doa angle put fault value %d\n",
			mic_doa_angle);
	}
	return 0;
}
#endif

static const char * const hpl_rcv_mux_texts[] = {
	"EAR", "HPL"
};

static SOC_ENUM_SINGLE_VIRT_DECL(hpl_rcv_enum, hpl_rcv_mux_texts);
static const struct snd_kcontrol_new hpl_rcv_mux =
	SOC_DAPM_ENUM("HPL EAR Sel", hpl_rcv_enum);

static const char * const aol_ear_mux_texts[] = {
	"EAR", "AOL"
};

static SOC_ENUM_SINGLE_VIRT_DECL(aol_ear_enum, aol_ear_mux_texts);
static const struct snd_kcontrol_new aol_ear_mux =
	SOC_DAPM_ENUM("AOL EAR Sel", aol_ear_enum);

#define SPRD_CODEC_MUX_KCTL(xname, xkctl, xreg, xshift, xtext) \
	static SOC_ENUM_SINGLE_DECL(xkctl##_enum, xreg, xshift, xtext); \
	static const struct snd_kcontrol_new xkctl = \
		SOC_DAPM_ENUM_EXT(xname, xkctl##_enum, \
		snd_soc_dapm_get_enum_double, \
		snd_soc_dapm_put_enum_double)

static const struct snd_soc_dapm_widget sprd_codec_dapm_widgets[] = {
	SND_SOC_DAPM_SUPPLY_S("Analog Power", 0, SND_SOC_NOPM,
			      0, 0, analog_power_event,
			      SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),

	SND_SOC_DAPM_REGULATOR_SUPPLY("BG", 0, 0),
	SND_SOC_DAPM_REGULATOR_SUPPLY("BIAS", 0, 0),
	SND_SOC_DAPM_REGULATOR_SUPPLY("MICBIAS1", 0, 0),
	SND_SOC_DAPM_REGULATOR_SUPPLY("MICBIAS2", 0, 0),
	SND_SOC_DAPM_REGULATOR_SUPPLY("MICBIAS3", 0, 0),
	SND_SOC_DAPM_REGULATOR_SUPPLY("HEADMICBIAS", 0, 0),
	SND_SOC_DAPM_SUPPLY_S("CP_LDO", 2, SOC_REG(ANA_PMU0),
			      CP_LDO_EN_S, 0, NULL, 0),

/* Clock */
	SND_SOC_DAPM_SUPPLY_S("ANA_CLK", 1, SOC_REG(ANA_CLK0),
			      ANA_CLK_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("CLK_DCL_6M5", 1, SOC_REG(ANA_CLK0),
			      CLK_DCL_6M5_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_REGULATOR_SUPPLY("CLK_DCL_32K", 0, 0),
	SND_SOC_DAPM_SUPPLY_S("CLK_CP", 1, SOC_REG(ANA_CLK0),
			      CLK_CP_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("CLK_CP_32K", 1, SOC_REG(ANA_CLK0),
			      CLK_CP_32K_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("CLK_IMPD", 1, SOC_REG(ANA_CLK0),
			      CLK_IMPD_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("CLK_DAC", 1, SOC_REG(ANA_CLK0),
			      CLK_DAC_EN_S, 0, dac_setting_event,
			      SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_PRE_PMD),
	SND_SOC_DAPM_SUPPLY_S("CLK_ADC", 1, SOC_REG(ANA_CLK0),
			      CLK_ADC_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("CLK_ADC_Norm", 1, SND_SOC_NOPM,
			      0, 0, NULL, 0),
/* DCL clock */
	SND_SOC_DAPM_SUPPLY_S("DIG_CLK_DAC_BUF", 4, SOC_REG(ANA_DCL1),
			      DIG_CLK_DAC_BUF_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_REGULATOR_SUPPLY("DCL", 0, 0),
	SND_SOC_DAPM_SUPPLY_S("DIG_CLK_DRV_SOFT", 5, SOC_REG(ANA_DCL1),
			      DIG_CLK_DRV_SOFT_EN_S, 0,
			      audio_dcl_event, SND_SOC_DAPM_POST_PMU),
	SND_SOC_DAPM_REGULATOR_SUPPLY("DIG_CLK_INTC", 0, 0),

	SND_SOC_DAPM_REGULATOR_SUPPLY("DIG_CLK_HID", 0, 0),
	SND_SOC_DAPM_SUPPLY_S("DIG_CLK_CFGA_PRT", 5, SOC_REG(ANA_DCL1),
			      DIG_CLK_CFGA_PRT_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("DIG_CLK_HPDPOP", 5, SOC_REG(ANA_DCL1),
			      DIG_CLK_HPDPOP_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("DIG_CLK_IMPD", 5, SOC_REG(ANA_DCL1),
			      DIG_CLK_IMPD_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("DIG_CLK_RCV", 5, SOC_REG(ANA_DCL1),
			      DIG_CLK_RCV_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("DALDO EN", 2, SND_SOC_NOPM,
			      0, 0, daldo_en_event,
			      SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_SUPPLY_S("SDM DC OS", SPRD_CODEC_DC_OS_SWITCH_ORDER,
			      SND_SOC_NOPM, 0, 0, sdm_dc_os_event,
			      SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_PRE_PMD),

/* ADC CLK */
	SND_SOC_DAPM_SUPPLY_S("ADC_RCCAL_RSTN", 5, SOC_REG(ANA_RCL0),
			      RCCAL_RSTN_S, 0, adc_setting_event,
			      SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_PRE_PMD),
	SND_SOC_DAPM_SUPPLY_S("ADC_RCCAL_EN", 5, SOC_REG(ANA_RCL0),
			      RCCAL_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("ADC_1_CLK", 5, SOC_REG(ANA_CDC0),
			      0, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("ADC_2_CLK", 5, SOC_REG(ANA_CDC0),
			      0, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("ADC_3_CLK", 5, SOC_REG(ANA_CDC0),
			      0, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("VAD_AD_CLK", 5, SOC_REG(ANA_RSV3),
			      VAD_AD_CLK_EN_S, 0, vad_clk_power_event,
			      SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMU |
			      SND_SOC_DAPM_PRE_PMD | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_SUPPLY_S("ADC_IBIAS", 3, SOC_REG(ANA_CDC0),
			      PGA_ADC_IBIAS_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("ADC_VREF_BUF", 3, SOC_REG(ANA_CDC0),
			      PGA_ADC_VCM_VREF_BUF_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_SUPPLY_S("IVSense SRC", 3, SND_SOC_NOPM, 0, 0,
			      sprd_ivsense_src_event,
			      SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),

/* AD route */
	SND_SOC_DAPM_MIXER("ADC_1 Mixer", SND_SOC_NOPM, 0, 0,
			   &adc_1_mixer_controls[0],
			   ARRAY_SIZE(adc_1_mixer_controls)),
	SND_SOC_DAPM_MIXER("ADC_2 Mixer", SND_SOC_NOPM, 0, 0,
			   &adc_2_mixer_controls[0],
			   ARRAY_SIZE(adc_2_mixer_controls)),
	SND_SOC_DAPM_MIXER("ADC_3 Mixer", SND_SOC_NOPM, 0, 0,
			   &adc_3_mixer_controls[0],
			   ARRAY_SIZE(adc_3_mixer_controls)),
	SND_SOC_DAPM_SWITCH("VAD_SMIC1", SOC_REG(ANA_RSV3), VAD_SMIC1_S, 0,
			    &vad_ad_mic_switch[0]),
	SND_SOC_DAPM_SWITCH("VAD_SMIC2", SOC_REG(ANA_RSV3), VAD_SMIC2_S, 0,
			    &vad_ad_mic_switch[1]),
	SND_SOC_DAPM_SWITCH("VAD_SMIC3", SOC_REG(ANA_RSV3), VAD_SMIC3_S, 0,
			    &vad_ad_mic_switch[2]),
	SND_SOC_DAPM_SWITCH("AUD ADC0", SND_SOC_NOPM, 0, 1,
			    &aud_adc_switch[0]),
	SND_SOC_DAPM_SWITCH("AUD ADC1", SND_SOC_NOPM, 0, 1,
			    &aud_adc_switch[1]),
	SND_SOC_DAPM_SWITCH("AUD ADC2", SND_SOC_NOPM, 0, 1,
			    &aud_adc_switch[2]),

	SND_SOC_DAPM_PGA_E("ADC_1 Gain", SOC_REG(ANA_CDC0), ADPGA_1_EN_S, 0,
			   adc_1_pga_controls, 1, NULL, 0),
	SND_SOC_DAPM_PGA_E("ADC_2 Gain", SOC_REG(ANA_CDC0), ADPGA_2_EN_S, 0,
			   adc_2_pga_controls, 1, NULL, 0),
	SND_SOC_DAPM_PGA_E("ADC_3 Gain", SOC_REG(ANA_CDC0), ADPGA_3_EN_S, 0,
			   adc_3_pga_controls, 1, NULL, 0),
	SND_SOC_DAPM_PGA_E("VAD_AD Gain", SOC_REG(ANA_RSV3), VAD_PGA_EN_S, 0,
			   vad_ad_pga_controls, 1, NULL, 0),
	SND_SOC_DAPM_PGA_E("VAD_Virt", SND_SOC_NOPM, 0, 0, NULL, 0,
			   codec_widget_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_E("ADC_1 Switch", SOC_REG(ANA_CDC0),
			   ADC_1_EN_S, 0, 0, 0, adc_1_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMU |
			   SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_E("ADC_2 Switch", SOC_REG(ANA_CDC0),
			   ADC_2_EN_S, 0, 0, 0, adc_2_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMU |
			   SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_E("ADC_3 Switch", SOC_REG(ANA_CDC0),
			   ADC_3_EN_S, 0, 0, 0, adc_3_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMU |
			   SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_E("VAD_AD Switch", SOC_REG(ANA_CDC21),
			   VAD_ADC_EN_S, 0, 0, 0, vad_ad_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMU),

	SND_SOC_DAPM_PGA_S("ADie Digital ADC1 Switch", 2,
			   SOC_REG(AUD_CFGA_AUD_ADC_CFG0),
			   BIT_RG_ADC0_EN_S, 0, 0, 0),
	SND_SOC_DAPM_PGA_S("ADie Digital ADC2 Switch", 2,
			   SOC_REG(AUD_CFGA_AUD_ADC_CFG0),
			   BIT_RG_ADC1_EN_S, 0, 0, 0),
	SND_SOC_DAPM_PGA_S("ADie Digital ADC3 Switch", 2,
			   SOC_REG(AUD_CFGA_AUD_ADC_CFG0),
			   BIT_RG_ADC2_EN_S, 0, 0, 0),
	SND_SOC_DAPM_ADC_E("ADC", "Normal-Capture-AP01",
			   FUN_REG(SPRD_CODEC_CAPTRUE),
			   0, 0, chan_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
/* DA route */
	SND_SOC_DAPM_DAC_E("DAC SPK", "Normal-Playback-SPK",
			   FUN_REG(SPRD_CODEC_PLAYBACK), 0, 0, chan_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_DAC_E("DAC HP", "Normal-Playback-HP",
			   FUN_REG(SPRD_CODEC_PLAYBACK), 0, 0, chan_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_S("ADie Digital DAC0 Switch", SPRD_CODEC_TOPA_DA_PATH,
			   SOC_REG(AUD_CFGA_AUD_DAC_CFG0),
			   BIT_RG_DAC_HPL_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_PGA_S("ADie Digital DAC1 Switch", SPRD_CODEC_TOPA_DA_PATH,
			   SOC_REG(AUD_CFGA_AUD_DAC_CFG0),
			   BIT_RG_DAC_HPR_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_PGA_S("ADie Digital DAC2 Switch", SPRD_CODEC_TOPA_DA_PATH,
			   SOC_REG(AUD_CFGA_AUD_DAC_CFG0),
			   BIT_RG_DAC_SPK_EN_S, 0, NULL, 0),
	SND_SOC_DAPM_PGA_E("DAC Virt", SND_SOC_NOPM, 0, 0, NULL, 0,
			   codec_widget_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_E("DAC Gain", SND_SOC_NOPM, 0, 0,
			   dac_pga_controls, 1, 0, 0),
	SND_SOC_DAPM_PGA_S("DRV SOFT EN", 100,
			   SOC_REG(ANA_CDC12), DRV_SOFT_EN_S, 0, NULL, 0),

/* SPK */
	SND_SOC_DAPM_PGA_S("DRV SOFT T", 5, SND_SOC_NOPM,
			   0, 0, drv_soft_t_event,
			   SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_PRE_PMD),
	SND_SOC_DAPM_PGA_S("DAAO OS", SPRD_CODEC_DC_OS_ORDER,
			   SND_SOC_NOPM, 0, 0,
			   daao_os_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_E("AO Gain", SND_SOC_NOPM, 0, 0,
			   ao_gain_controls, 1, 0, 0),
	SND_SOC_DAPM_PGA_E("AO Virt", SND_SOC_NOPM, 0, 0, NULL, 0,
			   codec_widget_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_E("AO Virt2", SND_SOC_NOPM, 0, 0, NULL, 0,
			   codec_widget_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	/* check further, temp widget */
	SND_SOC_DAPM_PGA_E("AOL Virt", SND_SOC_NOPM, 0, 0, NULL, 0,
			   codec_widget_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),

	SND_SOC_DAPM_MIXER("AO Mixer", SND_SOC_NOPM, 0, 0,
			   &dacao_mixer_controls[0],
			   ARRAY_SIZE(dacao_mixer_controls)),
	SND_SOC_DAPM_PGA_E("AO CUR", SOC_REG(ANA_CDC14), AO_CUR_S, 0,
			   NULL, 0, codec_widget_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),

	SND_SOC_DAPM_PGA_E("SPK PA", SND_SOC_NOPM, 0, 0,
			   NULL, 0,
			   codec_widget_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),

/* AOL and EAR DEMUX */
	/* kcontrol "AOL EAR Sel" to "AOL" or "EAR" */
	SND_SOC_DAPM_DEMUX("AOL EAR Sel", SND_SOC_NOPM, 0, 0, &aol_ear_mux),
	SND_SOC_DAPM_DEMUX("AOL EAR Sel2", SND_SOC_NOPM, 0, 0, &aol_ear_mux),

	SND_SOC_DAPM_PGA_S("DAAOL EN", SPRD_CODEC_DA_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, daaol_en_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_S("DAAOR EN", SPRD_CODEC_DA_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, daaor_en_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_SWITCH_E("DA AOL", SND_SOC_NOPM,
			      0, 0, &dac_ao_hp_switch[0], codec_widget_event,
			      SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_SWITCH_E("DA AOR", SND_SOC_NOPM,
			      0, 0, &dac_ao_hp_switch[1], codec_widget_event,
			      SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_SWITCH_E("DA HPL", SND_SOC_NOPM,
			      0, 0, &dac_ao_hp_switch[2], codec_widget_event,
			      SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_SWITCH_E("DA HPR", SND_SOC_NOPM, 0, 0,
			      &dac_ao_hp_switch[3], codec_widget_event,
			      SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_S("AO EN", SPRD_CODEC_AO_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, ao_en_event,
			   SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_S("SDAAOL AO", SPRD_CODEC_SDA_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, sdaaol_ao_event,
			   SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_S("SDAAOR AO", SPRD_CODEC_SDA_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, sdaaor_ao_event,
			   SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_S("SDAAOL RCV", SPRD_CODEC_SDA_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, sdaaol_rcv_event,
			   SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_S("SDAHPL RCV", SPRD_CODEC_SDA_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, sdahpl_rcv_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_PRE_PMD),

/* HP */
	SND_SOC_DAPM_PGA_S("HPRCV COM Virt", SPRD_CODEC_DA_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, NULL, 0),

	SND_SOC_DAPM_PGA_S("DAHPL EN", SPRD_CODEC_DA_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, dahpl_en_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_S("DAHPR EN", SPRD_CODEC_DA_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, dahpr_en_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_S("HP RE CALI", SPRD_CODEC_HP_RE_CALI_ORDER,
			   SND_SOC_NOPM, 0, 0, hp_re_cali_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_S("DAHP OS", SPRD_CODEC_DC_OS_ORDER,
			   SND_SOC_NOPM, 0, 0, dahp_os_event,
			   SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_PRE_PMD),
	SND_SOC_DAPM_PGA_S("DNS", SPRD_CODEC_DC_OS_ORDER,
				SND_SOC_NOPM, 0, 0, dns_event,
			    SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),

	SND_SOC_DAPM_PGA_E("HPL Gain", SND_SOC_NOPM, 0, 0, hpl_pga_controls, 1,
			   hpl_gain_event, SND_SOC_DAPM_PRE_PMU),
	SND_SOC_DAPM_PGA_E("HPR Gain", SND_SOC_NOPM, 0, 0, hpr_pga_controls, 1,
			   hpr_gain_event, SND_SOC_DAPM_PRE_PMU),
	SND_SOC_DAPM_MIXER("HPL Mixer", SND_SOC_NOPM, 0, 0,
			   &hpl_mixer_controls[0],
			   ARRAY_SIZE(hpl_mixer_controls)),
	SND_SOC_DAPM_MIXER("HPR Mixer", SND_SOC_NOPM, 0, 0,
			   &hpr_mixer_controls[0],
			   ARRAY_SIZE(hpr_mixer_controls)),
	SND_SOC_DAPM_PGA_S("HP DEPOP", SPRD_CODEC_DEPOP_ORDER, SND_SOC_NOPM,
			   0, 0, hp_depop_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_PRE_PMD),
	SND_SOC_DAPM_SWITCH_E("HP Virt", SND_SOC_NOPM,
			      0, 0, &hp_virt_switch, codec_widget_event,
			      SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_PGA_S("HP CHN EN", SPRD_CODEC_HP_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, hp_chn_en_event,
			   SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_PRE_PMD),
	SND_SOC_DAPM_SUPPLY_S("CP AD Cali", 5, SND_SOC_NOPM, 0, 0,
			      cp_ad_cmp_cali_event,
			      SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_SUPPLY_S("CP", 4, SND_SOC_NOPM, 0, 0, cp_event,
			      SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),

/* EAR */
	/* check further the wsubseq number */
	SND_SOC_DAPM_PGA_S("RCV DEPOP", 5, SOC_REG(ANA_DBG4),
			   RCV_DPOP_EN_S, 0, codec_widget_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_PRE_PMD),

	SND_SOC_DAPM_PGA_E("EAR Gain", SND_SOC_NOPM, 0, 0,
			   ear_pga_controls, 1, 0, 0),
	SND_SOC_DAPM_MIXER("EAR_HPL Mixer", SND_SOC_NOPM, 0, 0,
			   &ear_hpl_mixer_controls[0],
			   ARRAY_SIZE(ear_hpl_mixer_controls)),
	SND_SOC_DAPM_MIXER("EAR_AOL Mixer", SND_SOC_NOPM, 0, 0,
			   &ear_aol_mixer_controls[0],
			   ARRAY_SIZE(ear_aol_mixer_controls)),
	SND_SOC_DAPM_PGA_S("EAR Switch", SPRD_CODEC_RCV_EN_ORDER,
			   SND_SOC_NOPM, 0, 0, ear_switch_event,
			   SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_PRE_PMD),

/* HP and EAR DEMUX */
	SND_SOC_DAPM_DEMUX("HPL EAR Sel", SND_SOC_NOPM, 0, 0, &hpl_rcv_mux),
	SND_SOC_DAPM_DEMUX("HPL EAR Sel2", SND_SOC_NOPM, 0, 0, &hpl_rcv_mux),
	SND_SOC_DAPM_PGA_E("HPL Path", SND_SOC_NOPM, 0, 0, NULL, 0,
			   codec_widget_event, SND_SOC_DAPM_PRE_PMU),
	SND_SOC_DAPM_PGA_E("EAR_HPL Path", SND_SOC_NOPM, 0, 0, NULL, 0,
			   codec_widget_event, SND_SOC_DAPM_PRE_PMU),
	SND_SOC_DAPM_PGA_E("EAR_AOL Path", SND_SOC_NOPM, 0, 0, NULL, 0,
			   codec_widget_event, SND_SOC_DAPM_PRE_PMU),

/* PIN */
	SND_SOC_DAPM_OUTPUT("EAR Pin"),
	SND_SOC_DAPM_OUTPUT("HP Pin"),
	SND_SOC_DAPM_OUTPUT("SPK Pin"),

	SND_SOC_DAPM_OUTPUT("Virt Output Pin"),
	SND_SOC_DAPM_SWITCH("Virt Output", SND_SOC_NOPM,
			    0, 0, &virt_output_switch),

	SND_SOC_DAPM_INPUT("MIC Pin"),
	SND_SOC_DAPM_INPUT("MIC2 Pin"),
	SND_SOC_DAPM_INPUT("MIC3 Pin"),
	SND_SOC_DAPM_INPUT("HPMIC Pin"),

	SND_SOC_DAPM_SWITCH("ADC-DAC Adie Loop",
			    SND_SOC_NOPM, 0, 0, &loop_controls[0]),
	SND_SOC_DAPM_PGA_S("ADC-DAC Adie Loop post",
			   SPRD_CODEC_ANA_MIXER_ORDER,
			   SND_SOC_NOPM, 0, 0, adie_loop_event,
			   SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),
	/* for HP power up switch*/
	SND_SOC_DAPM_SWITCH("DA mode", SND_SOC_NOPM, 0, 1, &da_mode_switch),
	SND_SOC_DAPM_SWITCH("VAD_Virt1", SND_SOC_NOPM, 0, 0,
			    &vad_ad_virt_switch[0]),
	SND_SOC_DAPM_SWITCH("VAD_Virt2", SND_SOC_NOPM, 0, 0,
				&vad_ad_virt_switch[1]),
	SND_SOC_DAPM_SWITCH("VAD_Virt3", SND_SOC_NOPM, 0, 0,
				&vad_ad_virt_switch[2]),
};

/* sprd_codec supported interconnection */
static const struct snd_soc_dapm_route sprd_codec_intercon[] = {
/* power and clock */
	{"ANA_CLK", NULL, "Analog Power"},

	{"CLK_DCL_32K", NULL, "ANA_CLK"},
	{"CLK_DCL_6M5", NULL, "CLK_DCL_32K"},
	{"ADC_IBIAS", NULL, "ADC_VREF_BUF"},

	{"CLK_DAC", NULL, "CLK_DCL_6M5"},
	{"CLK_DAC", NULL, "DCL"},
	/* check further, lineout not use, any negative effects? */
	{"CLK_DAC", NULL, "DIG_CLK_DRV_SOFT"},
	{"CLK_DAC", NULL, "DIG_CLK_DAC_BUF"},
	{"CLK_CP", NULL, "DALDO EN"},
	{"CP_LDO", NULL, "CLK_CP"},
	{"CP", NULL, "CP_LDO"},
	{"CLK_CP_32K", NULL, "CP"},
	{"CP AD Cali", NULL, "CLK_CP_32K"},
	{"CLK_DAC", NULL, "CP AD Cali"},
	{"CLK_DAC", NULL, "BIAS"},

	{"CLK_ADC", NULL, "CLK_DCL_32K"},
	{"CLK_ADC", NULL, "DCL"},
	{"CLK_ADC", NULL, "DIG_CLK_DRV_SOFT"},
	{"CLK_ADC_Norm", NULL, "CLK_ADC"},
	{"CLK_ADC_Norm", NULL, "ADC_IBIAS"},

/* DA route */
	{"DAC SPK", NULL, "CLK_DAC"},
	{"DAC HP", NULL, "CLK_DAC"},

	{"ADie Digital DAC0 Switch", NULL, "DAC SPK"},
	{"ADie Digital DAC1 Switch", NULL, "DAC SPK"},
	{"ADie Digital DAC2 Switch", NULL, "DAC SPK"},

	{"ADie Digital DAC0 Switch", NULL, "DAC HP"},
	{"ADie Digital DAC1 Switch", NULL, "DAC HP"},
	{"ADie Digital DAC2 Switch", NULL, "DAC HP"},

	{"DAC Virt", NULL, "ADie Digital DAC0 Switch"},
	{"DAC Virt", NULL, "ADie Digital DAC1 Switch"},
	{"DAC Virt", NULL, "ADie Digital DAC2 Switch"},
	{"DRV SOFT EN", NULL, "DAC Virt"},
	{"DAC Gain", NULL, "DRV SOFT EN"},

/* SPK */
	{"DRV SOFT T", NULL, "SDM DC OS"},
	{"DRV SOFT T", NULL, "DAC Gain"},
	{"DAAO OS", NULL, "DRV SOFT T"},
	{"AO Virt", NULL, "DAAO OS"},

	{"AO Mixer", "AOR Switch", "AO Virt"},/* AOR not in demux */
	{"DAAOR EN", NULL, "AO Mixer"},
	{"DA AOR", "Switch", "DAAOR EN"},
	{"SDAAOR AO", NULL, "DA AOR"},
	{"AO Virt2", NULL, "SDAAOR AO"},

	{"AO Mixer", "AOL Switch", "AO Virt"},
	{"DAAOL EN", NULL, "AO Mixer"},
	{"AOL EAR Sel", NULL, "DAAOL EN"},
	{"AOL Virt", "AOL", "AOL EAR Sel"},/* AOL is in demux */
	{"AOL EAR Sel2", NULL, "AOL Virt"},

	{"SDAAOL AO", "AOL", "AOL EAR Sel2"},
	{"AO Virt2", NULL, "SDAAOL AO"},

	{"AO CUR", NULL, "AO Virt2"},
	{"AO EN", NULL, "AO CUR"},
	{"SPK PA", NULL, "AO EN"},
	{"SPK PA", NULL, "DIG_CLK_RCV"},/* check further, enable rcv in spk? */
	{"SPK Pin", NULL, "SPK PA"},

/* HP */
	{"HP DEPOP", NULL, "DIG_CLK_HPDPOP"},
	{"HP DEPOP", NULL, "DIG_CLK_INTC"},
	{"HP DEPOP", NULL, "SDM DC OS"},
	{"HPRCV COM Virt", NULL, "DAC Gain"},
	{"HP RE CALI", NULL, "HPRCV COM Virt"},
	{"DNS", NULL, "HP RE CALI"},
	{"DAHP OS", NULL, "DNS"},

	{"DAHPL EN", NULL, "DAHP OS"},
	{"HPL EAR Sel", NULL, "DAHPL EN"},
	{"HPL Path", "HPL", "HPL EAR Sel"},
	{"HPL Mixer", "DACLHPL Switch", "HPL Path"},
	{"HPL EAR Sel2", NULL, "HPL Mixer"},/* HPL */
	{"HPL Gain", "HPL", "HPL EAR Sel2"},
	{"HP DEPOP", NULL, "HPL Gain"},

	{"DAHPR EN", NULL, "DAHP OS"},
	{"HPR Mixer", "DACRHPR Switch", "DAHPR EN"},
	{"HPR Gain", NULL, "HPR Mixer"},/* HPR */
	{"HP DEPOP", NULL, "HPR Gain"},

	{"HP Virt", "Switch", "HP DEPOP"},
	{"HP CHN EN", NULL, "HP Virt"},
	{"HP Pin", NULL, "HP CHN EN"},

/* EAR */
	{"RCV DEPOP", NULL, "DIG_CLK_INTC"},
	{"RCV DEPOP", NULL, "DIG_CLK_RCV"},
	{"HPL EAR Sel", NULL, "DAC Gain"},
	{"AOL EAR Sel", NULL, "DAC Gain"},

	{"EAR_HPL Path", "EAR", "HPL EAR Sel"},
	{"EAR_HPL Mixer", "DACHPL Switch", "EAR_HPL Path"},
	{"SDAHPL RCV", NULL, "EAR_HPL Mixer"},
	{"HPL EAR Sel2", NULL, "SDAHPL RCV"},
	{"EAR Switch", "EAR", "HPL EAR Sel2"},

	{"EAR_AOL Path", "EAR", "AOL EAR Sel"},
	{"EAR_AOL Mixer", "DACAOL Switch", "EAR_AOL Path"},
	{"SDAAOL RCV", NULL, "EAR_AOL Mixer"},
	{"AOL EAR Sel2", NULL, "SDAAOL RCV"},
	{"EAR Switch", "EAR", "AOL EAR Sel2"},

	{"RCV DEPOP", NULL, "EAR Switch"},
	{"EAR Gain", NULL, "RCV DEPOP"},
	{"EAR Pin", NULL, "EAR Gain"},

/* AD route */
	{"ADC_RCCAL_RSTN", NULL, "BIAS"},
	{"ADC_RCCAL_EN", NULL, "BIAS"},
	{"ADC_1_CLK", NULL, "BIAS"},
	{"ADC_2_CLK", NULL, "BIAS"},
	{"ADC_3_CLK", NULL, "BIAS"},
	{"ADC_1_CLK", NULL, "ADC_RCCAL_EN"},
	{"ADC_2_CLK", NULL, "ADC_RCCAL_EN"},
	{"ADC_3_CLK", NULL, "ADC_RCCAL_EN"},
	{"ADC_1_CLK", NULL, "ADC_RCCAL_RSTN"},
	{"ADC_2_CLK", NULL, "ADC_RCCAL_RSTN"},
	{"ADC_3_CLK", NULL, "ADC_RCCAL_RSTN"},
	{"ADC_1 Switch", NULL, "ADC_1_CLK"},
	{"ADC_2 Switch", NULL, "ADC_2_CLK"},
	{"ADC_3 Switch", NULL, "ADC_3_CLK"},

	{"VAD_AD_CLK", NULL, "CLK_ADC"},
	{"VAD_AD Switch", NULL, "VAD_AD_CLK"},
	{"ADC_1 Gain", NULL, "ADC_1 Mixer"},
	{"ADC_2 Gain", NULL, "ADC_2 Mixer"},
	{"ADC_3 Gain", NULL, "ADC_3 Mixer"},
	{"VAD_AD Gain", NULL, "VAD_Virt"},
	{"ADC_1 Switch", NULL, "ADC_1 Gain"},
	{"ADC_2 Switch", NULL, "ADC_2 Gain"},
	{"ADC_3 Switch", NULL, "ADC_3 Gain"},
	{"VAD_AD Switch", NULL, "VAD_AD Gain"},
	/*
	 * Nate.wei: ADC_1 ADC_2 --> AUD_ADD0
	 * ADC_3 (ADC_4 in future)  --> AUD_ADD1
	 * ADC_3 and VAD can't work at the same time
	 * aud digital: ADC_1 ADC_3 --> adc_en_l
	 * ADC_2 (ADC_4 in future) --> adc_en_r
	 */
	{"ADie Digital ADC1 Switch", NULL, "ADC_1 Switch"},
	{"ADie Digital ADC2 Switch", NULL, "ADC_2 Switch"},
	{"ADie Digital ADC3 Switch", NULL, "ADC_3 Switch"},
	{"ADie Digital ADC1 Switch", NULL, "VAD_AD Switch"},
	{"ADie Digital ADC2 Switch", NULL, "VAD_AD Switch"},
	{"ADie Digital ADC3 Switch", NULL, "VAD_AD Switch"},

	{"VAD_Virt1", "Switch", "ADie Digital ADC1 Switch"},
	{"VAD_Virt2", "Switch", "ADie Digital ADC2 Switch"},
	{"VAD_Virt3", "Switch", "ADie Digital ADC3 Switch"},

	{"AUD ADC0", "Switch", "ADie Digital ADC1 Switch"},
	{"AUD ADC1", "Switch", "ADie Digital ADC2 Switch"},
	{"AUD ADC2", "Switch", "ADie Digital ADC3 Switch"},

	/* "Normal-Capture */
	{"ADC", NULL, "AUD ADC0"},
	{"ADC", NULL, "AUD ADC1"},
	{"ADC", NULL, "AUD ADC2"},

	{"ADC", NULL, "CLK_ADC_Norm"},

/* MIC */
	{"MIC Pin", NULL, "MICBIAS1"},
	{"MIC2 Pin", NULL, "MICBIAS2"},
	{"MIC3 Pin", NULL, "MICBIAS2"},
	{"HPMIC Pin", NULL, "HEADMICBIAS"},
	{"ADC_1 Mixer", "MIC1PGA_1 Switch", "MIC Pin"},
	{"ADC_2 Mixer", "MIC2PGA_2 Switch", "MIC2 Pin"},
	{"ADC_3 Mixer", "MIC3PGA_3 Switch", "MIC3 Pin"},
	{"ADC_1 Mixer", "HPMICPGA_1 Switch", "HPMIC Pin"},
	{"ADC_2 Mixer", "HPMICPGA_2 Switch", "HPMIC Pin"},
	/* modify for HDR */
	{"ADC_3 Mixer", "HPMICPGA_3 Switch", "MIC Pin"},
	{"VAD_SMIC1", "Switch", "MIC Pin"},
	{"VAD_SMIC2", "Switch", "MIC2 Pin"},
	{"VAD_SMIC3", "Switch", "MIC3 Pin"},
	{"VAD_Virt", NULL, "VAD_SMIC1"},
	{"VAD_Virt", NULL, "VAD_SMIC2"},
	{"VAD_Virt", NULL, "VAD_SMIC3"},

/* ADie loop */
	{"ADC-DAC Adie Loop", "switch", "ADC"},
	{"ADC-DAC Adie Loop post", NULL, "ADC-DAC Adie Loop"},
	{"DAC SPK", NULL, "ADC-DAC Adie Loop post"},
	{"DAC HP", NULL, "ADC-DAC Adie Loop post"},

	{"Virt Output Pin", NULL, "Virt Output"},
	{"Virt Output Pin", NULL, "VAD_Virt1"},
	{"Virt Output Pin", NULL, "VAD_Virt2"},
	{"Virt Output Pin", NULL, "VAD_Virt3"},
};

static int sprd_codec_info_get(struct snd_kcontrol *kcontrol,
			       struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	sp_asoc_pr_info("chip_id 0x%x, ver_id 0x%x, hw_index %d\n",
			sprd_codec->ana_chip_id, sprd_codec->ana_chip_ver_id,
			AUDIO_CODEC_9650);

	ucontrol->value.integer.value[0] = AUDIO_CODEC_9650;
	return 0;
}

static int sprd_codec_inter_pa_get(struct snd_kcontrol *kcontrol,
				   struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
	    (struct soc_mixer_control *)kcontrol->private_value;
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	int max = mc->max;
	unsigned int invert = mc->invert;

	ucontrol->value.integer.value[0] = sprd_codec->inter_pa.value;

	if (invert) {
		ucontrol->value.integer.value[0] =
		    max - ucontrol->value.integer.value[0];
	}

	return 0;
}

static int sprd_codec_inter_pa_put(struct snd_kcontrol *kcontrol,
				   struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
	    (struct soc_mixer_control *)kcontrol->private_value;
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	int max = mc->max;
	unsigned int mask = BIT(fls(max)) - 1;
	unsigned int invert = mc->invert;
	unsigned int val;

	sp_asoc_pr_info("Config inter PA 0x%lx\n",
			ucontrol->value.integer.value[0]);

	val = ucontrol->value.integer.value[0] & mask;
	if (invert)
		val = max - val;

	sprd_codec->inter_pa.value = val;

	return 0;
}

static int sprd_codec_fixed_rate_get(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->fixed_sample_rate[0];

	return 0;
}

static int sprd_codec_fixed_rate_put(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	int i;
	u32 fixed_rate;

	fixed_rate = ucontrol->value.integer.value[0];

	sp_asoc_pr_info("%s fixed rate %u\n", __func__, fixed_rate);
	for (i = 0; i < CODEC_PATH_MAX; i++)
		sprd_codec->fixed_sample_rate[i] = fixed_rate;

	return 0;
}

static int sprd_codec_get_hp_mix_mode(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->hp_mix_mode;

	return 0;
}

#ifdef AUTO_DA_MODE_SWITCH
static struct snd_kcontrol *sprd_codec_find_ctrl(struct snd_soc_component *codec,
						 char *name)
{
	struct snd_soc_card *card = codec ? codec->card : NULL;
	struct snd_ctl_elem_id id = {.iface = SNDRV_CTL_ELEM_IFACE_MIXER};

	if (!codec || !name)
		return NULL;
	memcpy(id.name, name, strlen(name));

	return snd_ctl_find_id(card->snd_card, &id);
}

static int sprd_codec_get_ctrl(struct snd_soc_component *codec, char *name)
{
	struct snd_kcontrol *kctrl;
	int ret = 0;

	kctrl = sprd_codec_find_ctrl(codec, name);
	if (kctrl)
		ret = dapm_kcontrol_get_value(kctrl);

	return ret;
}

static int sprd_codec_da_mode_switch(struct snd_soc_component *codec, bool on)
{
	struct snd_kcontrol *kctrl;
	struct snd_ctl_elem_value ucontrol = {
		.value.integer.value[0] = on,
	};

	kctrl = sprd_codec_find_ctrl(codec, "DA mode Switch");
	sp_asoc_pr_dbg("%s ctrl=%p, %s\n", __func__,
		       kctrl, on ? "on" : "off");
	if (!kctrl)
		return -EPERM;

	return snd_soc_dapm_put_volsw(kctrl, &ucontrol);
}
#endif

static int sprd_codec_set_hp_mix_mode(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	sprd_codec->hp_mix_mode = ucontrol->value.integer.value[0];

	return 0;
}

static int sprd_codec_spk_dg_fall_get(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->spk_fall_dg;

	return 0;
}

static int sprd_codec_spk_dg_fall_set(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	sprd_codec->spk_fall_dg = ucontrol->value.integer.value[0];
	return 0;
}

static int sprd_codec_daldo_bypass_get(struct snd_kcontrol *kcontrol,
				       struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->daldo_bypass;

	return 0;
}

static int sprd_codec_daldo_bypass_put(struct snd_kcontrol *kcontrol,
				       struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	sprd_codec->daldo_bypass = !!ucontrol->value.integer.value[0];
	sp_asoc_pr_info("%s daldo_bypass %d\n", __func__,
			sprd_codec->daldo_bypass);

	return 0;
}


static int sprd_codec_drv_soft_t_get(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->drv_soft_t;

	return 0;
}

static int sprd_codec_drv_soft_t_put(struct snd_kcontrol *kcontrol,
				     struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;

	if (ucontrol->value.integer.value[0] > mc->max ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->drv_soft_t = ucontrol->value.integer.value[0];
	sp_asoc_pr_info("drv_soft_t %d\n", sprd_codec->drv_soft_t);

	return 0;
}

static int sprd_codec_daaol_buf_dccal_get(struct snd_kcontrol *kcontrol,
					  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->daaol_buf_dccal;

	return 0;
}

static int sprd_codec_daaol_buf_dccal_put(struct snd_kcontrol *kcontrol,
					  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;

	if (ucontrol->value.integer.value[0] >= texts->items ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->daaol_buf_dccal =
		(enum DA_BUF_CAL_MODE_TYPE)ucontrol->value.integer.value[0];
	sp_asoc_pr_info("daaol_buf_dccal %s\n",
			da_buf_cal_mode_txt[sprd_codec->daaol_buf_dccal]);

	return 0;
}

static int sprd_codec_daaor_buf_dccal_get(struct snd_kcontrol *kcontrol,
					  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->daaor_buf_dccal;

	return 0;
}

static int sprd_codec_daaor_buf_dccal_put(struct snd_kcontrol *kcontrol,
					  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;

	if (ucontrol->value.integer.value[0] >= texts->items ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->daaor_buf_dccal =
		(enum DA_BUF_CAL_MODE_TYPE)ucontrol->value.integer.value[0];
	sp_asoc_pr_info("daaor_buf_dccal %s\n",
			da_buf_cal_mode_txt[sprd_codec->daaor_buf_dccal]);

	return 0;
}

static int sprd_codec_dahp_os_inv_get(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->dahp_os_inv;

	return 0;
}

static int sprd_codec_dahp_os_inv_put(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;

	if (ucontrol->value.integer.value[0] >= texts->items ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->dahp_os_inv =
		(enum INVERT_MODE_TYPE)ucontrol->value.integer.value[0];
	sp_asoc_pr_info("dahp_os_inv %s\n",
			sprd_codec->dahp_os_inv ? "invert" : "normal");

	return 0;
}

static int sprd_codec_dahp_os_d_get(struct snd_kcontrol *kcontrol,
				    struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->dahp_os_d;

	return 0;
}

static int sprd_codec_dahp_os_d_put(struct snd_kcontrol *kcontrol,
				    struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;

	if (ucontrol->value.integer.value[0] > mc->max ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->dahp_os_d = ucontrol->value.integer.value[0];
	sp_asoc_pr_info("dahp_os_d %d\n", sprd_codec->dahp_os_d);

	return 0;
}

static int sprd_codec_dahpl_buf_dccal_get(struct snd_kcontrol *kcontrol,
					  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->dahpl_buf_dccal;

	return 0;
}

static int sprd_codec_dahpl_buf_dccal_put(struct snd_kcontrol *kcontrol,
					  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;

	if (ucontrol->value.integer.value[0] >= texts->items ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->dahpl_buf_dccal =
		(enum DA_BUF_CAL_MODE_TYPE)ucontrol->value.integer.value[0];
	sp_asoc_pr_info("dahpl_buf_dccal %s\n",
			da_buf_cal_mode_txt[sprd_codec->dahpl_buf_dccal]);

	return 0;
}

static int sprd_codec_dahpr_buf_dccal_get(struct snd_kcontrol *kcontrol,
					  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->dahpr_buf_dccal;

	return 0;
}

static int sprd_codec_dahpr_buf_dccal_put(struct snd_kcontrol *kcontrol,
					  struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;

	if (ucontrol->value.integer.value[0] >= texts->items ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->dahpr_buf_dccal =
		(enum DA_BUF_CAL_MODE_TYPE)ucontrol->value.integer.value[0];
	sp_asoc_pr_info("dahpr_buf_dccal %s\n",
			da_buf_cal_mode_txt[sprd_codec->dahpr_buf_dccal]);

	return 0;
}

static int sprd_codec_rcv_pop_ramp_get(struct snd_kcontrol *kcontrol,
				       struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->rcv_pop_ramp;

	return 0;
}

static int sprd_codec_rcv_pop_ramp_put(struct snd_kcontrol *kcontrol,
				       struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_mixer_control *mc =
		(struct soc_mixer_control *)kcontrol->private_value;

	if (ucontrol->value.integer.value[0] > mc->max ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->rcv_pop_ramp = ucontrol->value.integer.value[0];
	sp_asoc_pr_info("rcv_pop_ramp %d\n", sprd_codec->rcv_pop_ramp);

	return 0;
}

static int sprd_codec_hp_chn_type_get(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->hp_chn_type;

	return 0;
}

static int sprd_codec_hp_chn_type_put(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;

	if (ucontrol->value.integer.value[0] >= texts->items ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->hp_chn_type =
		(enum HP_CHANNEL_TYPE)ucontrol->value.integer.value[0];
	sp_asoc_pr_info("hp type %s\n",
			hp_chn_type_txt[sprd_codec->hp_chn_type]);

	return 0;
}

static int bias_power_get(struct snd_kcontrol *kcontrol,
				   struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->bias_en;

	return 0;
}

static int bias_power_put(struct snd_kcontrol *kcontrol,
				   struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	bool on_off;
	int ret = 0;

	on_off = !!ucontrol->value.integer.value[0];
	if (on_off) {
		ret = regulator_enable(sprd_codec->bias);
		if (ret) {
			pr_err("bias regulator en failed");
			return ret;
		}
	} else {
		ret = regulator_disable(sprd_codec->bias);
		if (ret) {
			pr_err("bias regulator en failed");
			return ret;
		}
	}
	sprd_codec->bias_en = on_off;
	pr_info("BIAS on_off %d", on_off);

	return 0;
}

static int sprd_codec_get_ana_chip_id(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->ana_chip_ver_id;

	sp_asoc_pr_info("%s ana_chip_ver_id = %x\n", __func__,
					sprd_codec->ana_chip_ver_id);

	return 0;
}

static int sprd_codec_spkl_chn_type_get(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->spkl_chn_type;

	return 0;
}

static int sprd_codec_spkl_chn_type_put(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	u32 spkl_type;

	if (ucontrol->value.integer.value[0] >= texts->items ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->spkl_chn_type =
		(enum SPK_CHANNEL_TYPE)ucontrol->value.integer.value[0];

	sp_asoc_pr_info("spkl chn type %s\n",
			spk_chn_type_txt[sprd_codec->spkl_chn_type]);

	switch (sprd_codec->spkl_chn_type) {
	case SPK_DAS_TYPE:
		spkl_type = BIT_RG_AUD_DASL_SEL(0x0);
		break;
	case SPK_HPL_TYPE:
		spkl_type = BIT_RG_AUD_DASL_SEL(0x1);
		break;
	case SPK_HPR_TYPE:
		spkl_type = BIT_RG_AUD_DASL_SEL(0x2);
		break;
	default:
		spkl_type = BIT_RG_AUD_DASL_SEL(0x0);
	}

	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG2),
			BIT_RG_AUD_DASL_SEL(0x3), spkl_type);

	return 0;
}

static int sprd_codec_spkr_chn_type_get(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->spkr_chn_type;

	return 0;
}

static int sprd_codec_spkr_chn_type_put(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;
	u32 spkr_type;

	if (ucontrol->value.integer.value[0] >= texts->items ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->spkr_chn_type =
		(enum SPK_CHANNEL_TYPE)ucontrol->value.integer.value[0];

	sp_asoc_pr_info("spkr chn type %s\n",
			spk_chn_type_txt[sprd_codec->spkr_chn_type]);

	switch (sprd_codec->spkr_chn_type) {
	case SPK_DAS_TYPE:
		spkr_type = BIT_RG_AUD_DASR_SEL(0x0);
		break;
	case SPK_HPL_TYPE:
		spkr_type = BIT_RG_AUD_DASR_SEL(0x1);
		break;
	case SPK_HPR_TYPE:
		spkr_type = BIT_RG_AUD_DASR_SEL(0x2);
		break;
	default:
		spkr_type = BIT_RG_AUD_DASR_SEL(0x0);
	}

	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_DAC_CFG2),
			BIT_RG_AUD_DASR_SEL(0x3), spkr_type);


	return 0;
}

static int sprd_hf_impd_cal_get(struct snd_kcontrol *kcontrol,
				       struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->impd_en;

	return 0;
}

static int sprd_hf_impd_cal_put(struct snd_kcontrol *kcontrol,
				       struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	sprd_codec->impd_en = !!ucontrol->value.integer.value[0];
	sp_asoc_pr_info("%s impd_en %d\n", __func__,
			sprd_codec->impd_en);

	impd_get_impd_val();

	return 0;
}

static int sprd_codec_topa_adc01_sel_get(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ucontrol->value.integer.value[0] = sprd_codec->adc01_chn_switch;

	return 0;
}

static int sprd_codec_topa_adc01_sel_put(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_component *codec = snd_soc_kcontrol_component(kcontrol);
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct soc_enum *texts = (struct soc_enum *)kcontrol->private_value;

	if (ucontrol->value.integer.value[0] >= texts->items ||
	    ucontrol->value.integer.value[0] < 0) {
		pr_err("%s index outof bounds error\n", __func__);
		return -EINVAL;
	}

	sprd_codec->adc01_chn_switch =
		(enum TOPA_ADC01_SEL_TYPE)ucontrol->value.integer.value[0];
	sp_asoc_pr_info("topa adc0/adc1 sel mic chn %s\n",
			topa_adc01_sel_type_txt[sprd_codec->adc01_chn_switch]);

	sprd_topa_adc01_sel_mic(codec);

	return 0;
}

static const struct snd_kcontrol_new sprd_codec_snd_controls[] = {
	SOC_ENUM_EXT("Aud Codec Info", codec_info_enum,
		     sprd_codec_info_get, NULL),
	SOC_SINGLE_EXT("Inter PA Config", 0, 0, INT_MAX, 0,
		       sprd_codec_inter_pa_get, sprd_codec_inter_pa_put),
	SOC_SINGLE_EXT("HP mix mode", 0, 0, INT_MAX, 0,
		       sprd_codec_get_hp_mix_mode, sprd_codec_set_hp_mix_mode),
	SOC_SINGLE_EXT("SPK DG fall", 0, 0, INT_MAX, 0,
		       sprd_codec_spk_dg_fall_get, sprd_codec_spk_dg_fall_set),

	SOC_SINGLE_EXT("TEST_FIXED_RATE", 0, 0, INT_MAX, 0,
		       sprd_codec_fixed_rate_get, sprd_codec_fixed_rate_put),
	SOC_SINGLE_EXT("Codec Digital Access Disable", SND_SOC_NOPM, 0, 1, 0,
		       dig_access_disable_get, dig_access_disable_put),
	SOC_SINGLE_EXT("Codec Digital Access Disable Check", SND_SOC_NOPM, 0, 1, 0,
		       dig_access_disable_check_get, dig_access_disable_check_put),
	SOC_SINGLE_EXT("DALDO BYPASS", SND_SOC_NOPM, 0, 1, 0,
		       sprd_codec_daldo_bypass_get,
		       sprd_codec_daldo_bypass_put),
	SOC_SINGLE_EXT("DRV SOFT T", SND_SOC_NOPM, 0, 7, 0,
		       sprd_codec_drv_soft_t_get, sprd_codec_drv_soft_t_put),
	/* hw_mode in default */
	SOC_ENUM_EXT("DAAOL BUF DCCAL", da_buf_dccal_mode_enum,
		     sprd_codec_daaol_buf_dccal_get,
		     sprd_codec_daaol_buf_dccal_put),
	SOC_ENUM_EXT("DAAOR BUF DCCAL", da_buf_dccal_mode_enum,
		     sprd_codec_daaor_buf_dccal_get,
		     sprd_codec_daaor_buf_dccal_put),
	SOC_ENUM_EXT("DAHP OS INV", lrclk_sel_enum,
		     sprd_codec_dahp_os_inv_get, sprd_codec_dahp_os_inv_put),
	SOC_SINGLE_EXT("DAHP OS D", SND_SOC_NOPM, 0, 7, 0,
		       sprd_codec_dahp_os_d_get, sprd_codec_dahp_os_d_put),
	/*
	 * don't do cali on AA chip
	 * choose one from following(do not choose both):
	 * option 1. do cali(For not AA chip or need cali):
	 * kcontrol "DAHPL BUF DCCAL" --> "HW_CAL_MODE"
	 * kcontrol "DAHPR BUF DCCAL" --> "HW_CAL_MODE"
	 *
	 * option 2. not do cali(For AA chip or needn't cali):
	 * kcontrol "DAHPL BUF DCCAL" --> "SW_CAL_MODE" or NOT_CAL
	 * kcontrol "DAHPR BUF DCCAL" --> "SW_CAL_MODE" or NOT_CAL
	 */
	SOC_ENUM_EXT("DAHPL BUF DCCAL", da_buf_dccal_mode_enum,
		     sprd_codec_dahpl_buf_dccal_get,
		     sprd_codec_dahpl_buf_dccal_put),
	SOC_ENUM_EXT("DAHPR BUF DCCAL", da_buf_dccal_mode_enum,
		     sprd_codec_dahpr_buf_dccal_get,
		     sprd_codec_dahpr_buf_dccal_put),
	SOC_SINGLE_EXT("RCV POP RAMP", SND_SOC_NOPM, 0, 1, 0,
		       sprd_codec_rcv_pop_ramp_get,
		       sprd_codec_rcv_pop_ramp_put),
	SOC_ENUM_EXT("HP CHN TYPE", hp_chn_type_enum,
		     sprd_codec_hp_chn_type_get,
		     sprd_codec_hp_chn_type_put),
	SOC_SINGLE_EXT("BIAS Power", SND_SOC_NOPM, 0, 1, 0,
		bias_power_get, bias_power_put),
	SOC_SINGLE_EXT("Codec Chip ID", 0, 0, INT_MAX, 0,
		       sprd_codec_get_ana_chip_id, NULL),
	SOC_ENUM_EXT("SPKL CHN TYPE", spk_chn_type_enum,
		    sprd_codec_spkl_chn_type_get,
		    sprd_codec_spkl_chn_type_put),
	SOC_ENUM_EXT("SPKR CHN TYPE", spk_chn_type_enum,
		    sprd_codec_spkr_chn_type_get,
		    sprd_codec_spkr_chn_type_put),
	SOC_SINGLE_EXT("IMPD ENABLE", SND_SOC_NOPM, 0, 1, 0,
		       sprd_hf_impd_cal_get,
		       sprd_hf_impd_cal_put),
	SOC_ENUM_EXT("TOPA ADC01 CHN SEL", topa_adc01_sel_enum,
		     sprd_codec_topa_adc01_sel_get, sprd_codec_topa_adc01_sel_put),
	SOC_SINGLE_EXT("ADIE DNS BYPASS", SND_SOC_NOPM, 0, 1, 0,
		       sprd_codec_dns_bypass_get,
		       sprd_codec_dns_bypass_put),
#if defined(CONFIG_ZTE_FEATURE_MIC_DOA)
	SOC_SINGLE_EXT("Mic Doa Angle", 0, 0, INT_MAX, 0,
		sprd_codec_mic_doa_get, sprd_codec_mic_doa_put),
#endif
};

static unsigned int sprd_codec_read(struct snd_soc_component *codec,
				    unsigned int reg)
{
	/*
	 * Because snd_soc_component_update_bits reg is 16 bits short type,
	   so muse do following convert
	 */
	if (IS_SPRD_CODEC_AP_RANG(reg | SPRD_CODEC_AP_BASE_HI)) {
		reg |= SPRD_CODEC_AP_BASE_HI;
		return arch_audio_codec_read(reg);
	}

	sp_asoc_pr_dbg("read, register is not codec's reg 0x%x\n", reg);

	return 0;
}

static int sprd_codec_write(struct snd_soc_component *codec, unsigned int reg,
			    unsigned int val)
{
	int ret = 0;

	if (IS_SPRD_CODEC_AP_RANG(reg | SPRD_CODEC_AP_BASE_HI)) {
		reg |= SPRD_CODEC_AP_BASE_HI;
		sp_asoc_pr_reg("A[0x%04x] R:[0x%08x]\n",
			       (reg - CODEC_AP_BASE_AGCP) & 0xFFFF,
			       arch_audio_codec_read(reg));
		ret = arch_audio_codec_write(reg, val);
		sp_asoc_pr_reg("A[0x%04x] W:[0x%08x] R:[0x%08x]\n",
			       (reg - CODEC_AP_BASE_AGCP) & 0xFFFF,
			       val, arch_audio_codec_read(reg));
		return ret;
	}

	sp_asoc_pr_dbg("write, register is not codec's reg 0x%x\n", reg);

	return ret;
}

static int sprd_codec_pcm_hw_params(struct snd_pcm_substream *substream,
				    struct snd_pcm_hw_params *params,
				    struct snd_soc_dai *dai)
{
	return 0;
}

static int sprd_codec_pcm_hw_free(struct snd_pcm_substream *substream,
				  struct snd_soc_dai *dai)
{
	return 0;
}

static int sprd_codec_pcm_hw_startup(struct snd_pcm_substream *substream,
				     struct snd_soc_dai *dai)
{
	struct sprd_codec_priv *sprd_codec =
		snd_soc_component_get_drvdata(dai->component);

	/* notify only once */
	if (sprd_codec->startup_cnt == 0)
		headset_set_audio_state(true);
	sprd_codec->startup_cnt++;

	sp_asoc_pr_info("%s, startup_cnt=%d\n",
		       __func__, sprd_codec->startup_cnt);
	return 0;
}

static void sprd_codec_pcm_hw_shutdown(struct snd_pcm_substream *substream,
				       struct snd_soc_dai *dai)
{
	struct sprd_codec_priv *sprd_codec =
		snd_soc_component_get_drvdata(dai->component);

	if (sprd_codec->startup_cnt > 0)
		sprd_codec->startup_cnt--;
	if (sprd_codec->startup_cnt == 0)
		headset_set_audio_state(false);

	sp_asoc_pr_info("%s, startup_cnt=%d\n",
		       __func__, sprd_codec->startup_cnt);
}

static int sprd_codec_pcm_hw_mute_stream(struct snd_soc_dai *dai, int mute, int direction)
{
	struct sprd_codec_priv *sprd_codec =
		snd_soc_component_get_drvdata(dai->component);
	struct snd_soc_component *codec = sprd_codec->codec;

	if (dai->id == SPRD_CODEC_SPK_DAI_ID) {
		if (mute) {
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC8),
						AO_G(0xf), AO_G(0xf));
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC8),
						RCV_G(0xf), RCV_G(0xf));
			sprd_codec->spk_unmute_flag = false;
			sp_asoc_pr_info("%s, AO RCV mute\n", __func__);
		} else {
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC8),
					AO_G(0xf), AO_G(sprd_codec->spk_dg));
			snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC8),
					RCV_G(0xf), RCV_G(sprd_codec->rcv_dg));
			sprd_codec->spk_unmute_flag = true;
			sp_asoc_pr_info("%s, spk_dg = 0x%x, rcv_dg = 0x%x, AO RCV unmute\n",
					__func__, sprd_codec->spk_dg, sprd_codec->rcv_dg);
		}
	}

	return 0;
}

static struct snd_soc_dai_ops sprd_codec_dai_ops = {
	.hw_params = sprd_codec_pcm_hw_params,
	.hw_free = sprd_codec_pcm_hw_free,
	.startup = sprd_codec_pcm_hw_startup,
	.shutdown = sprd_codec_pcm_hw_shutdown,
	.mute_stream = sprd_codec_pcm_hw_mute_stream,
	.no_capture_mute = 1.
};

#ifdef CONFIG_PM
static int sprd_codec_soc_suspend(struct snd_soc_component *codec)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct regulator *regu = sprd_codec->head_mic;
	int ret = 0;

	if (regu && regulator_is_enabled(regu) &&
	    sprd_codec->startup_cnt == 0) {
		ret = regulator_set_mode(regu, REGULATOR_MODE_STANDBY);
		if (ret < 0) {
			sp_asoc_pr_info("%s, set mode ret=%d", __func__, ret);
			return ret;
		}
		ret = regulator_disable(sprd_codec->bg);
		if (ret) {
			pr_err("%s bg regulator disable failed",
			       __func__);
			return ret;
		}
		ret = snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU1),
					  HMIC_BIAS_VREF_SEL, 0);
		if (ret < 0) {
			sp_asoc_pr_info("%s, clear BG failed, ANA_PMU0=0x%x, ANA_PMU1=0x%x\n",
					__func__, arch_audio_codec_read(ANA_PMU0), arch_audio_codec_read(ANA_PMU1));
			return ret;
		}
	} else {
		sp_asoc_pr_info("%s ignored\n", __func__);
	}
	return 0;
}

static int sprd_codec_soc_resume(struct snd_soc_component *codec)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	struct regulator *regu = sprd_codec->head_mic;
	int ret = 0;

	if (regu && regulator_is_enabled(regu)) {
		ret = regulator_enable(sprd_codec->bg);
		if (ret) {
			pr_err("%s bg regulator enable failed",
			       __func__);
			return ret;
		}
		ret = snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU3), BG_FST_EN, BG_FST_EN);
		udelay(500);
		ret = snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU3), BG_FST_EN, 0);
		ret = snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU1),
				HMIC_BIAS_VREF_SEL, HMIC_BIAS_VREF_SEL);
		if (ret < 0) {
			sp_asoc_pr_info("%s, set BG failed, ANA_PMU0=0x%x, ANA_PMU1=0x%x\n",
					__func__, arch_audio_codec_read(ANA_PMU0), arch_audio_codec_read(ANA_PMU1));
			return ret;
		}

		ret = regulator_set_mode(regu, REGULATOR_MODE_NORMAL);
		if (ret < 0) {
			sp_asoc_pr_info("%s, set mode ret=%d", __func__, ret);
			return ret;
		}
	}
	return 0;
}
#else
#define sprd_codec_soc_suspend NULL
#define sprd_codec_soc_resume  NULL
#endif

/*
 * proc interface
 */

#ifdef CONFIG_PROC_FS
/* procfs interfaces for factory test: check if audio PA P/N is shorted. */
static void pa_short_stat_proc_read(struct snd_info_entry *entry,
				    struct snd_info_buffer *buffer)
{
	struct sprd_codec_priv *sprd_codec = entry->private_data;

	snd_iprintf(buffer, "CP short stat=%d\nPA short stat=%d\n",
		    sprd_codec->cp_short_stat, sprd_codec->pa_short_stat);
}

static void sprd_codec_proc_read(struct snd_info_entry *entry,
				 struct snd_info_buffer *buffer)
{
	struct sprd_codec_priv *sprd_codec = entry->private_data;
	struct snd_soc_component *codec = sprd_codec->codec;
	int reg;

	snd_iprintf(buffer, "%s analog part\n",
		codec->name);
	for (reg = SPRD_CODEC_AP_BASE;
			reg < SPRD_CODEC_AP_END; reg += 0x10) {
		snd_iprintf(buffer, "0x%04x | 0x%04x 0x%04x 0x%04x 0x%04x\n",
			    (unsigned int)(reg - SPRD_CODEC_AP_BASE)
			    , snd_soc_component_read(codec, reg + 0x00)
			    , snd_soc_component_read(codec, reg + 0x04)
			    , snd_soc_component_read(codec, reg + 0x08)
			    , snd_soc_component_read(codec, reg + 0x0C)
		);
	}

	/* For AUDIF registers
	 * 0x5c0 = 0x700 - 0x140;
	 */
	snd_iprintf(buffer, "%s audif\n", codec->name);
	for (reg = CTL_BASE_AUD_TOPA_RF; reg < 0x70 + CTL_BASE_AUD_TOPA_RF;
			reg += 0x10) {
		snd_iprintf(buffer, "0x%04x | 0x%04x 0x%04x 0x%04x 0x%04x\n",
			    (unsigned int)(reg - CTL_BASE_AUD_TOPA_RF)
			    , arch_audio_codec_read(reg + 0x00)
			    , arch_audio_codec_read(reg + 0x04)
			    , arch_audio_codec_read(reg + 0x08)
			    , arch_audio_codec_read(reg + 0x0C)
		);
	}
}

#define REG_PAIR_NUM 30
static void aud_glb_reg_read(struct snd_info_entry *entry,
			     struct snd_info_buffer *buffer)
{
	int i = 0, j = 0;
	struct glb_reg_dump *aud_glb_reg = NULL;
	struct glb_reg_dump *reg_p = NULL;
	struct sprd_codec_priv *sprd_codec = entry->private_data;
	struct snd_soc_component *codec = sprd_codec->codec;
	struct snd_card *card = codec->card->snd_card;

	sp_asoc_pr_info("%s in\n", __func__);
	aud_glb_reg = devm_kzalloc(card->dev,
				   sizeof(struct glb_reg_dump) * REG_PAIR_NUM,
				   GFP_KERNEL);
	if (aud_glb_reg == NULL) {
		sp_asoc_pr_info("%s not enough memory error\n", __func__);
		return;
	}
	reg_p = aud_glb_reg;
	AUDIO_GLB_REG_DUMP_LIST(reg_p);

	snd_iprintf(buffer, "audio global register dump\n");
	for (i = 0; i < REG_PAIR_NUM; i++) {
		for (j = 0; j < aud_glb_reg[i].count; j++) {
			if (aud_glb_reg[i].func)
				goto free;
			if (j == 0)
				snd_iprintf(buffer, "%30s: 0x%08lx 0x%08x\n",
					    aud_glb_reg[i].reg_name,
					    aud_glb_reg[i].reg +
					    sizeof(aud_glb_reg[i].reg) *
					    j, aud_glb_reg[i].func(
					(void *)(aud_glb_reg[i].reg +
					sizeof(aud_glb_reg[i].reg) * j))
				);
			else
				snd_iprintf(buffer, "%27s+%2d: %#08lx %#08x\n",
					    aud_glb_reg[i].reg_name, j,
					    aud_glb_reg[i].reg +
					    sizeof(aud_glb_reg[i].reg) *
					    j, aud_glb_reg[i].func(
					(void *)(aud_glb_reg[i].reg +
					sizeof(aud_glb_reg[i].reg) * j))
				);
		}
	}

free:
	devm_kfree(card->dev, aud_glb_reg);
}

static void sprd_codec_proc_init(struct sprd_codec_priv *sprd_codec)
{
	struct snd_info_entry *entry;
	struct snd_soc_component *codec = sprd_codec->codec;
	struct snd_card *card = codec->card->snd_card;

	sp_asoc_pr_info("%s in\n", __func__);
	if (!snd_card_proc_new(card, "sprd-codec", &entry))
		snd_info_set_text_ops(entry, sprd_codec, sprd_codec_proc_read);
	if (!snd_card_proc_new(card, "aud-glb", &entry))
		snd_info_set_text_ops(entry, sprd_codec, aud_glb_reg_read);

	if (!snd_card_proc_new(card, "short-check-stat", &entry))
		snd_info_set_text_ops(entry, sprd_codec,
				      pa_short_stat_proc_read);
}

/* !CONFIG_PROC_FS */
#else
static inline void sprd_codec_proc_init(struct sprd_codec_priv *sprd_codec)
{
}
#endif

#define SPRD_CODEC_PCM_RATES \
	(SNDRV_PCM_RATE_48000 | \
	 SNDRV_PCM_RATE_96000 | \
	 SNDRV_PCM_RATE_192000)

#define SPRD_CODEC_PCM_AD_RATES \
	(SNDRV_PCM_RATE_48000 | \
	 SNDRV_PCM_RATE_96000 | \
	 SNDRV_PCM_RATE_192000)

#define SPRD_CODEC_PCM_FATMATS (SNDRV_PCM_FMTBIT_S16_LE | \
				SNDRV_PCM_FMTBIT_S24_LE | \
				SNDRV_PCM_FMTBIT_S24_3LE | \
				SNDRV_PCM_FMTBIT_S32_LE)

/* PCM Playing and Recording default in full duplex mode */
static struct snd_soc_dai_driver sprd_codec_dai[] = {
	/* 0: SPK DAC*/
	{
		.id = SPRD_CODEC_SPK_DAI_ID,
		.name = "sprd-codec-normal-spk",
		.playback = {
			.stream_name = "Normal-Playback-SPK",
			.channels_min = 1,
			.channels_max = 2,
			.rates = SPRD_CODEC_PCM_RATES,
			.formats = SPRD_CODEC_PCM_FATMATS,
		},
		.ops = &sprd_codec_dai_ops,
	},
	/* 1: HP DAC*/
	{
		.id = SPRD_CODEC_HP_DAI_ID,
		.name = "sprd-codec-normal-hp",
		.playback = {
			.stream_name = "Normal-Playback-HP",
			.channels_min = 1,
			.channels_max = 2,
			.rates = SPRD_CODEC_PCM_RATES,
			.formats = SPRD_CODEC_PCM_FATMATS,
		},
		.ops = &sprd_codec_dai_ops,
	},
	/* 2: MIC ADC*/
	{
		.id = SPRD_CODEC_MIC_DAI_ID,
		.name = "sprd-codec-normal-capture",
		.capture = {
			.stream_name = "Normal-Capture",
			.channels_min = 1,
			.channels_max = 2,
			.rates = SPRD_CODEC_PCM_AD_RATES,
			.formats = SPRD_CODEC_PCM_FATMATS,
		},
		.ops = &sprd_codec_dai_ops,
	},
};

static void codec_reconfig_dai_rate(struct snd_soc_component *codec)
{
	struct snd_soc_card *card = codec->card;
	struct sprd_card_data *mdata = snd_soc_card_get_drvdata(card);
	unsigned int replace_adc_rate =
		mdata ? mdata->codec_replace_adc_rate : 0;
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	unsigned int *fixed_rates = sprd_codec->fixed_sample_rate;
	unsigned int unsupported_rates = UNSUPPORTED_AD_RATE;
	struct snd_soc_dai *dai;

	if (replace_adc_rate &&
	    (fixed_rates[CODEC_PATH_AD0] || fixed_rates[CODEC_PATH_AD1] || fixed_rates[CODEC_PATH_AD2]))
		dev_warn(codec->dev, "%s, both replacingrate and fixed rate are set for adc\n",
			 __func__);

	/* VBC SRC supported input rate: 32000, 44100, 48000. */
	if (replace_adc_rate == 32000 || replace_adc_rate == 48000) {
		sprd_codec->replace_rate = replace_adc_rate;
		dev_info(codec->dev, "%s, use rate(%u) for the unsupported rate capture\n",
			 __func__, replace_adc_rate);
		return;
	}

	/*
	 * If fixed_rates is provided, tell user that this codec supports
	 * all kinds of rates.
	 */
	list_for_each_entry(dai, &codec->dai_list, list) {
		if (fixed_rates[CODEC_PATH_DA0])
			dai->driver->playback.rates = SNDRV_PCM_RATE_CONTINUOUS;
		if ((dai->driver->id == SPRD_CODEC_IIS0_ID &&
		     fixed_rates[CODEC_PATH_AD0]) ||
		    (dai->driver->id != SPRD_CODEC_IIS0_ID &&
		     fixed_rates[CODEC_PATH_AD1]) ||
			(dai->driver->id != SPRD_CODEC_IIS0_ID &&
		     fixed_rates[CODEC_PATH_AD2]))
			dai->driver->capture.rates = SNDRV_PCM_RATE_CONTINUOUS;
		else
			dai->driver->capture.rates &= ~unsupported_rates;
	}
}

static int adc_capacitor_charge(struct snd_soc_component *codec)
{
	int ret = 0;

	pr_info("%s in %d\n", __func__, __LINE__);

	if (codec == NULL) {
		pr_err("%s, codec is NULL!", __func__);
		return 0;
	}
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);

	ret = regulator_enable(sprd_codec->vb);
	ret += regulator_enable(sprd_codec->bias);
	ret += regulator_enable(sprd_codec->bg);

	if (ret) {
		pr_err("%s vb bias bg regulator enable failed",
			    __func__);
		return ret;
	}
	regulator_set_mode(sprd_codec->vb, REGULATOR_MODE_NORMAL);

	micbias_set_cap_mode(codec);

	snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU1), MIC1_BIAS_EN,
				MIC1_BIAS_EN);
	snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU1), MIC2_BIAS_EN,
				MIC2_BIAS_EN);

	snd_soc_component_update_bits(codec, SOC_REG(ANA_VAD3), AD_LPFVCM_SW(0xf),
				AD_LPFVCM_SW(0x1));

	snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC1),
			SMIC2PGA_2 | SMIC1PGA_1 | SMIC3PGA_3,
			SMIC2PGA_2 | SMIC1PGA_1 | SMIC3PGA_3);

	snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), 0xffff, 0x7ff0);

	sprd_codec_wait(160);

	snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC1),
			SMIC2PGA_2 | SMIC1PGA_1 | SMIC3PGA_3, 0);

	snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0), 0xffff, 0);

	snd_soc_component_update_bits(codec, SOC_REG(ANA_VAD3), AD_LPFVCM_SW(0xf),
				AD_LPFVCM_SW(0x0));

	snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU1), MIC1_BIAS_EN, 0);
	snd_soc_component_update_bits(codec, SOC_REG(ANA_PMU1), MIC2_BIAS_EN, 0);

	/* Disable VB, BG & BIAS */

	regulator_disable(sprd_codec->vb);
	regulator_disable(sprd_codec->bias);
	regulator_set_mode(sprd_codec->vb, REGULATOR_MODE_STANDBY);

	return ret;
}
static int sprd_codec_soc_probe(struct snd_soc_component *codec)
{
	struct sprd_codec_priv *sprd_codec = snd_soc_component_get_drvdata(codec);
	int ret = 0;
	struct snd_soc_dapm_context *dapm = snd_soc_component_get_dapm(codec);

	if (!sprd_codec) {
		pr_err("%s sprd_codec NULL error\n", __func__);
		return -EINVAL;
	}

	sp_asoc_pr_info("%s in\n", __func__);

	codec_reconfig_dai_rate(codec);

	dapm->idle_bias_off = 1;

	sprd_codec->codec = codec;

	sprd_codec_proc_init(sprd_codec);

	snd_soc_dapm_ignore_suspend(dapm, "Normal-Playback-SPK");
	snd_soc_dapm_ignore_suspend(dapm, "Normal-Playback-HP");
	snd_soc_dapm_ignore_suspend(dapm, "Normal-Capture");
	snd_soc_dapm_ignore_suspend(dapm, "Virt Output Pin");

	/*
	 * Even without headset driver, codec could work well.
	 * So, igore the return status here.
	 */
	ret = sprd_headset_soc_probe(codec);
	if (ret == -EPROBE_DEFER) {
		sp_asoc_pr_info("The headset is not ready now\n");
		return ret;
	}

	/* fix badly THD+N quality in HP path at the first time */
//	snd_soc_component_update_bits(codec, SOC_REG(ANA_DAC1), DAHP_BUF_ITRIM,
//		DAHP_BUF_ITRIM);

	sprd_codec_aud_bg_cali_set(sprd_codec);

	snd_soc_component_update_bits(codec, SOC_REG(ANA_CDC0),
		ADC_1_RST | ADC_2_RST | ADC_3_RST,
		ADC_1_RST | ADC_2_RST | ADC_3_RST);

#if defined(CONFIG_ZTE_SND_SOC_AW87XXX) || defined(CONFIG_ZTE_SND_SOC_AW87XXX_AW87381_AW87565)
	ret = aw87xxx_add_codec_controls((void*)codec);
	if(ret < 0) {
			pr_err("add aw87xxx control failed\n");
	}
#endif
#if defined (CONFIG_ZTE_SND_SOC_FS1599) || defined(CONFIG_ZTE_SND_SOC_CODEC_FS1815N)
	ret = fsm_add_codec_controls((struct snd_soc_component *) codec);
	if(ret < 0) {
			pr_err("add fsm control failed\n");
	}
#endif
#if defined(CONFIG_ZTE_FEATURE_MIC_DOA)
	sprd_codec->idev = input_allocate_device();
	if (sprd_codec->idev == NULL) {
			pr_err("zte_audio input_allocate_device failed\n");
		return -ENOMEM;;
	}
	sprd_codec->idev->name = "doa_mic_angle";
	__set_bit(EV_KEY, sprd_codec->idev->evbit);
	input_set_capability(sprd_codec->idev, EV_KEY, KEY_LEFT);
	input_set_capability(sprd_codec->idev, EV_KEY, KEY_RIGHT);
	input_set_capability(sprd_codec->idev, EV_KEY, KEY_DOWN);
	ret = input_register_device(sprd_codec->idev);
	if (ret) {
		pr_err("zte_audio register input device failedn");
		return -ENODEV;
	}
#endif
	adc_capacitor_charge(codec);

	return ret;
}

/* power down chip */
static void sprd_codec_soc_remove(struct snd_soc_component *codec)
{
	sprd_headset_remove();
}

static int sprd_codec_power_regulator_init(struct sprd_codec_priv *sprd_codec,
					   struct device *dev)
{
	int ret;

	pr_info("%s in\n", __func__);
	sprd_codec_power_get(dev, &sprd_codec->head_mic, "HEADMICBIAS");
	sprd_codec_power_get(dev, &sprd_codec->vb, "VB");
	sprd_codec_power_get(dev, &sprd_codec->bg, "BG");
	ret = regulator_enable(sprd_codec->vb);
	pr_info("%s regulator_enable in, ret = %d\n", __func__, ret);
	if (!ret) {
		regulator_set_mode(sprd_codec->vb, REGULATOR_MODE_STANDBY);
		regulator_disable(sprd_codec->vb);
		pr_info("%s regulator_disable over!\n", __func__);
	}
	sprd_codec_power_get(dev, &sprd_codec->dahpl_chn, "DAHPL_CHN");
	sprd_codec_power_get(dev, &sprd_codec->bias, "BIAS");

	return 0;
}

static void sprd_codec_power_regulator_exit(struct sprd_codec_priv *sprd_codec)
{
	sprd_codec_power_put(&sprd_codec->main_mic);
	sprd_codec_power_put(&sprd_codec->head_mic);
	sprd_codec_power_put(&sprd_codec->vb);
	sprd_codec_power_put(&sprd_codec->bg);
	sprd_codec_power_put(&sprd_codec->dahpl_chn);
	sprd_codec_power_put(&sprd_codec->bias);
}

static struct snd_soc_component_driver soc_codec_dev_sprd_codec = {
	.probe = sprd_codec_soc_probe,
	.remove = sprd_codec_soc_remove,
	.suspend = sprd_codec_soc_suspend,
	.resume = sprd_codec_soc_resume,
	.read = sprd_codec_read,
	.write = sprd_codec_write,
	.dapm_widgets = sprd_codec_dapm_widgets,
	.num_dapm_widgets = ARRAY_SIZE(sprd_codec_dapm_widgets),
	.dapm_routes = sprd_codec_intercon,
	.num_dapm_routes = ARRAY_SIZE(sprd_codec_intercon),
	.controls = sprd_codec_snd_controls,
	.num_controls = ARRAY_SIZE(sprd_codec_snd_controls),
};

static int sprd_codec_aon_probe(struct platform_device *pdev)
{
	struct resource *res;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (res != NULL) {
		sprd_codec_aon_base = (unsigned long)
			devm_ioremap_resource(&pdev->dev, res);
		if (IS_ERR_VALUE(sprd_codec_aon_base)) {
			pr_err("error, cannot create iomap address for aon\n");
			return -EINVAL;
		}
	} else {
		pr_err("error, Must give me the aon reg address\n");
		return -EINVAL;
	}

	pm_runtime_set_active(&pdev->dev);
	pm_runtime_enable(&pdev->dev);
	dev_info(&pdev->dev, "<-- aon is enabled for THIS device now\n");

	return 0;
}

static int sprd_codec_dt_parse_mach(struct platform_device *pdev)
{
	int ret = 0, i;
	struct sprd_codec_priv *sprd_codec = platform_get_drvdata(pdev);
	struct device_node *np = pdev->dev.of_node;

	if (!np || !sprd_codec) {
		pr_err("%s error, np(%p) or sprd_codec(%p) is NULL\n",
		       __func__, np, sprd_codec);
		return 0;
	}

	/* Parsing codec properties located in machine. */
	ret = of_property_read_u32_array(np, "fixed-sample-rate",
					 sprd_codec->fixed_sample_rate,
					 CODEC_PATH_MAX);
	if (ret) {
		if (ret != -EINVAL)
			pr_warn("%s parsing 'fixed-sample-rate' failed\n",
				__func__);
		for (i = 0; i < CODEC_PATH_MAX; i++)
			sprd_codec->fixed_sample_rate[i] = 0;
	}
	pr_debug("%s fixed sample rate of codec: %u, %u, %u, %u, %u, %u\n", __func__,
		 sprd_codec->fixed_sample_rate[CODEC_PATH_DA0],
		 sprd_codec->fixed_sample_rate[CODEC_PATH_DA1],
		 sprd_codec->fixed_sample_rate[CODEC_PATH_DA2],
		 sprd_codec->fixed_sample_rate[CODEC_PATH_AD0],
		 sprd_codec->fixed_sample_rate[CODEC_PATH_AD1],
		 sprd_codec->fixed_sample_rate[CODEC_PATH_AD2]);

	return 0;
}

static int sprd_codec_ana_probe(struct platform_device *pdev)
{
	int ret = 0;
	u32 val;
	struct device_node *np = pdev->dev.of_node;
	struct regmap *adi_rgmp;
	struct sprd_headset_global_vars glb_vars;
	struct sprd_codec_priv *sprd_codec;

	sp_asoc_pr_info("%s in\n", __func__);
	if (!np) {
		pr_err("%s error, there must be a analog node\n", __func__);
		return -EPROBE_DEFER;
	}

	sprd_codec = platform_get_drvdata(pdev);
	if (!sprd_codec) {
		pr_err("%s error, sprd_codec_priv is NULL\n", __func__);
		return -ENOMEM;
	}

	/* Prepare for registers accessing. */
	adi_rgmp = dev_get_regmap(pdev->dev.parent, NULL);
	if (!adi_rgmp) {
		pr_err("%s error, spi device is not ready yet\n", __func__);
		return -EPROBE_DEFER;
	}
	ret = of_property_read_u32(np, "reg", &val);
	if (ret) {
		pr_err("%s error, no property of 'reg'\n", __func__);
		return -ENXIO;
	}
	pr_err("%s adi_rgmp %p, val 0x%x\n", __func__, adi_rgmp, val);
	arch_audio_codec_set_regmap(adi_rgmp);
	arch_audio_codec_set_reg_offset((unsigned long)val);
	/* Set global register accessing vars for headset. */
	glb_vars.regmap = adi_rgmp;
	glb_vars.codec_reg_offset = val;
	/* yintang: marked for compiling */
	sprd_headset_set_global_variables(&glb_vars);
	sp_asoc_pr_info("%s over\n", __func__);

	/* Parsing configurations varying as machine. */
	ret = sprd_codec_dt_parse_mach(pdev);
	if (ret)
		return ret;

	return 0;
}

static int sprd_aon_probe(struct platform_device *pdev,
					struct sprd_codec_priv *sprd_codec)
{
	struct device_node *np = pdev->dev.of_node;
	struct device_node *aon_np = NULL;
	struct platform_device *aon_pdev = NULL;
	int ret = 0;

	aon_np = of_parse_phandle(np, "aud-aon-regs", 0);
	if (!aon_np) {
		pr_err("%s Parse 'aud-aon-regs' failed\n", __func__);
		ret = -EINVAL;
	}
	aon_pdev = of_find_device_by_node(aon_np);
	if (unlikely(!aon_pdev)) {
		pr_err("%s this node has no pdev?\n", __func__);
		ret = -EPROBE_DEFER;
	}
	ret = sprd_codec_aon_probe(aon_pdev);
	if (ret < 0)
		pr_err("%s aon probe failed\n", __func__);

	return ret;
}

/* This @pdev is the one corresponding to analog part dt node. */
static int sprd_codec_probe(struct platform_device *pdev)
{
	struct sprd_codec_priv *sprd_codec;
	struct device_node *np = pdev->dev.of_node;
	u32 set_offset;
	u32 clr_offset;
	u32 lrdat_sel;
	struct regmap *pmu_apb_gpr, *regmap;
	unsigned int args[2];
	int ret;

	sp_asoc_pr_info("%s\n", __func__);

	if (!np) {
		pr_err("%s Only OF is supported yet\n", __func__);
		ret = -EINVAL;
		goto error;
	}

	sprd_codec = devm_kzalloc(&pdev->dev,
				  sizeof(struct sprd_codec_priv), GFP_KERNEL);
	if (sprd_codec == NULL) {
		ret = -ENOMEM;
		goto error;
	}

	platform_set_drvdata(pdev, sprd_codec);

	sprd_codec->aon_top_apb = syscon_regmap_lookup_by_phandle(np,
		"sprd,syscon-aon-apb");
	if (IS_ERR(sprd_codec->aon_top_apb)) {
		pr_err("%s get aon top apb syscon failed\n", __func__);
		sprd_codec->aon_top_apb = NULL;
		ret = -EPROBE_DEFER;
		goto error;
	}
	sp_asoc_pr_info("%s aon_top_apb ok\n", __func__);
	regmap = syscon_regmap_lookup_by_phandle_args(np, "clk26m_sinout_pmic_en",
		2, args);
	if (IS_ERR(regmap)) {
		pr_err("clk26m_sinout_pmic_en fail\n");
		ret = -EINVAL;
		goto error;
	} else {
		sprd_codec->clk26m_sinout_pmic_reg = args[0];
		sprd_codec->clk26m_sinout_pmic_mask = args[1];
		pr_info("clk26m_sinout_pmic reg 0x%x, mask 0x%x\n",
			args[0], args[1]);
	}
	ret = sprd_codec_clk26m_sinout(sprd_codec, true);
	if (ret)
		pr_err("%s set clk26m_sinout_pmic fail\n", __func__);

	/* Probe for analog part(in PMIC). */
	ret = sprd_codec_ana_probe(pdev);
	if (ret < 0) {
		pr_err("%s analog probe failed\n", __func__);
		goto clk26m_sinout;
	}
	pr_info("%s sprd_codec_ana_probe ok!\n", __func__);

	pmu_apb_gpr =
	    syscon_regmap_lookup_by_phandle(np, "sprd,syscon-pmu-apb");
	if (IS_ERR(pmu_apb_gpr)) {
		pr_err("%s Get the pmu apb syscon failed\n", __func__);
		pmu_apb_gpr = NULL;
		ret = -EPROBE_DEFER;
		goto clk26m_sinout;
	}

	sprd_codec->audcp_aon_apb =
		syscon_regmap_lookup_by_phandle(np, "sprd,syscon-agcp-apb");
	if (IS_ERR(sprd_codec->audcp_aon_apb)) {
		pr_err("%s error, get audcp aon apb syscon failed %ld\n",
			__func__, PTR_ERR(sprd_codec->audcp_aon_apb));
		return -EPROBE_DEFER;
	}

	sprd_codec->aon_apb_rf = syscon_regmap_lookup_by_phandle(
		np, "sprd,syscon-aon-apb");
	if (IS_ERR(sprd_codec->aon_apb_rf)) {
		pr_err("%s get aon apb rf syscon failed\n", __func__);
		sprd_codec->aon_apb_rf = NULL;
		return -EPROBE_DEFER;
	}
	sprd_codec->dvfs_apb = syscon_regmap_lookup_by_phandle(
		np, "sprd,syscon-dvfs-apb");
	if (IS_ERR(sprd_codec->dvfs_apb)) {
		pr_err("%s get the dvfs apb syscon failed\n", __func__);
		sprd_codec->dvfs_apb = NULL;
		return -EPROBE_DEFER;
	}

	mutex_init(&sprd_codec->dig_access_mutex);

	mutex_init(&sprd_codec->digital_enable_mutex);
	ret = of_property_read_u32(np, "set-offset", &set_offset);
	if (ret) {
		sp_asoc_pr_info("%s No set-offset attribute\n", __func__);
		set_offset = 0x100;
	}
	ret = of_property_read_u32(np, "clr-offset", &clr_offset);
	if (ret) {
		sp_asoc_pr_info("%s No clr-offset attribute\n", __func__);
		clr_offset = 0x200;
	}
	sp_asoc_pr_dbg("%s set_offset 0x%x, clr_offset 0x%x\n", __func__,
		       set_offset, clr_offset);
	set_agcp_ahb_offset(set_offset, clr_offset);

	ret = of_property_read_u32(np, "lrdat-sel", &lrdat_sel);
	if (ret) {
		sp_asoc_pr_info("%s Don't need lrdat-sel\n", __func__);
		lrdat_sel = 0x0;
	}
	sprd_codec->lrdat_sel = lrdat_sel;
	sprd_codec->spk_unmute_flag = false;

	ret = of_property_read_u32_array(np, "micbias-capmode",
		sprd_codec->micbias_cap_mode, MICBIAS_CAP_MODE_MAX);
	if (ret) {
		pr_warn("%s parsing 'micbias-capmode' failed\n",
				__func__);
		sprd_codec->micbias_cap_mode[MIC1_BIAS_CAP_MODE] = 1;
		sprd_codec->micbias_cap_mode[MIC2_BIAS_CAP_MODE] = 1;
		sprd_codec->micbias_cap_mode[MIC3_BIAS_CAP_MODE] = 1;
		sprd_codec->micbias_cap_mode[HMIC_BIAS_CAP_MODE] = 0;
	}

	ret = of_property_read_u32_array(np, "micpath-capmode",
		sprd_codec->micpath_cap_mode, MICPATH_CAP_MODE_MAX);
	if (ret) {
		pr_warn("%s parsing 'micpath-capmode' failed\n",
				__func__);
		sprd_codec->micpath_cap_mode[MIC1_PATH_CAP_MODE] = 0;
		sprd_codec->micpath_cap_mode[MIC2_PATH_CAP_MODE] = 0;
		sprd_codec->micpath_cap_mode[MIC3_PATH_CAP_MODE] = 0;
	}

	arch_audio_set_pmu_apb_gpr(pmu_apb_gpr);
	of_node_put(np);
	ret = sprd_aon_probe(pdev, sprd_codec);
	if (ret < 0) {
		pr_err("%s aon probe failed\n", __func__);
		goto clk26m_sinout;
	}

	sprd_codec->ana_chip_id  = sci_get_ana_chip_id();
	sprd_codec->ana_chip_ver_id = sci_get_ana_chip_ver();
	pr_info("ana_chip_id 0x%x, ver_id %x\n", sprd_codec->ana_chip_id,
		sprd_codec->ana_chip_ver_id);

	ret = snd_soc_register_component(&pdev->dev,
				     &soc_codec_dev_sprd_codec,
				     sprd_codec_dai,
				     ARRAY_SIZE(sprd_codec_dai));
	if (ret != 0) {
		pr_err("Failed to register CODEC %d\n", ret);
		goto clk26m_sinout;
	}

	sprd_codec_inter_pa_init(sprd_codec);
	sprd_codec_power_regulator_init(sprd_codec, &pdev->dev);

	cp_short_check(sprd_codec);
	sprd_codec_init_fgu(sprd_codec);

	ret = sprd_codec_read_efuse(pdev, "neg_cp_efuse",
				    &sprd_codec->neg_cp_efuse);
	if (ret)
		sprd_codec->neg_cp_efuse = 0xe1;
	ret = sprd_codec_read_efuse(pdev, "fgu_4p2_efuse",
				    &sprd_codec->fgu_4p2_efuse);
	if (ret)
		sprd_codec->fgu_4p2_efuse = 0;

	ret = sprd_codec_read_efuse(pdev, "aud_bg_cali_efuse",
				    &sprd_codec->aud_bg_cali_efuse);

	sp_asoc_pr_info("%s neg_cp_efuse 0x%x, fgu_4p2_efuse 0x%x, aud_bg_cali_efuse 0x%x\n",
		__func__, sprd_codec->neg_cp_efuse, sprd_codec->fgu_4p2_efuse,
		sprd_codec->aud_bg_cali_efuse);

	ret = sprd_codec_clk26m_sinout(sprd_codec, false);
	if (ret)
		pr_err("%s clean clk26m_sinout_pmic fail\n", __func__);

	pm_runtime_set_active(&pdev->dev);
	pm_runtime_enable(&pdev->dev);

	pr_info("%s end\n", __func__);

	return 0;

clk26m_sinout:
	/* disable clk26m_sinout if enabled when exit */
	if (sprd_codec_clk26m_sinout(sprd_codec, false))
		pr_err("%s clean clk26m_sinout_pmic fail\n", __func__);
error:
	pr_err("%s fail %d\n", __func__, ret);
	return ret;
}

static int sprd_codec_remove(struct platform_device *pdev)
{
	struct sprd_codec_priv *sprd_codec = platform_get_drvdata(pdev);

	sprd_codec_power_regulator_exit(sprd_codec);
	snd_soc_unregister_component(&pdev->dev);
	return 0;
}

#ifdef CONFIG_OF
static const struct of_device_id codec_of_match[] = {
	{.compatible = "unisoc,ump9650-audio-codec",},
	{},
};

MODULE_DEVICE_TABLE(of, codec_of_match);
#endif

struct platform_driver sprd_codec_ump9650_codec_driver = {
	.driver = {
		.name = "sprd-codec-ump9650",
		.owner = THIS_MODULE,
		.of_match_table = codec_of_match,
	},
	.probe = sprd_codec_probe,
	.remove = sprd_codec_remove,
};

MODULE_DESCRIPTION("SPRD-CODEC ALSA SoC codec driver");
MODULE_AUTHOR("SPRD");
MODULE_LICENSE("GPL");
MODULE_ALIAS("codec:sprd-codec");
