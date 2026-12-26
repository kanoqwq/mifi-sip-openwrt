// SPDX-License-Identifier: GPL-2.0-only
/*
 * Unisoc audio sound card board controls
 *
 * Copyright (C) 2024 Unisoc, Inc.
 */

#include "sprd-asoc-debug.h"
#define pr_fmt(fmt) pr_sprd_fmt("BOARD")""fmt

#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include "sprd-asoc-card-utils.h"
#include "sprd-asoc-common.h"
#include "sprd_card.h"

#define FUN_REG(f) ((unsigned short)(-(f+1)))

#define SWITCH_FUN_ON	1
#define SWITCH_FUN_OFF	0

#define BOARD_CODEC_FUNC(xname, xreg) \
	SOC_SINGLE_EXT(xname, FUN_REG(xreg), \
		0, 1, 0, board_func_get, board_func_set)

#define BOARD_CODEC_MUTE(xname, xreg) \
	SOC_SINGLE_EXT(xname, FUN_REG(xreg), \
		0, 1, 0, board_mute_get, board_mute_set)

#define SAFE_CALL(func, id, on, data) (func ? func(id, on, data) : HOOK_NONE)

#define BOARD_EXT_SPK "Ext Spk"
#define BOARD_EXT_SPK1 "Ext Spk1"
#define BOARD_EXT_EAR "Ext Ear"
#define BOARD_HEADPHONE_JACK "HeadPhone Jack"
#define BOARD_LINE_JACK "Line Jack"
#define BOARD_MIC_JACK "Mic Jack"
#define BOARD_AUX_MIC_JACK "Aux Mic Jack"
#define BOARD_AUX_MIC2_JACK "Aux Mic2 Jack"
#define BOARD_HP_MIC_JACK "HP Mic Jack"
#define BOARD_DMIC_JACK "DMic Jack"
#define BOARD_DMIC1_JACK "DMic1 Jack"
#define BOARD_DIG_FM_JACK "Dig FM Jack"

struct board_mute {
	int need_mute;
	int is_on;
};

static struct board_priv {
	int func_switch[BOARD_FUNC_MAX];
	struct board_mute m[BOARD_FUNC_MUTE_MAX];
	int pa_type[BOARD_FUNC_MUTE_MAX];
} board;

static const char *func_name[BOARD_FUNC_MAX] = {
	BOARD_EXT_SPK,
	BOARD_EXT_SPK1,
	BOARD_EXT_EAR,
	BOARD_HEADPHONE_JACK,
	BOARD_LINE_JACK,
	BOARD_MIC_JACK,
	BOARD_AUX_MIC_JACK,
	BOARD_AUX_MIC2_JACK,
	BOARD_HP_MIC_JACK,
	BOARD_DMIC_JACK,
	BOARD_DMIC1_JACK,
	BOARD_DIG_FM_JACK,
};

/* hooks */
static sprd_asoc_hook_func_t ext_hook_funcs[BOARD_FUNC_MAX];
static void *ext_hook_private_data[BOARD_FUNC_MAX];

/* controls */
static const struct snd_kcontrol_new *ext_controls[BOARD_FUNC_MAX];
static int num_ext_controls[BOARD_FUNC_MAX];
static void *ext_controls_private_data[BOARD_FUNC_MAX];

/* add control callbacks */
static sprd_asoc_add_card_control_callback_t add_card_control_callbacks[BOARD_FUNC_MAX];
static sprd_asoc_add_codec_control_callback_t add_codec_control_callbacks[BOARD_FUNC_MAX];

int sprd_asoc_ext_hook_register(int ctrl_type,
		sprd_asoc_hook_func_t hook, void *data)
{
	if (ctrl_type < 0 || ctrl_type >= BOARD_FUNC_MAX) {
		pr_err("%s: ctrl_type (%d) is invalid.\n", __func__, ctrl_type);
		return -EINVAL;
	}
	ext_hook_funcs[ctrl_type] = hook;
	ext_hook_private_data[ctrl_type] = data;
	pr_info("%s: ctrl_type = %d, hook = %p ok\n", __func__, ctrl_type, hook);

	return 0;
}
EXPORT_SYMBOL(sprd_asoc_ext_hook_register);

