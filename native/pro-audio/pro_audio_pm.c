// SPDX-License-Identifier: GPL-2.0-only
/*
 * Audio-only PM domain bridge for the unchanged Pro kernel.
 *
 * Consumers explicitly opt in from this plugin's driver probes. No global
 * platform notifier, PM core patch, polling or always-on DSP is involved.
 * Hardware transitions are supplied by the stock AGDSP implementation.
 */
#include <linux/err.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/overflow.h>
#include <linux/pm.h>
#include <linux/pm_domain.h>
#include <linux/pm_runtime.h>
#include <linux/slab.h>
#include <linux/pm_wakeup.h>
#include "pro_audio_pm.h"

struct pro_audio_pm_user {
	struct dev_pm_domain domain;
	struct pro_audio_pm *provider;
	struct device *dev;
	bool powered;
	bool attached;
	bool system_powered_down;
};

static LIST_HEAD(providers);
static DEFINE_MUTEX(provider_lock);

static struct pro_audio_pm_user *audio_user(struct device *dev)
{
	return container_of(dev->pm_domain, struct pro_audio_pm_user, domain);
}

static int audio_get(struct pro_audio_pm_user *user)
{
	struct pro_audio_pm *pd = user->provider;
	unsigned long flags;
	int ret;

	spin_lock_irqsave(&pd->lock, flags);
	ret = pro_audio_power_get(&pd->power, &user->powered);
	spin_unlock_irqrestore(&pd->lock, flags);
	return ret;
}

static int audio_put(struct pro_audio_pm_user *user)
{
	struct pro_audio_pm *pd = user->provider;
	unsigned long flags;
	int ret;

	spin_lock_irqsave(&pd->lock, flags);
	ret = pro_audio_power_put(&pd->power, &user->powered);
	spin_unlock_irqrestore(&pd->lock, flags);
	return ret;
}

static int audio_runtime_resume(struct device *dev)
{
	struct pro_audio_pm_user *user = audio_user(dev);
	int ret = audio_get(user);

	if (ret)
		return ret;
	ret = pm_generic_runtime_resume(dev);
	if (ret) {
		int cleanup = audio_put(user);
		if (cleanup)
			dev_err(dev, "audio power recovery failed: %d\n", cleanup);
	}
	return ret;
}

static int audio_runtime_suspend(struct device *dev)
{
	struct pro_audio_pm_user *user = audio_user(dev);
	int ret = pm_generic_runtime_suspend(dev);

	if (ret)
		return ret;
	ret = audio_put(user);
	if (ret)
		pm_generic_runtime_resume(dev);
	return ret;
}

/* generic_ops.c does not export prepare/complete to modules. These callbacks
 * perform the same driver delegation using the public device_driver ABI. */
static int audio_prepare(struct device *dev)
{
	const struct dev_pm_ops *pm = dev->driver ? dev->driver->pm : NULL;

	return pm && pm->prepare ? pm->prepare(dev) : 0;
}

static void audio_complete(struct device *dev)
{
	const struct dev_pm_ops *pm = dev->driver ? dev->driver->pm : NULL;

	if (pm && pm->complete)
		pm->complete(dev);
}

static int audio_sleep(struct device *dev, int (*callback)(struct device *))
{
	struct pro_audio_pm_user *user = audio_user(dev);
	int ret = callback(dev);

	if (ret || (device_may_wakeup(dev) && dev->power.wakeup_path))
		return ret;
	/* Runtime-suspended consumers hold no reference and need none on resume.
	 * Keep runtime status unchanged during system sleep, like genpd. */
	if (!user->powered)
		return 0;
	ret = audio_put(user);
	if (!ret)
		user->system_powered_down = true;
	return ret;
}

static int audio_wake(struct device *dev, int (*callback)(struct device *))
{
	struct pro_audio_pm_user *user = audio_user(dev);
	int ret;

	if (user->system_powered_down) {
		ret = audio_get(user);
		if (ret)
			return ret;
		user->system_powered_down = false;
	}
	return callback(dev);
}

