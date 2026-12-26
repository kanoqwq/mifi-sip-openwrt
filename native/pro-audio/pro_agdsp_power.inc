/* SPDX-License-Identifier: GPL-2.0-only */
/* Use the same provider accounting as PCM consumers, outside its spinlock
 * while the bounded IPC transaction waits. No DMA/MMIO access is required. */
int pro_agdsp_with_power(int (*operation)(void *), void *context)
{
	struct agdsp_access *access = g_agdsp_access;
	unsigned long flags;
	int ret, cleanup;
	if (!access || !access->ready || !operation)
		return -ENODEV;
	spin_lock_irqsave(&access->pd.lock, flags);
	ret = pro_audio_power_get(&access->pd.power, &access->pro_exchange_powered);
	spin_unlock_irqrestore(&access->pd.lock, flags);
	if (ret)
		return ret;
	ret = operation(context);
	spin_lock_irqsave(&access->pd.lock, flags);
	cleanup = pro_audio_power_put(&access->pd.power, &access->pro_exchange_powered);
	spin_unlock_irqrestore(&access->pd.lock, flags);
	return ret ? ret : cleanup;
}
