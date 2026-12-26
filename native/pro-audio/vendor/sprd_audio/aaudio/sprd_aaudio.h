// SPDX-License-Identifier: GPL-2.0-only
/*
 * Unisoc AAudio Support
 *
 * Copyright (C) 2024 Unisoc, Inc.
 */

#ifndef __AUDIO_AAUDIO_H
#define __AUDIO_AAUDIO_H

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_AAUDIO)
void sprd_mmap_fd_set(int mmap_fd);
int sprd_add_hwdep_dev(struct snd_soc_card *card);
int snd_pcm_dmabuf_export(struct snd_pcm_substream *substream);
int snd_pcm_dmabuf_attach(struct snd_pcm_substream *substream, int fd);
void snd_pcm_dmabuf_detach(struct snd_pcm_substream *substream);
#else
static inline void sprd_mmap_fd_set(int mmap_fd)
{
	return;
}

static inline int sprd_add_hwdep_dev(struct snd_soc_card *card)
{
	return 0;
}

static inline int snd_pcm_dmabuf_export(struct snd_pcm_substream *substream)
{
	return 0;
}

static inline int snd_pcm_dmabuf_attach(struct snd_pcm_substream *substream, int fd)
{
	return 0;
}

static inline void snd_pcm_dmabuf_detach(struct snd_pcm_substream *substream)
{
	return;
}
#endif
#endif
