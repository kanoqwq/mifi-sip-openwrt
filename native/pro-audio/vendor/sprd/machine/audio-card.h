/*
 * Unisoc audio card driver
 *
 * SPDX-FileCopyrightText: 2023 Unisoc (Shanghai) Technologies Co., Ltd
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */

#ifndef __AUDIO_CARD_H
#define __AUDIO_CARD_H
#include <sound/soc.h>
#include <linux/of.h>
#include "sprd-i2s.h"
#include "sprd-tdm.h"

extern struct platform_driver sprd_asoc_card_driver;
extern struct platform_driver sprd_asoc_i2s_driver;
extern struct platform_driver sprd_asoc_tdm_driver;

struct sprd_i2s_card_func {
	void (*i2s_debug_read)(struct snd_info_entry *entry,
		    struct snd_info_buffer *buffer);
	void (*i2s_debug_write)(struct snd_info_entry *entry,
		    struct snd_info_buffer *buffer);
	void (*i2s_register_proc_read)(struct snd_info_entry *entry,
		    struct snd_info_buffer *buffer);
	int (*i2s_config_get)(struct snd_kcontrol *kcontrol,
		   struct snd_ctl_elem_value *ucontrol);
	int (*i2s_config_set)(struct snd_kcontrol *kcontrol,
		   struct snd_ctl_elem_value *ucontrol);
};
void sprd_i2s_card_register_func(struct sprd_i2s_card_func *i2s_func);

struct sprd_tdm_card_func {
	int (*tdm_config_get)(struct snd_kcontrol *kcontrol,
		   struct snd_ctl_elem_value *ucontrol);
	int (*tdm_config_set)(struct snd_kcontrol *kcontrol,
		   struct snd_ctl_elem_value *ucontrol);
};
void sprd_tdm_card_register_func(struct sprd_tdm_card_func *tdm_func);

#endif