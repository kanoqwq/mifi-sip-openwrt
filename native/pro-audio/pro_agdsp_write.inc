/* SPDX-License-Identifier: GPL-2.0-only */
static ssize_t agdsp_store(struct device *dev, struct device_attribute *attr,
			   const char *buf, size_t count)
{
	struct audcp_boot_data *data = dev_get_drvdata(dev);
	ssize_t ret;

	if (!data)
		return -ENODEV;
	mutex_lock(&data->load_lock);
	if (data->ppos < 0 || data->ppos > data->lnode.size ||
	    count > data->lnode.size - data->ppos) {
		ret = -EFBIG;
		goto out;
	}
	/* Byte offsets, not a page counter: a short userspace write must not
	 * leave an unwritten gap at the next 4096-byte boundary. */
	memcpy_toio((void __iomem *)data->base_addr_virt + data->ppos, buf, count);
	data->ppos += count;
	data->download_index = DIV_ROUND_UP(data->ppos, AUDCP_BOOT_EACH_COPY_SIZE);
	ret = count;
out:
	mutex_unlock(&data->load_lock);
	return ret;
}
