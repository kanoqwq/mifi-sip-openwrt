/*
 * Unisoc audio dai driver
 *
 * SPDX-FileCopyrightText: 2023 Unisoc (Shanghai) Technologies Co., Ltd
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */

#ifndef __AUDIO_DAI_H
#define __AUDIO_DAI_H
/* i2s */
extern struct platform_driver i2s_dai_driver;
/* dp dai */
extern struct platform_driver sprd_dp_dai_driver;
/* tdm */
extern struct platform_driver tdm_driver;
/* vaudio */
extern struct platform_driver sprd_vaudio_driver;
/* vbc v3 */
extern struct platform_driver vbc_r1p0v3_driver;
/* vbc v4 */
extern struct platform_driver sprd_fe_dai_driver;
extern struct platform_driver vbc_v4_driver;
/* lark */
extern struct platform_driver sprd_fe_dai_lark_driver;
extern struct platform_driver sprd_be_dai_lark_driver;
#endif