static int audio_suspend_noirq(struct device *dev)
{
	return audio_sleep(dev, pm_generic_suspend_noirq);
}

static int audio_resume_noirq(struct device *dev)
{
	return audio_wake(dev, pm_generic_resume_noirq);
}

static int audio_poweroff_noirq(struct device *dev)
{
	return audio_sleep(dev, pm_generic_poweroff_noirq);
}

static int audio_restore_noirq(struct device *dev)
{
	return audio_wake(dev, pm_generic_restore_noirq);
}

/* Platform removal calls detach before releasing devres. Keep the allocation
 * until devres cleanup, and make the second detach harmless. */
static void audio_detach(struct device *dev, bool power_off)
{
	struct pro_audio_pm_user *user = audio_user(dev);
	struct pro_audio_pm *pd = user->provider;
	int ret;

	if (!user->attached)
		return;
	pm_runtime_barrier(dev);
	ret = audio_put(user);
	if (ret) {
		/* Preserve the provider reference/state; never free live hardware.
		 * A failed power-off requires diagnosis/reboot, not forced unload. */
		dev_err(dev, "audio detach failed: %d; provider remains pinned\n", ret);
		return;
	}
	mutex_lock(&provider_lock);
	dev_pm_domain_set(dev, NULL);
	pd->attached--;
	user->attached = false;
	mutex_unlock(&provider_lock);
	module_put(pd->owner);
}

static void audio_release(void *data)
{
	struct pro_audio_pm_user *user = data;

	if (user->attached)
		audio_detach(user->dev, true);
	if (!user->attached)
		kfree(user);
}

