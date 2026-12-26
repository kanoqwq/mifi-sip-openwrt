/* SPDX-License-Identifier: GPL-2.0-only */
static void pro_card_misc_close(void *unused)
{
	aud_ipc_ch_close(AMSG_CH_MISC_CTRL);
}

/* The HAL normally holds agdsp_access_en around DSP exchanges. Card setup
 * cannot rely on a probe's temporary power reference surviving ASoC binding.
 * Hold the existing BE runtime-PM owner only for the initial exchange. */
static int pro_card_bootstrap(struct snd_soc_card *card)
{
	struct snd_soc_component *component;
	struct device *dev = NULL;
	phys_addr_t access_addr = 0, exception_addr;
	int ret, put_ret, size;
	for_each_card_components(card, component) {
		if (of_device_is_compatible(component->dev->of_node, "unisoc,lark-be-dai")) {
			dev = component->dev;
			break;
		}
	}
	if (!dev || !dev->pm_domain)
		return -ENODEV;
	ret = pm_runtime_resume_and_get(dev);
	if (ret < 0)
		return ret;
	ret = aud_ipc_ch_open(AMSG_CH_MISC_CTRL);
	if (ret)
		goto power;
	agdsp_get_smem_addr(&access_addr);
	if (!access_addr || (u32)access_addr != access_addr) {
		ret = -ENODATA;
		goto channel;
	}
	ret = aud_send_cmd_no_param(AMSG_CH_MISC_CTRL, MISC_CMD_AGDSP_ACCESS_ADDR,
				    access_addr, 0, 0, 0, 2000);
	if (ret)
		goto channel;
	exception_addr = audio_mem_alloc(IRAM_SHM_AGDSP_EXCEPTION_INFO, &size);
	if (exception_addr && size) {
		if ((u32)exception_addr != exception_addr) {
			ret = -EOVERFLOW;
			goto channel;
		}
		ret = aud_send_cmd_no_param(AMSG_CH_MISC_CTRL, MISC_CMD_AGDSP_EXCEPTION_INFO,
					    exception_addr, size, 0, 0, 2000);
		if (ret)
			goto channel;
	}
	/* The card owns one channel reference until ASoC teardown completes. */
	ret = devm_add_action_or_reset(card->dev, pro_card_misc_close, NULL);
	goto power;
channel:
	aud_ipc_ch_close(AMSG_CH_MISC_CTRL);
power:
	pm_runtime_mark_last_busy(dev);
	put_ret = pm_runtime_put_sync(dev);
	if (!ret && put_ret < 0)
		ret = put_ret;
	return ret;
}