int sprd_asoc_ext_hook_unregister(int ctrl_type, sprd_asoc_hook_func_t hook)
{
	if (ctrl_type < 0 || ctrl_type >= BOARD_FUNC_MAX) {
		pr_err("%s: ctrl_type (%d) is invalid.\n", __func__, ctrl_type);
		return -EINVAL;
	}
	if (ext_hook_funcs[ctrl_type] == hook) {
		ext_hook_funcs[ctrl_type] = NULL;
		ext_hook_private_data[ctrl_type] = NULL;
	} else {
		pr_err("ERR: Maybe Unregister other's Hook?\n");
	}

	return 0;
}
EXPORT_SYMBOL(sprd_asoc_ext_hook_unregister);

int sprd_asoc_add_ext_controls(int ctrl_type, const struct snd_kcontrol_new *controls,
		int num_controls, void *data)
{
	if (ctrl_type < 0 || ctrl_type >= BOARD_FUNC_MAX) {
		pr_err("%s: ctrl_type (%d) is invalid.\n", __func__, ctrl_type);
		return -EINVAL;
	}
	ext_controls[ctrl_type] = controls;
	num_ext_controls[ctrl_type] = num_controls;
	ext_controls_private_data[ctrl_type] = data;
	pr_info("%s: ctrl_type = %d, control_num = %d\n",
		__func__, ctrl_type, num_controls);

	return 0;
}
EXPORT_SYMBOL(sprd_asoc_add_ext_controls);

int sprd_asoc_add_card_controls_callback_register(int ctrl_type,
		sprd_asoc_add_card_control_callback_t callback)
{
	if (ctrl_type < 0 || ctrl_type >= BOARD_FUNC_MAX) {
		pr_err("%s: ctrl_type (%d) is invalid.\n", __func__, ctrl_type);
		return -EINVAL;
	}
	add_card_control_callbacks[ctrl_type] = callback;
	pr_info("%s: ctrl_type = %d, callback = %p ok\n", __func__, ctrl_type, callback);

	return 0;
}
EXPORT_SYMBOL(sprd_asoc_add_card_controls_callback_register);

int sprd_asoc_add_codec_controls_callback_register(int ctrl_type,
		sprd_asoc_add_codec_control_callback_t callback)
{
	if (ctrl_type < 0 || ctrl_type >= BOARD_FUNC_MAX) {
		pr_err("%s: ctrl_type (%d) is invalid.\n", __func__, ctrl_type);
		return -EINVAL;
	}
	add_codec_control_callbacks[ctrl_type] = callback;
	pr_info("%s: ctrl_type = %d, callback = %p ok\n", __func__, ctrl_type, callback);

	return 0;
}
EXPORT_SYMBOL(sprd_asoc_add_codec_controls_callback_register);

static int board_add_ext_controls(struct snd_card *card,
	const struct snd_kcontrol_new *controls, int num_controls, void *data)
{
	int i, err;

	for (i = 0; i < num_controls; i++) {
		err = snd_ctl_add(card, snd_ctl_new1(controls + i, data));
		if (err < 0) {
			pr_err("%s: failed to add control (%s), err = (%d)\n",
				__func__, ((struct snd_kcontrol_new *)controls + i)->name, err);
			return err;
		}
	}
	return 0;
}

static struct snd_soc_component *board_get_codec_from_card(struct snd_soc_card *card)
{
	struct snd_soc_pcm_runtime *rtd;
	struct snd_soc_dai *codec_dai;

	if (!card)
		return NULL;

	for_each_card_rtds(card, rtd) {
		codec_dai = snd_soc_rtd_to_codec(rtd, 0);
		if (codec_dai && codec_dai->component->card) {
			pr_info("%s: find codec dai: %s(%d) using dai-link: %s\n",
				__func__, codec_dai->name, codec_dai->id,
				rtd->dai_link->stream_name);
			return codec_dai->component;
		}
	}

	pr_info("%s: can not find codec!\n", __func__);

	return NULL;
}

static int board_ext_hook(int func_id, int on)
{
	int ret = HOOK_NONE;

	if (func_id < 0 || func_id >= BOARD_FUNC_MAX) {
		pr_err("%s func id(%d) is invalid.\n", __func__, func_id);
		return -EINVAL;
	}

	sp_asoc_pr_dbg("function id(%d), on=%d\n", func_id, on);
	ret = SAFE_CALL(ext_hook_funcs[func_id], func_id, on,
		ext_hook_private_data[func_id]);

	return ret;
}

