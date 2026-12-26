/* SPDX-License-Identifier: GPL-2.0-only */
static void pro_agdsp_remove(struct platform_device *pdev)
{
	struct agdsp_access *dsp_ac = platform_get_drvdata(pdev);

	if (!dsp_ac)
		return;
	/* Consumers hold a module reference until detached; do not force unload. */
	if (WARN_ON(pro_audio_pm_unregister(&dsp_ac->pd)))
		return;
	dsp_ac->ready = false;
	if (dsp_ac->agdsp_access_en_addr)
		audio_mem_unmap(dsp_ac->agdsp_access_en_addr);
	send_timestamp_to_dsp_func = NULL;
	send_timestamp_to_dsp_data = NULL;
	kfree(dsp_ac->state);
	g_agdsp_access = NULL;
	kfree(dsp_ac);
	platform_set_drvdata(pdev, NULL);
}
