/* SPDX-License-Identifier: GPL-2.0-only*/
/*
 * audio/sprd/dai/lark/
 *
 * Front end cpu dai of sprd audio driver
 *
 * SPDX-FileCopyrightText: 2018 Unisoc (Shanghai) Technologies Co., Ltd
 *
 */

#ifndef __SPRD_FE_DAI_LARK_H
#define __SPRD_FE_DAI_LARK_H

#define FE_CMD_TIMEOUT			2000
#define FE_CMD_STARTUP			0x00000001
#define FE_CMD_SHUTDOWN			0x00000002
#define FE_CMD_HW_PARAMS		0x00000004
#define FE_CMD_HW_FREE			0x00000008
#define FE_CMD_TRIGGER			0x00000010

enum data_stream_type {
	data_stream_mcdt,
	data_stream_alsa,
	data_stream_sblock,
};

enum {
	AUIDO_PCM_16_BIT,
	AUIDO_PCM_24_BIT,
	AUIDO_PCM_24_BIT_3LE,
	AUIDO_PCM_32_BIT,
};

struct sprd_fe_dai_t {
	uint8_t channel;
	uint8_t is_openned;
};

struct fe_stream_info_t {
	int id;
	int stream;
	u32 channel_id;
	u32 data_type;
};

struct fe_pcm_info_t {
	u16 channel;
	u16 format;
	u32 samplerate;
	u16 period_size;
	u16 period_count;
};

struct fe_hw_param_t {
	struct fe_stream_info_t stream_info;
	struct fe_pcm_info_t pcm_info;
};

struct vts_startup_info {
	struct fe_stream_info_t stream_info;
	u32 vts_mic_type;
	u32 proc_in_channels;
	u32 proc_out_channels;
};

/* mcdt channel 0 1 2 has been used by modem */
/* mcdt channel 4 5 used by adsp */

/* FE_DAI_ID_CAPTURE_DSP: use MCDT_CHAN4 capture path */
#define MCDT_CHAN_DSP_CAP MCDT_CHAN4
#define MCDT_FULL_WMK_DSP_CAP 240
#define MCDT_DSPCAP_FRAGMENT 240
#define MCDT_DSPCAP_FRAGMENT_SINGLE_CHAN 120
/* FE_DAI_ID_FAST_P: use MCDT_CHAN4 playback path */
#define MCDT_CHAN_FAST_PLAY MCDT_CHAN4
#define MCDT_EMPTY_WMK_FAST_PLAY 240
#define MCDT_FAST_PLAY_FRAGMENT 240

#endif