static void board_ext_pin_control(struct snd_soc_dapm_context *dapm,
				  int s, int e, bool mute_flag)
{
	int i;

	if (s < 0 || s >= BOARD_FUNC_MAX) {
		pr_err("%s start func id(%d) is invalid.\n", __func__, s);
		return;
	}
	if (e < 0 || e > BOARD_FUNC_MAX) {
		pr_err("%s end func id(%d) is invalid.\n", __func__, e);
		return;
	}

	for (i = s; i < e; i++) {
		if (board.func_switch[i] == SWITCH_FUN_ON &&
			(i >= BOARD_FUNC_MUTE_MAX ||
			(i < BOARD_FUNC_MUTE_MAX && !board.m[i].need_mute)))
			snd_soc_dapm_enable_pin(dapm, func_name[i]);
		else
			snd_soc_dapm_disable_pin(dapm, func_name[i]);
	}

	/* signal a DAPM event */
	snd_soc_dapm_sync(dapm);

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_UMP9650) || IS_ENABLED(CONFIG_UNISOC_AUDIO_CODEC_UMP9360)
	int hp_unmute = 0;

	for (i = s; i < e; i++) {
		if (i == BOARD_FUNC_HP_MIC && !board.m[i].need_mute) {
			hp_unmute = 1;
			break;
		}
	}

	if (mute_flag && hp_unmute)
		msleep(90);
#endif
	sp_asoc_pr_info("%s DAPM sync, mute_flag=%d\n", func_name[s], mute_flag);
}

/* For devices with mute function. */
static void board_ext_enable(struct snd_soc_card *card, int enable, int func_id)
{
	int ret;

	if (func_id >= BOARD_FUNC_MUTE_MAX || func_id < 0) {
		pr_err("%s func id(%d) is invalid!\n", __func__, func_id);
		return;
	}

	if (enable && board.m[func_id].need_mute)
		enable = 0;

	pr_debug("%s func_id %d enable %d\n",
		 __func__, func_id, enable);
	ret = board_ext_hook(func_id, enable);
	if (ret < 0) {
		pr_err("ERR:Call external earpiece control failed %d!\n", ret);
		return;
	}
}

static int board_headphone_event(struct snd_soc_dapm_widget *w,
				 struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("Headphone Switch %s\n", STR_ON_OFF(on));
	board_ext_enable(w->dapm->card, on, BOARD_FUNC_HP);

	return 0;
}

static int board_earpiece_event(struct snd_soc_dapm_widget *w,
				struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("Earpiece Switch %s\n", STR_ON_OFF(on));
	board.m[BOARD_FUNC_EAR].is_on = on;
	board_ext_enable(w->dapm->card, on, BOARD_FUNC_EAR);

	return 0;
}

static int board_speaker_event(struct snd_soc_dapm_widget *w,
			       struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("Speaker Switch %s\n", STR_ON_OFF(on));
	board.m[BOARD_FUNC_SPK].is_on = on;
	board_ext_enable(w->dapm->card, on, BOARD_FUNC_SPK);

	return 0;
}

static int board_speaker1_event(struct snd_soc_dapm_widget *w,
				struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("Speaker2 Switch %s\n", STR_ON_OFF(on));
	board.m[BOARD_FUNC_SPK1].is_on = on;
	board_ext_enable(w->dapm->card, on, BOARD_FUNC_SPK1);

	return 0;
}

static int board_main_mic_event(struct snd_soc_dapm_widget *w,
				struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("Main MIC Switch %s\n", STR_ON_OFF(on));
	board_ext_enable(w->dapm->card, on, BOARD_FUNC_MIC);

	return 0;
}

static int board_sub_mic_event(struct snd_soc_dapm_widget *w,
			       struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("Sub MIC Switch %s\n", STR_ON_OFF(on));
	board_ext_enable(w->dapm->card, on, BOARD_FUNC_AUXMIC);

	return 0;
}

static int board_sub_mic2_event(struct snd_soc_dapm_widget *w,
				struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("Sub MIC2 Switch %s\n", STR_ON_OFF(on));
	board_ext_enable(w->dapm->card, on, BOARD_FUNC_AUXMIC2);

	return 0;
}

static int board_head_mic_event(struct snd_soc_dapm_widget *w,
				struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("Head MIC Switch %s\n", STR_ON_OFF(on));
	board_ext_enable(w->dapm->card, on, BOARD_FUNC_HP_MIC);

	return 0;
}

static int board_dig0_mic_event(struct snd_soc_dapm_widget *w,
				struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("Digtial0 MIC Switch %s\n", STR_ON_OFF(on));
	board_ext_hook(BOARD_FUNC_DMIC, on);

	return 0;
}

