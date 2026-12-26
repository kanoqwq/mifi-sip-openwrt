/* SPDX-License-Identifier: GPL-2.0-only */
/* Explicit diagnostic handshake, independently of card/DMA registration.
 * Only the stock MISC access-address and exception-address messages are sent. */
static int pro_dsp_initial_exchange(void *unused)
{
	struct aud_smsg reply;
	phys_addr_t access_addr = 0, exception_addr;
	int ret, close_ret, size = 0;
	ret = aud_ipc_ch_open(AMSG_CH_MISC_CTRL);
	if (ret)
		return ret;
	agdsp_get_smem_addr(&access_addr);
	if (!access_addr || (u32)access_addr != access_addr) {
		ret = -ENODATA;
		goto close;
	}
	ret = aud_send_cmd_no_param_result(AMSG_CH_MISC_CTRL, MISC_CMD_AGDSP_ACCESS_ADDR,
					access_addr, 0, 0, 0, 2000, &reply);
	if (ret)
		goto close;
	if ((s32)reply.parameter3 < 0) {
		ret = -EREMOTEIO;
		goto close;
	}
	exception_addr = audio_mem_get_of_type(IRAM_SHM_AGDSP_EXCEPTION_INFO, &size);
	if (exception_addr && size > 0) {
		if ((u32)exception_addr != exception_addr) {
			ret = -EOVERFLOW;
			goto close;
		}
		ret = aud_send_cmd_no_param_result(AMSG_CH_MISC_CTRL, MISC_CMD_AGDSP_EXCEPTION_INFO,
						exception_addr, size, 0, 0, 2000, &reply);
		if (!ret && (s32)reply.parameter3 < 0)
			ret = -EREMOTEIO;
	}
close:
	close_ret = aud_ipc_ch_close(AMSG_CH_MISC_CTRL);
	return ret ? ret : close_ret;
}

/* Stock Android exchanges addresses with the bootloader-started DSP before
 * its HAL opens. Try that same bounded exchange without resetting/loading
 * another image. This endpoint is invalid after any loader/boot mutation. */
static ssize_t attach_store(struct device *dev, struct device_attribute *attr,
			    const char *buf, size_t count)
{
	struct audcp_boot_data *data = dev_get_drvdata(dev);
	int ret;
	if (!data)
		return -ENODEV;
	if (!sysfs_streq(buf, "1"))
		return -EINVAL;
	mutex_lock(&data->load_lock);
	if (data->ppos || data->pro_boot_touched)
		ret = -EBUSY;
	else
		ret = pro_agdsp_with_power(pro_dsp_initial_exchange, NULL);
	mutex_unlock(&data->load_lock);
	return ret ? (ssize_t)ret : (ssize_t)count;
}

static ssize_t exchange_store(struct device *dev, struct device_attribute *attr,
			      const char *buf, size_t count)
{
	struct audcp_boot_data *data = dev_get_drvdata(dev);
	int ret;
	if (!data)
		return -ENODEV;
	if (!sysfs_streq(buf, "1"))
		return -EINVAL;
	mutex_lock(&data->load_lock);
	/* No exchange with an incomplete upload or a failed start. */
	if (data->ppos != data->lnode.size || !data->pro_boot_snapshot || data->pro_boot_result < 0)
		ret = -ENODATA;
	else
		ret = pro_agdsp_with_power(pro_dsp_initial_exchange, NULL);
	mutex_unlock(&data->load_lock);
	return ret ? (ssize_t)ret : (ssize_t)count;
}
