// SPDX-License-Identifier: GPL-2.0-only
/* Explicit, read-only diagnostic of this plugin's live voice PCM objects.
 * No register reads, polling, AT access or writes to stream state. */
#include <linux/moduleparam.h>
#include <sound/core.h>
#include <sound/pcm.h>

static int pro_pcm_state_get(char *buffer, const struct kernel_param *unused)
{
	struct snd_card *card = snd_card_ref(0);
	struct snd_device *device;
	int used = 0;
	if (!card)
		return -ENODEV;
	if (strcmp(card->shortname, "sprdphone-sc2730")) {
		snd_card_unref(card);
		return -ENODEV;
	}
	list_for_each_entry(device, &card->devices, list) {
		struct snd_pcm *pcm;
		unsigned int direction;
		if (device->type != SNDRV_DEV_PCM)
			continue;
		pcm = device->device_data;
		if (!strstr(pcm->id, "VOICE"))
			continue;
		mutex_lock(&pcm->open_mutex);
		for (direction = 0; direction < 2; direction++) {
			struct snd_pcm_substream *stream = pcm->streams[direction].substream;
			struct snd_pcm_runtime *runtime;
			unsigned long flags;
			if (!stream || !stream->runtime)
				continue;
			snd_pcm_stream_lock_irqsave(stream, flags);
			runtime = stream->runtime;
			used += scnprintf(buffer + used, PAGE_SIZE - used,
				"%s direction=%u state=%d access=%d buffer_accessing=%d frames=%lu dma_bytes=%zu\n",
				pcm->id, direction, runtime->state, runtime->access,
				atomic_read(&runtime->buffer_accessing), runtime->buffer_size, runtime->dma_bytes);
			snd_pcm_stream_unlock_irqrestore(stream, flags);
		}
		mutex_unlock(&pcm->open_mutex);
	}
	snd_card_unref(card);
	return used;
}

static const struct kernel_param_ops pro_pcm_state_ops = {
	.get = pro_pcm_state_get,
};
module_param_cb(pcm_state, &pro_pcm_state_ops, NULL, 0400);