static int board_dig1_mic_event(struct snd_soc_dapm_widget *w,
				struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("Digtial1 MIC Switch %s\n", STR_ON_OFF(on));
	board_ext_hook(BOARD_FUNC_DMIC1, on);

	return 0;
}

static int board_line_in_event(struct snd_soc_dapm_widget *w,
			       struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("LINE IN Switch %s\n", STR_ON_OFF(on));
	board_ext_hook(BOARD_FUNC_LINE, on);

	return 0;
}

static int board_dig_fm_event(struct snd_soc_dapm_widget *w,
			      struct snd_kcontrol *k, int event)
{
	int on = !!SND_SOC_DAPM_EVENT_ON(event);

	sp_asoc_pr_dbg("Digtial FM Switch %s\n", STR_ON_OFF(on));
	board_ext_hook(BOARD_FUNC_DFM, on);

	return 0;
}

static const struct snd_soc_dapm_widget _sprd_asoc_card_widgets[] = {
	SND_SOC_DAPM_MIC(BOARD_MIC_JACK, board_main_mic_event),
	SND_SOC_DAPM_MIC(BOARD_AUX_MIC_JACK, board_sub_mic_event),
	SND_SOC_DAPM_MIC(BOARD_AUX_MIC2_JACK, board_sub_mic2_event),
	SND_SOC_DAPM_MIC(BOARD_HP_MIC_JACK, board_head_mic_event),
	SND_SOC_DAPM_MIC(BOARD_DMIC_JACK, board_dig0_mic_event),
	SND_SOC_DAPM_MIC(BOARD_DMIC1_JACK, board_dig1_mic_event),
	/*digital fm input */
	SND_SOC_DAPM_LINE(BOARD_DIG_FM_JACK, board_dig_fm_event),

	SND_SOC_DAPM_SPK(BOARD_EXT_SPK, board_speaker_event),
	SND_SOC_DAPM_SPK(BOARD_EXT_SPK1, board_speaker1_event),
	SND_SOC_DAPM_SPK(BOARD_EXT_EAR, board_earpiece_event),
	SND_SOC_DAPM_LINE(BOARD_LINE_JACK, board_line_in_event),
	SND_SOC_DAPM_HP(BOARD_HEADPHONE_JACK, board_headphone_event),
};

struct sprd_array_size sprd_asoc_card_widgets = {
	.ptr = _sprd_asoc_card_widgets,
	.size = ARRAY_SIZE(_sprd_asoc_card_widgets),
};
EXPORT_SYMBOL(sprd_asoc_card_widgets);

static int board_func_get(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
	    (struct soc_mixer_control *)kcontrol->private_value;
	int id = FUN_REG(mc->reg);

	ucontrol->value.integer.value[0] = board.func_switch[id];

	return 0;
}

static int board_func_set(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
	    (struct soc_mixer_control *)kcontrol->private_value;
	struct snd_soc_card *card = snd_kcontrol_chip(kcontrol);
	int id = FUN_REG(mc->reg);

	sp_asoc_pr_info("%s Switch %s\n", func_name[id],
			STR_ON_OFF(ucontrol->value.integer.value[0]));

	if (board.func_switch[id] == ucontrol->value.integer.value[0])
		return 0;

	board.func_switch[id] = ucontrol->value.integer.value[0];
	board_ext_pin_control(&card->dapm, id, id + 1, 0);

	return 1;
}

static int board_mute_get(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
	    (struct soc_mixer_control *)kcontrol->private_value;
	int id = FUN_REG(mc->reg);

	ucontrol->value.integer.value[0] = board.m[id].need_mute;

	return 0;
}

static int board_mute_set(struct snd_kcontrol *kcontrol,
			  struct snd_ctl_elem_value *ucontrol)
{
	struct soc_mixer_control *mc =
	    (struct soc_mixer_control *)kcontrol->private_value;
	struct snd_soc_card *card = snd_kcontrol_chip(kcontrol);
	int id = FUN_REG(mc->reg);

	sp_asoc_pr_info("%s Switch %s\n", func_name[id],
			ucontrol->value.integer.value[0] ? "Mute" : "Unmute");

	if (board.m[id].need_mute == ucontrol->value.integer.value[0])
		return 0;

	board.m[id].need_mute = ucontrol->value.integer.value[0];
	board_ext_pin_control(&card->dapm, id, id + 1, 1);

	return 1;
}

