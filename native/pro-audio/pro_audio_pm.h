/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PRO_AUDIO_PM_H
#define PRO_AUDIO_PM_H

#include <linux/device.h>
#include <linux/list.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/spinlock.h>
#include "pro_audio_power.h"

/* Plugin-owned state. Never extend kernel pm_subsys_data or define GENPD. */
struct pro_audio_pm {
	struct list_head providers;
	struct device_node *node;
	struct module *owner;
	spinlock_t lock;
	unsigned int attached;
	struct pro_audio_power power;
};

int pro_audio_pm_register(struct pro_audio_pm *pd, struct device_node *node,
			 struct module *owner, int (*on)(void *),
			 int (*off)(void *), void *context);
int pro_audio_pm_unregister(struct pro_audio_pm *pd);
int devm_pro_audio_pm_attach(struct device *dev);
int devm_pro_audio_pm_attach_dma(struct device *dev);

#endif