int pro_audio_pm_register(struct pro_audio_pm *pd, struct device_node *node,
			 struct module *owner, int (*on)(void *),
			 int (*off)(void *), void *context)
{
	struct pro_audio_pm *other;
	int ret = 0;

	if (!pd || !node || !owner || !on || !off ||
	    !of_device_is_compatible(node, "sprd,agdsp-pd"))
		return -EINVAL;
	mutex_lock(&provider_lock);
	list_for_each_entry(other, &providers, providers) {
		if (other == pd || other->node == node) {
			ret = -EEXIST;
			goto out;
		}
	}
	pd->node = of_node_get(node);
	pd->owner = owner;
	pd->power.on = on;
	pd->power.off = off;
	pd->power.context = context;
	pd->attached = 0;
	pd->power.active = 0;
	spin_lock_init(&pd->lock);
	list_add_tail(&pd->providers, &providers);
out:
	mutex_unlock(&provider_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(pro_audio_pm_register);

int pro_audio_pm_unregister(struct pro_audio_pm *pd)
{
	int ret = 0;

	mutex_lock(&provider_lock);
	if (pd->attached || pd->power.active) {
		ret = -EBUSY;
		goto out;
	}
	list_del_init(&pd->providers);
	of_node_put(pd->node);
	pd->node = NULL;
out:
	mutex_unlock(&provider_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(pro_audio_pm_unregister);

static int pro_audio_pm_attach_provider(struct device *dev, struct device_node *node,
				       bool probe_power)
{
	struct pro_audio_pm_user *user;
	struct pro_audio_pm *pd;
	int ret;

	if (dev->pm_domain)
		return -EBUSY;
	if (!of_device_is_compatible(node, "sprd,agdsp-pd"))
		return -EOPNOTSUPP;
	user = kzalloc(sizeof(*user), GFP_KERNEL);
	if (!user)
		return -ENOMEM;
	ret = -EPROBE_DEFER;
	mutex_lock(&provider_lock);
	list_for_each_entry(pd, &providers, providers) {
		if (pd->node != node)
			continue;
		if (!try_module_get(pd->owner))
			break;
		pd->attached++;
		user->provider = pd;
		ret = 0;
		break;
	}
	mutex_unlock(&provider_lock);
	if (ret) {
		kfree(user);
		return ret;
	}
	user->dev = dev;
	user->domain.ops = (struct dev_pm_ops) {
		.runtime_resume = audio_runtime_resume,
		.runtime_suspend = audio_runtime_suspend,
		.prepare = audio_prepare,
		.complete = audio_complete,
		.suspend = pm_generic_suspend,
		.resume = pm_generic_resume,
		.freeze = pm_generic_freeze,
		.thaw = pm_generic_thaw,
		.poweroff = pm_generic_poweroff,
		.restore = pm_generic_restore,
		.suspend_late = pm_generic_suspend_late,
		.resume_early = pm_generic_resume_early,
		.suspend_noirq = audio_suspend_noirq,
		.resume_noirq = audio_resume_noirq,
		.freeze_late = pm_generic_freeze_late,
		.thaw_early = pm_generic_thaw_early,
		.freeze_noirq = pm_generic_freeze_noirq,
		.thaw_noirq = pm_generic_thaw_noirq,
		.poweroff_late = pm_generic_poweroff_late,
		.restore_early = pm_generic_restore_early,
		.poweroff_noirq = audio_poweroff_noirq,
		.restore_noirq = audio_restore_noirq,
	};
	user->domain.detach = audio_detach;
	user->attached = true;
	dev_pm_domain_set(dev, &user->domain);
	ret = devm_add_action_or_reset(dev, audio_release, user);
	if (ret)
		return ret;
	/* Like the stock genpd attachment, power the consumer for its probe.
	 * The consumer's own runtime PM then controls idle transitions. */
	return probe_power ? audio_get(user) : 0;
}

static int pro_audio_pm_attach_dt(struct device *dev, bool probe_power)
{
	struct of_phandle_args spec;
	int ret;
	if (!dev->of_node || !of_find_property(dev->of_node, "power-domains", NULL))
		return 0;
	if (of_count_phandle_with_args(dev->of_node, "power-domains",
				      "#power-domain-cells") != 1)
		return -EOPNOTSUPP;
	ret = of_parse_phandle_with_args(dev->of_node, "power-domains",
					"#power-domain-cells", 0, &spec);
	if (ret)
		return ret;
	ret = spec.args_count ? -EOPNOTSUPP : pro_audio_pm_attach_provider(dev, spec.np, probe_power);
	of_node_put(spec.np);
	return ret;
}

int devm_pro_audio_pm_attach(struct device *dev)
{
	return pro_audio_pm_attach_dt(dev, true);
}
EXPORT_SYMBOL_GPL(devm_pro_audio_pm_attach);

int devm_pro_audio_pm_attach_dma(struct device *dev)
{
	struct device_node *child, *provider = NULL;
	int ret;
	if (!dev->of_node || !of_node_name_eq(dev->of_node->parent, "agcp"))
		return -ENODEV;
	if (of_find_property(dev->of_node, "power-domains", NULL))
		return pro_audio_pm_attach_dt(dev, false);
	/* Stock DMA has no power-domains property. It shares the AGDSP provider
	 * in the same DT bus. Do not search globally or attach AP/AON DMA. */
	for_each_available_child_of_node(dev->of_node->parent, child) {
		if (!of_device_is_compatible(child, "sprd,agdsp-pd"))
			continue;
		if (provider) {
			of_node_put(provider);
			of_node_put(child);
			return -EINVAL;
		}
		provider = of_node_get(child);
	}
	if (!provider)
		return -ENODEV;
	/* Stock DMA starts suspended, with no register access during probe. */
	ret = pro_audio_pm_attach_provider(dev, provider, false);
	of_node_put(provider);
	return ret;
}
EXPORT_SYMBOL_GPL(devm_pro_audio_pm_attach_dma);

MODULE_DESCRIPTION("Pro plugin audio power domain bridge for unchanged kernels");
MODULE_LICENSE("GPL v2");
