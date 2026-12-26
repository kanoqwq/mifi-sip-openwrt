/*
 * audio/sprd/dai/sprd-dmaengine-pcm.h
 *
 * SpreadTrum DMA for the pcm stream.
 *
 * SPDX-FileCopyrightText: 2015 Spreadtrum Communications (Shanghai) Co., Ltd
 * SPDX-FileCopyrightText: 2016 Unisoc (Shanghai) Technologies Co., Ltd
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */
#ifndef __SPRD_DMA_ENGINE_PCM_H
#define __SPRD_DMA_ENGINE_PCM_H

#include <linux/dmaengine.h>
#include <linux/dma/sprd-dma.h>
#include "sprd_audio_dma.h"
#include "sprd-i2s.h"
#include "sprd-tdm.h"

#define VBC_FIFO_FRAME_NUM		(80)

#define VBC_BUFFER_BYTES_MAX		(64 * 1024)

#define I2S_BUFFER_BYTES_MAX	(64 * 1024)

#define AUDIO_BUFFER_BYTES_MAX	(VBC_BUFFER_BYTES_MAX + I2S_BUFFER_BYTES_MAX)

#define SPRD_DMAENGINE_PCM_DRV_NAME "sprd-pcm-dma"

struct sprd_pcm_dma_params {
	char *name;		/* stream identifier */
	int channels[2];	/* channel id */
	int irq_type;		/* dma interrupt type */
	struct sprd_dma_cfg desc;	/* dma description struct */
	u32 dev_paddr[2];	/* device physical address for DMA */
	u32 use_mcdt; /* @@1 use mcdt, @@0 not use mcdt */
	char *used_dma_channel_name[2];

	/* Due to the IP design of HFIFO_AP, DMA must use 32bit datawidth.
	 * For HFIFO_AP, the current DMA used is: 
	 * 1. Offset between each DMA channel is 0
	 * 2. DMA datawidth and src_step are both 32bit
	 * Assuming that the audio format is S16_LE and 2 channels, the DMA channel[0]
	 * and channel[1] will transport 32bit from the same DDR address to HFIFO_AP
	 * tx0 and tx1. At the same time, HFIFO_AP tx0 intercepts the low 16bit of 32bit
	 * to obtain the left channel and HFIFO_AP tx1 gets high 16bit to obtain the
	 * right channel. */
	u32 use_normal;
};

enum{
	DMA_TYPE_INVAL = -1,
	DMA_TYPE_AGCP,
	DMA_TYPE_MAX
};

struct audio_pm_dma {
	int no_pm_cnt;
	struct sprd_runtime_data *normal_rtd;
	struct notifier_block pm_nb;
	/* protect rtd->dma_chn */
	spinlock_t pm_splk_dma_prot;
	/* protect rtd->dma_chn */
	struct mutex pm_mtx_dma_prot;
	/* protect no_pm_cnt */
	struct mutex pm_mtx_cnt;
};
extern void sprd_dma_engine_register_tdm_func(struct tdm_config *(*func)(struct snd_soc_dai *));
extern void sprd_dma_engine_register_i2s_func(struct i2s_config *(*func)(struct snd_soc_dai *));
#endif /* __SPRD_DMA_ENGINE_PCM_H */
