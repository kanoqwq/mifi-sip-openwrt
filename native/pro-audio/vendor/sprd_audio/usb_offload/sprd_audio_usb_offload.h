/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Unisoc audio usb offload driver
 *
 * SPDX-FileCopyrightText: 2024 Unisoc (Shanghai) Technologies Co., Ltd
 *
 */

#ifndef __SPRD_AUDIO_USB_OFFLOAD_H
#define __SPRD_AUDIO_USB_OFFLOAD_H

#define BUS_INTERVAL_FULL_SPEED 1000 /* in us */
#define BUS_INTERVAL_HIGHSPEED_AND_ABOVE 125 /* in us */

/* The value is same as (fp->ep_attr & USB_ENDPOINT_SYNCTYPE >> 2) */
/* Ref to: ch9.h */
enum sprd_usb_audio_type {
	SPRD_USB_AUDIO_ERROR = 0,
	SPRD_USB_AUDIO_ASYNC = 1,
	SPRD_USB_AUDIO_ADAPTIVE = 2,
	SPRD_USB_AUDIO_SYNC = 3,
};

enum {
	SPRD_USB_OFFLOAD_V1 = 1,
	SPRD_USB_OFFLOAD_V2 = 2,
	SPRD_USB_OFFLOAD_V3 = 3,
};

enum {
	USB_AUD_IIS_WIDTH_16,
	USB_AUD_IIS_WIDTH_24,
};

enum {
	USB_OFFLOAD_HW_PARAMS,
	USB_OFFLOAD_HW_FREE,
};

/* Format define from tinyalsa */
/* Bit formats */
enum pcm_format {
	PCM_FORMAT_INVALID = -1,
	PCM_FORMAT_S16_LE = 0,  /* 16-bit signed */
	PCM_FORMAT_S32_LE,      /* 32-bit signed */
	PCM_FORMAT_S8,          /* 8-bit signed */
	PCM_FORMAT_S24_LE,      /* 24-bits in 4-bytes */
	PCM_FORMAT_S24_3LE,     /* 24-bits in 3-bytes */
	PCM_FORMAT_MAX,
};

struct usb_audio_quirk_flags_table {
	u32 id;
	u32 flags;
};

struct sprd_usb_audio_info {
	u8 card_number;		/* from hal */
	u8 pcm_dev_number;	/* from hal */
	u8 stream;		/* from hal */
	u8 support_offload;	/* return to hal */
	u8 reserved1;
	u8 reserved2;
};

struct sprd_usb_audio_para {
	int reserved;
	int sample_rate;
	int format;
	int channels;
};

struct uaudio_dev {
	struct usb_device *udev;
	struct snd_usb_audio *chip;
};

struct usb_pcm_info_t {
	u16 channel;
	u16 format;
	u32 samplerate;
	u16 period_size;
	u16 period_count;
};

struct snd_usb_vendor_audio {
	int usb_aud_ofld_en[SNDRV_PCM_STREAM_LAST + 1];
	int usb_aud_should_suspend;
	struct sprd_usb_audio_info info[SNDRV_PCM_STREAM_LAST + 1];
	struct sprd_usb_audio_para para[SNDRV_PCM_STREAM_LAST + 1];
	struct spinlock trigger_lock[SNDRV_PCM_STREAM_LAST + 1];
	struct usb_pcm_info_t usb_pcm_info[SNDRV_PCM_STREAM_LAST + 1];
	int trigger_count[SNDRV_PCM_STREAM_LAST + 1];
	int offload_version;
	int data_hw_ep[SNDRV_PCM_STREAM_LAST + 1];
	int sync_hw_ep[SNDRV_PCM_STREAM_LAST + 1];
	int usb_offload_state[SNDRV_PCM_STREAM_LAST + 1];
};

struct usb_offload_hw_param_t {
	int data_hw_ep;
	int speed;
	int sync_type;
	int sync_hw_ep;
	int sync_packet_size;
	int max_packet_size;
};

typedef void send_usb_disconnect_t(int stream, int status, void *data);
typedef int send_usb_hw_params_t(int stream,
	struct usb_offload_hw_param_t *offload_params,
	struct usb_pcm_info_t *usb_pcm_info);

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_USB_OFFLOAD)
int sprd_usb_offload_hw_params(unsigned int stream, struct snd_pcm_hw_params *params,
		struct usb_offload_hw_param_t *be_params, struct usb_pcm_info_t *usb_pcm_info);
void sprd_usb_offload_hw_free(unsigned int stream);
int sprd_usb_offload_trigger(unsigned int stream, int cmd);
int usb_offload_register_send_disconnect(send_usb_disconnect_t *func, void *data);
int usb_offload_register_send_hw_params(send_usb_hw_params_t *func);
#else
int sprd_usb_offload_hw_params(unsigned int stream, struct snd_pcm_hw_params *params,
		struct usb_offload_hw_param_t *be_params, struct usb_pcm_info_t *usb_pcm_info)
{
	pr_err("%s: usb offload not enabled!\n", __func__);
	return 0;
}

static inline void sprd_usb_offload_hw_free(unsigned int stream)
{
	pr_err("%s: usb offload not enabled!\n", __func__);
}

static inline int sprd_usb_offload_trigger(unsigned int stream, int cmd)
{
	pr_err("%s: usb offload not enabled!\n", __func__);
	return 0;
}

static inline int usb_offload_register_send_disconnect(send_usb_disconnect_t *func, void *data)
{
	pr_err("%s: usb offload not enabled!\n", __func__);

	return 0;
}

static inline int usb_offload_register_send_hw_params(send_usb_hw_params_t *func)
{
	pr_err("%s: usb offload not enabled!\n", __func__);

	return 0;
}
#endif
#endif
