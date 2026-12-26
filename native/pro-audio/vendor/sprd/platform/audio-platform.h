/*
 * Unisoc audio platform driver
 *
 * SPDX-FileCopyrightText: 2023 Unisoc (Shanghai) Technologies Co., Ltd
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */

#ifndef __AUDIO_PLATFORM_H
#define __AUDIO_PLATFORM_H

extern struct platform_driver sprd_platform_compr_driver;
extern struct platform_driver sprd_platform_2stage_driver;
extern struct platform_driver sprd_platfrom_pcm_driver;
extern struct platform_driver sprd_pcm_routing_driver;
extern struct platform_driver sprd_deepbuffer_pcm_driver;
extern struct platform_driver sprd_pcm_routing_lark_driver;
extern struct platform_driver sprd_platfrom_pcm_lark_normal_driver;
#endif