/* SPDX-License-Identifier: GPL-2.0-only */
struct pro_boot_request {
	struct device *dev;
	struct device_attribute *attr;
	const char *buf;
	size_t count;
};

static ssize_t pro_start_operation(void *context)
{
	struct pro_boot_request *request = context;
	struct audcp_boot_data *data = dev_get_drvdata(request->dev);
	ssize_t ret;
	unsigned int i;
	wmb();
	ret = start_store_unlocked(request->dev, request->attr, request->buf, request->count);
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5)
	if (ret >= 0) {
		void __iomem *cs_reg;
		/* Match UMS9632 UEFI cold-boot sequence when bootloader skipped audio cp:
		 * enable auto-shutdown on sys/core, release debug/CS gate 0x7800a420,
		 * and set AON_APB_EB1 bit 2 (0x64900004). */
		regmap_update_bits(data->ctrl_rmaps[AUDCPBOOT_CTRL_SYS_SHUTDOWN],
				data->ctrl_reg[AUDCPBOOT_CTRL_SYS_SHUTDOWN],
				0x01000000, 0x01000000);
		regmap_update_bits(data->ctrl_rmaps[AUDCPBOOT_CTRL_CORE_SHUTDOWN],
				data->ctrl_reg[AUDCPBOOT_CTRL_CORE_SHUTDOWN],
				0x01000000, 0x01000000);
		cs_reg = ioremap(0x7800a420, 4);
		if (cs_reg) {
			u32 v = readl(cs_reg);
			v &= ~0x8U;
			writel(v, cs_reg);
			v = readl(cs_reg);
			v |= 0x4U;
			writel(v, cs_reg);
			iounmap(cs_reg);
		}
		regmap_update_bits(data->ctrl_rmaps[AUDCPBOOT_CTRL_BOOTPROTECT],
				0x4, 0x4, 0x4);
	}
#endif
	/* Snapshot while register access is still held, not after the idle gate
	 * has closed. Reading boot_regs later only reads this saved snapshot. */
	data->pro_boot_result = ret;
	for (i = 0; i < data->ctrl_num; i++)
		data->pro_boot_errors[i] = regmap_read(data->ctrl_rmaps[i],
				data->ctrl_reg[i], &data->pro_boot_values[i]);
	data->pro_boot_snapshot = true;
	return ret;
}

static ssize_t pro_stop_operation(void *context)
{
	struct pro_boot_request *request = context;
	struct audcp_boot_data *data = dev_get_drvdata(request->dev);
	data->pro_boot_snapshot = false;
	return stop_store_unlocked(request->dev, request->attr, request->buf, request->count);
}

static ssize_t boot_regs_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct audcp_boot_data *data = dev_get_drvdata(dev);
	ssize_t used = 0;
	unsigned int i;
	if (!data)
		return -ENODEV;
	mutex_lock(&data->load_lock);
	if (!data->pro_boot_snapshot) {
		used = -ENODATA;
		goto done;
	}
	used += sysfs_emit_at(buf, used, "start_result=%ld expected_vector=%08x\n",
			     (long)data->pro_boot_result, data->boot_vector);
	for (i = 0; i < data->ctrl_num; i++)
		used += sysfs_emit_at(buf, used, "%s=%08x mask=%08x error=%d\n",
			bootctrl_name[i], data->pro_boot_values[i], data->ctrl_mask[i], data->pro_boot_errors[i]);
done:
	mutex_unlock(&data->load_lock);
	return used;
}

static ssize_t start_store(struct device *dev, struct device_attribute *attr,
			  const char *buf, size_t count)
{
	struct audcp_boot_data *data = dev_get_drvdata(dev);
	struct pro_boot_request request = { dev, attr, buf, count };
	ssize_t ret;
	if (!data)
		return -ENODEV;
	mutex_lock(&data->load_lock);
	data->pro_boot_touched = true;
	ret = pro_agdsp_boot_access(pro_start_operation, &request);
	mutex_unlock(&data->load_lock);
	return ret;
}

static ssize_t stop_store(struct device *dev, struct device_attribute *attr,
			 const char *buf, size_t count)
{
	struct audcp_boot_data *data = dev_get_drvdata(dev);
	struct pro_boot_request request = { dev, attr, buf, count };
	ssize_t ret;
	if (!data)
		return -ENODEV;
	mutex_lock(&data->load_lock);
	data->pro_boot_touched = true;
	ret = pro_agdsp_boot_access(pro_stop_operation, &request);
	mutex_unlock(&data->load_lock);
	return ret;
}

static ssize_t status_show(struct device *dev, struct device_attribute *attr,
			  char *buf)
{
	struct audcp_boot_data *data = dev_get_drvdata(dev);
	ssize_t ret;
	if (!data)
		return -ENODEV;
	mutex_lock(&data->load_lock);
	ret = status_show_unlocked(dev, attr, buf);
	mutex_unlock(&data->load_lock);
	return ret;
}
