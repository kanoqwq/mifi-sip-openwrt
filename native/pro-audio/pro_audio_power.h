/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PRO_AUDIO_POWER_H
#define PRO_AUDIO_POWER_H
#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/types.h>
#else
#include <stdbool.h>
#include <errno.h>
#endif

/* The caller serializes transitions. Sharing this small state machine with
 * host tests exercises actual failure/retry behavior without touching DSP. */
struct pro_audio_power {
	unsigned int active;
	int (*on)(void *);
	int (*off)(void *);
	void *context;
};

static inline int pro_audio_power_get(struct pro_audio_power *pd, bool *powered)
{
	int ret;
	if (*powered)
		return 0;
	if (pd->active == ~0U)
		return -EOVERFLOW;
	if (!pd->active) {
		ret = pd->on(pd->context);
		if (ret)
			return ret;
	}
	pd->active++;
	*powered = true;
	return 0;
}

static inline int pro_audio_power_put(struct pro_audio_power *pd, bool *powered)
{
	int ret;
	if (!*powered)
		return 0;
	if (!pd->active)
		return -EINVAL;
	if (pd->active == 1) {
		ret = pd->off(pd->context);
		if (ret)
			return ret;
	}
	pd->active--;
	*powered = false;
	return 0;
}
#endif
