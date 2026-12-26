/*
 * Unisoc audio codec driver
 *
 * SPDX-FileCopyrightText: 2023 Unisoc (Shanghai) Technologies Co., Ltd
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */

#ifndef __AUDIO_CODEC_H
#define __AUDIO_CODEC_H
/* dummy codec */
extern struct platform_driver sprd_dummy_driver;
/* dp codec*/
extern struct platform_driver sprd_dp_codec_driver;
/* sc2721 */
extern struct platform_driver sprd_codec_sc2721_codec_driver;
extern struct platform_driver sprd_codec_sc2721_power_driver;
int sprd_codec_sc2721_power_add_devices(void);
/* sc2730 */
extern struct platform_driver sprd_codec_sc2730_codec_driver;
extern struct platform_driver sprd_codec_sc2730_power_driver;
int sprd_codec_sc2730_power_add_devices(void);
/* ump9620 */
extern struct platform_driver sprd_codec_ump9620_codec_driver;
extern struct platform_driver sprd_codec_ump9620_power_driver;
int sprd_codec_ump9620_power_add_devices(void);
/* ump9650 */
extern struct platform_driver sprd_codec_ump9650_codec_driver;
extern struct platform_driver sprd_codec_ump9650_power_driver;
int sprd_codec_ump9650_power_add_devices(void);
/* ump9360 */
extern struct platform_driver sprd_codec_ump9360_codec_driver;
extern struct platform_driver sprd_codec_ump9360_power_driver;
int sprd_codec_ump9360_power_add_devices(void);
/* ucp1301 */
int ucp1301_init(void);
void ucp1301_exit(void);
/* pdm */
extern struct platform_driver pdm_driver;
#endif