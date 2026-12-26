/* SPDX-License-Identifier: GPL-2.0-only */
void pro_codec_ump9650_power_remove_devices(void)
{
	while (pro_regulator_count)
		platform_device_unregister(&sprd_audio_regulator_devices[--pro_regulator_count]);
}

int sprd_codec_ump9650_power_add_devices(void)
{
	struct device_node *np = sprd_audio_power_get_ana_node();
	bool available;
	int ret;

	if (!np)
		return 0;
	available = of_device_is_available(np);
	of_node_put(np);
	if (!available)
		return 0;
	while (pro_regulator_count < ARRAY_SIZE(sprd_audio_regulator_devices)) {
		struct platform_device *pdev = &sprd_audio_regulator_devices[pro_regulator_count];
		pdev->dev.release = pro_regulator_release;
		ret = platform_device_register(pdev);
		if (ret) {
			pro_codec_ump9650_power_remove_devices();
			return ret;
		}
		pro_regulator_count++;
	}
	return 0;
}