static const struct snd_kcontrol_new _sprd_asoc_card_controls[] = {
	BOARD_CODEC_FUNC("Speaker Function", BOARD_FUNC_SPK),
	BOARD_CODEC_FUNC("Speaker1 Function", BOARD_FUNC_SPK1),
	BOARD_CODEC_FUNC("Earpiece Function", BOARD_FUNC_EAR),
	BOARD_CODEC_FUNC("HeadPhone Function", BOARD_FUNC_HP),
	BOARD_CODEC_FUNC("Line Function", BOARD_FUNC_LINE),
	BOARD_CODEC_FUNC("Mic Function", BOARD_FUNC_MIC),
	BOARD_CODEC_FUNC("Aux Mic Function", BOARD_FUNC_AUXMIC),
	BOARD_CODEC_FUNC("Aux Mic2 Function", BOARD_FUNC_AUXMIC2),
	BOARD_CODEC_FUNC("HP Mic Function", BOARD_FUNC_HP_MIC),
	BOARD_CODEC_FUNC("DMic Function", BOARD_FUNC_DMIC),
	BOARD_CODEC_FUNC("DMic1 Function", BOARD_FUNC_DMIC1),
	BOARD_CODEC_FUNC("Digital FM Function", BOARD_FUNC_DFM),

	BOARD_CODEC_MUTE("Speaker Mute", BOARD_FUNC_SPK),
	BOARD_CODEC_MUTE("Speaker2 Mute", BOARD_FUNC_SPK1),
	BOARD_CODEC_MUTE("HeadPhone Mute", BOARD_FUNC_HP),
	BOARD_CODEC_MUTE("Earpiece Mute", BOARD_FUNC_EAR),
	BOARD_CODEC_MUTE("Mic Mute", BOARD_FUNC_MIC),
	BOARD_CODEC_MUTE("Aux Mic Mute", BOARD_FUNC_AUXMIC),
	BOARD_CODEC_MUTE("Aux Mic2 Mute", BOARD_FUNC_AUXMIC2),
	BOARD_CODEC_MUTE("HP Mic Mute", BOARD_FUNC_HP_MIC),
};

struct sprd_array_size sprd_asoc_card_controls = {
	.ptr = _sprd_asoc_card_controls,
	.size = ARRAY_SIZE(_sprd_asoc_card_controls),
};
EXPORT_SYMBOL(sprd_asoc_card_controls);

static void board_hook_init(void)
{
	int id;

	for (id = BOARD_FUNC_SPK; id < BOARD_FUNC_MUTE_MAX; id++)
		board_ext_hook(id, 0);
}

int sprd_asoc_board_controls_probe(void)
{
	board_hook_init();

	return 0;
}
EXPORT_SYMBOL(sprd_asoc_board_controls_probe);

int sprd_asoc_board_controls_late_probe(struct snd_soc_card *card)
{
	struct snd_soc_component *codec;
	int i;

	codec = board_get_codec_from_card(card);

	sprd_audio_debug_init(card->snd_card);

	board_ext_pin_control(&card->dapm, 0, BOARD_FUNC_MAX, 0);

	for (i = BOARD_FUNC_SPK; i < BOARD_FUNC_MAX; i++) {
		snd_soc_dapm_ignore_suspend(&card->dapm, func_name[i]);
		/* add ext pa controls */
		if (ext_controls[i] && num_ext_controls[i]) {
			pr_info("%s: add %d controls for %s\n",
				__func__, num_ext_controls[i], func_name[i]);
			board_add_ext_controls(card->snd_card, ext_controls[i],
				num_ext_controls[i], ext_controls_private_data[i]);
		}
		/* ext pa add card control callbacks */
		if (add_card_control_callbacks[i]) {
			pr_info("%s: callbacks to add card controls for %s\n",
				__func__, func_name[i]);
			add_card_control_callbacks[i](i, card);
		}
		/* ext pa add codec control callbacks */
		if (add_codec_control_callbacks[i] && codec) {
			pr_info("%s: callbacks to add codec controls for %s\n",
				__func__, func_name[i]);
			add_codec_control_callbacks[i](i, codec);
		}
	}

	return 0;
}
EXPORT_SYMBOL(sprd_asoc_board_controls_late_probe);

void sprd_asoc_board_controls_shutdown(struct platform_device *pdev)
{
	struct snd_soc_card *card = platform_get_drvdata(pdev);

	memset(&board.func_switch, 0, sizeof(board.func_switch));
	board_ext_pin_control(&card->dapm, 0, BOARD_FUNC_MAX, 0);
}
EXPORT_SYMBOL(sprd_asoc_board_controls_shutdown);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("ASoC SPRD sound card board controls");
