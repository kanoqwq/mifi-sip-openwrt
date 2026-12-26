/* SPDX-License-Identifier: GPL-2.0-only */
/* The foundation deliberately closes AP register access while idle. The boot
 * loader accesses AUDCP registers before a PCM consumer exists, so it must
 * temporarily acquire that gate as well. Use the actual DT-derived register
 * and mask. Serialize with the stock power callbacks; restore the prior bit,
 * without sending a DSP sleep request or keeping the domain permanently on. */
ssize_t pro_agdsp_boot_access(ssize_t (*operation)(void *), void *context)
{
	struct agdsp_access *access = g_agdsp_access;
	unsigned long flags;
	unsigned int prior;
	ssize_t ret;
	int restore;
	if (!access || !access->ready || !operation)
		return -ENODEV;
	if (access->auto_agcp_access)
		return operation(context);
	spin_lock_irqsave(&access->spin_lock, flags);
	ret = regmap_read(access->agcp_ahb, access->ap_access_ena_reg, &prior);
	if (ret)
		goto done;
	ret = regmap_update_bits(access->agcp_ahb, access->ap_access_ena_reg,
				 access->ap_access_ena_mask, access->ap_access_ena_mask);
	if (ret)
		goto done;
	ret = operation(context);
	restore = regmap_update_bits(access->agcp_ahb, access->ap_access_ena_reg,
				     access->ap_access_ena_mask, prior & access->ap_access_ena_mask);
	if (restore && ret >= 0)
		ret = restore;
done:
	spin_unlock_irqrestore(&access->spin_lock, flags);
	return ret;
}
