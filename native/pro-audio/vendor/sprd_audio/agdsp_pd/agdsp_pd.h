/*
 * Unisoc AGDSP power domain driver
 *
 * SPDX-FileCopyrightText: 2019 Unisoc (Shanghai) Technologies Co., Ltd
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */

#ifndef __SPRD_AGDSP_PD_H__
#define __SPRD_AGDSP_PD_H__
#include <linux/types.h>
#include <linux/mailbox_client.h>

int agdsp_can_access(void);
void agdsp_set_mboxchan(struct mbox_chan *mboxchan);
void agdsp_get_smem_addr(phys_addr_t *agdsp_access_en_phys);

typedef void send_timestamp_to_dsp_t(void *data);
void agdsp_register_send_timestamp_to_dsp(send_timestamp_to_dsp_t *func, void *data);

#endif
