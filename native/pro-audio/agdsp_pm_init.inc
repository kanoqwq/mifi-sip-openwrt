/* SPDX-License-Identifier: GPL-2.0-only */
static int agdsp_pd_init(struct device_node *node, struct agdsp_access *dsp_ac,
		struct regmap *agcp_ahb, u32 auto_agcp_access)
{
	unsigned int smem_size = 0;
	int ret, enable = 0;

	dsp_ac->state = kzalloc(sizeof(*dsp_ac->state), GFP_KERNEL);
	if (!dsp_ac->state)
		return -ENOMEM;
	spin_lock_init(&dsp_ac->spin_lock);
	if (!auto_agcp_access) {
		ret = regmap_update_bits(agcp_ahb, dsp_ac->ap_access_ena_reg,
					dsp_ac->ap_access_ena_mask, 0);
		if (ret)
			goto fail;
	}

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5) || IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_L8)
	dsp_ac->agdsp_access_en_phys = audio_mem_alloc(IRAM_SHM_AGDSP_ACCESS_ENABLE, &smem_size);
	if (!dsp_ac->agdsp_access_en_phys || smem_size < 2 * sizeof(int)) {
		ret = -ENOMEM;
		goto fail;
	}
	dsp_ac->agdsp_access_en_addr = audio_mem_vmap(dsp_ac->agdsp_access_en_phys, smem_size, 0);
	if (IS_ERR_OR_NULL(dsp_ac->agdsp_access_en_addr)) {
		ret = -ENOMEM;
		dsp_ac->agdsp_access_en_addr = NULL;
		goto fail;
	}
	memcpy_toio(dsp_ac->agdsp_access_en_addr, &enable, sizeof(int));
	memcpy_toio(dsp_ac->agdsp_access_en_addr + sizeof(int), &enable, sizeof(int));
#endif
	dsp_ac->ready = true;
	ret = pro_audio_pm_register(&dsp_ac->pd, node, THIS_MODULE,
				  sprd_agdsp_pw_on, sprd_agdsp_pw_off, dsp_ac);
	if (!ret)
		return 0;
fail:
	dsp_ac->ready = false;
	if (dsp_ac->agdsp_access_en_addr)
		audio_mem_unmap(dsp_ac->agdsp_access_en_addr);
	kfree(dsp_ac->state);
	dsp_ac->state = NULL;
	return ret;
}
