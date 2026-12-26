/*
 * audio/sprd/sprd-asoc-card-utils.h
 *
 * SPDX-FileCopyrightText: 2015 Spreadtrum Communications (Shanghai) Co., Ltd
 * SPDX-FileCopyrightText: 2016 Unisoc (Shanghai) Technologies Co., Ltd
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */

#ifndef __SPRD_ASOC_CARD_UTILS_H
#define __SPRD_ASOC_CARD_UTILS_H

#include <linux/kernel.h>
#include <linux/of.h>
#include <linux/types.h>
#include <sound/simple_card.h>
#include <sound/soc.h>
#include <uapi/sound/asound.h>

enum {
	/* hook function implemented, and execute normally */
	HOOK_OK = 0x1,
	/* hook function implemented, but not hook this parameter */
	HOOK_BPY = 0x2,
	/* not implement the hook functions */
	HOOK_NONE = HOOK_BPY,
};

enum ctrl_type {
	BOARD_FUNC_SPK = 0,
	BOARD_FUNC_SPK1,
	BOARD_FUNC_EAR,
	BOARD_FUNC_HP,
	BOARD_FUNC_LINE,
	BOARD_FUNC_MIC,
	BOARD_FUNC_AUXMIC,
	BOARD_FUNC_AUXMIC2,
	BOARD_FUNC_HP_MIC,
	BOARD_FUNC_MUTE_MAX,
	BOARD_FUNC_DMIC = BOARD_FUNC_MUTE_MAX,
	BOARD_FUNC_DMIC1,
	BOARD_FUNC_DFM,
	BOARD_FUNC_MAX
};

enum {
	SMARTAMP_BOOST_GPIO_ENABLE,
	SMARTAMP_BOOST_GPIO_MADE,
	SMARTAMP_BOOS_GPIO_MAX
};

typedef int (*sprd_asoc_hook_func_t)(int ctrl_type, int on, void *private_data);
typedef int (*sprd_asoc_add_card_control_callback_t)(int ctrl_type, struct snd_soc_card *card);
typedef int (*sprd_asoc_add_codec_control_callback_t)(int ctrl_type,
			struct snd_soc_component *codec);

struct smartamp_boost_data {
	unsigned int gpios[SMARTAMP_BOOS_GPIO_MAX];
	unsigned int boost_mode;
};

struct sprd_card_data {
	struct snd_soc_card snd_card;
	struct sprd_dai_props {
		struct asoc_simple_dai cpu_dai;
		struct asoc_simple_dai codec_dai;
		unsigned int mclk_fs;
	} *dai_props;
	int gpio_hp_det;
	int gpio_hp_det_invert;
	int gpio_mic_det;
	int gpio_mic_det_invert;
	unsigned int is_fm_open_src;	/* 0: not open src, 1 open src */
	unsigned int fm_hw_rate;
	/* for codec 2731 2721, not suppoert 44100 adc rate,
	 * so we should replace it.
	 */
	unsigned int codec_replace_adc_rate;
	struct smartamp_boost_data boost_data;
	struct snd_soc_dai_link dai_link[];	/* dynamically allocated */
};

struct asoc_sprd_ptr_num {
	union {
		struct snd_soc_ops *ops;
		struct snd_soc_compr_ops *compr_ops;

		int (**init) (struct snd_soc_pcm_runtime *);
		int (**be_hw_params_fixup) (struct snd_soc_pcm_runtime *rtd,
					    struct snd_pcm_hw_params *params);
		void *ptr;
	} p;
	size_t num;
};

int sprd_asoc_ext_hook_register(int ctrl_type, sprd_asoc_hook_func_t hook, void *data);
int sprd_asoc_ext_hook_unregister(int ctrl_type, sprd_asoc_hook_func_t hook);

/*
 * unisoc asoc machine driver provide three ways for ext pa to add controls,
 * you can choose one of them:
 *
 * 1. use sprd_asoc_add_ext_controls():
 *    unisoc asoc machine driver will add these controls when card probe fishied
 *        @ctrl_type:  ctrl_type, ref to "enum ctrl_type"
 *        @controls:  controls array pointer
 *        @num_controls:  the array size of controls
 *        @data:  private_data for these controls,
 *                ext pa driver can use snd_kcontrol_chip(kcontrol) to get it
 *
 * 2. use sprd_asoc_add_card_controls_callback_register():
 *    1). use sprd_asoc_add_card_controls_callback_register function
 *        to register a callback to unisoc asoc machine driver
 *        the callback function definition is:
 *        int (*sprd_asoc_add_card_control_callback_t)(int ctrl_type, struct snd_soc_card *card);
 *    2). unisoc asoc machine driver will call this callback when card probe finished
 *        and pass the snd_soc_card pointer to this callback
 *        thus ext pa driver can add controls using snd_soc_card pointer
 *        for example:
 *            snd_soc_add_card_controls(card, ext_pa_controls,
 *                        ARRAY_SIZE(ext_pa_controls));
 *
 * 3. use sprd_asoc_add_codec_controls_callback_register():
 *        similer with sprd_asoc_add_card_controls_callback_register;
 *        the differenc is that unisoc asoc machine driver will
 *        pass codec component pointer to this callback
 *        thus ext pa driver can add controls using codec component pointer
 *        for example:
 *            snd_soc_add_component_controls(codec, ext_pa_controls,
 *                        ARRAY_SIZE(ext_pa_controls));
 *
 */
int sprd_asoc_add_ext_controls(int ctrl_type, const struct snd_kcontrol_new *controls,
		int num_controls, void *data);
int sprd_asoc_add_card_controls_callback_register(int ctrl_type,
		sprd_asoc_add_card_control_callback_t callback);
int sprd_asoc_add_codec_controls_callback_register(int ctrl_type,
		sprd_asoc_add_codec_control_callback_t callback);

void asoc_sprd_card_set_ops(struct asoc_sprd_ptr_num *pn);
void asoc_sprd_card_set_compr_ops(struct asoc_sprd_ptr_num *pn);
void asoc_sprd_card_set_init(struct asoc_sprd_ptr_num *pn);
void asoc_sprd_card_set_bhpf(struct asoc_sprd_ptr_num *pn);
int asoc_sprd_register_card(struct device *dev, struct snd_soc_card *card);
int asoc_sprd_card_probe(struct platform_device *pdev,
			 struct snd_soc_card **card);
int asoc_sprd_card_remove(struct platform_device *pdev);

#endif /* __SPRD_ASOC_CARD_UTILS_H */
