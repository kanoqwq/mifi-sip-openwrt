/* SPDX-License-Identifier: GPL-2.0-only */
/* Read back the DSP destination through the same noncached mapping, before
 * releasing reset. This checks a copy, not firmware version authorization. */
static ssize_t checksum_show(struct device *dev, struct device_attribute *attr,
			     char *buf)
{
	struct audcp_boot_data *data = dev_get_drvdata(dev);
	u8 *block;
	u32 offset, crc = ~0U;
	ssize_t ret;
	if (!data)
		return -ENODEV;
	block = kmalloc(AUDCP_BOOT_EACH_COPY_SIZE, GFP_KERNEL);
	if (!block)
		return -ENOMEM;
	mutex_lock(&data->load_lock);
	if (!data->lnode.size || data->ppos != data->lnode.size) {
		ret = -ENODATA;
		goto done;
	}
	/* Complete write-combined upload stores before checking device memory. */
	wmb();
	for (offset = 0; offset < data->lnode.size;) {
		u32 count = min_t(u32, AUDCP_BOOT_EACH_COPY_SIZE, data->lnode.size - offset);
		memcpy_fromio(block, (void __iomem *)data->base_addr_virt + offset, count);
		crc = crc32_le(crc, block, count);
		offset += count;
	}
	ret = sysfs_emit(buf, "%08x\n", crc ^ ~0U);
done:
	mutex_unlock(&data->load_lock);
	kfree(block);
	return ret;
}
