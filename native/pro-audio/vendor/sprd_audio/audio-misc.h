/*
 * Unisoc audio misc device driver
 *
 * SPDX-FileCopyrightText: 2023 Unisoc (Shanghai) Technologies Co., Ltd
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */

#ifndef __AUDIO_MISC_H
#define __AUDIO_MISC_H

extern struct platform_driver agdsp_pd_driver;
extern struct platform_driver apipe_driver;
extern struct platform_driver sprd_audcp_boot_driver;
extern struct platform_driver audio_mem_driver;
extern struct platform_driver audio_sipc_driver;
extern struct platform_driver hfifo_ap_driver;
extern struct platform_driver mcdt_r2p0_driver;
extern struct platform_driver mcdt_r1p0_driver;
extern struct platform_driver mcdt_lark_r1p0_driver;
extern struct platform_driver audio_pipe_driver;
extern struct platform_driver audio_dsp_dump_driver;
extern struct platform_driver audio_module_kctrl_driver;
extern struct platform_driver voice_trigger_irq_driver;
extern struct platform_driver audio_volt_sensor_driver;

int audio_dsp_dump_creat_class(void);
void audio_dsp_dump_destory_class(void);
int usb_offload_init(void);
void usb_offload_exit(void);
#endif