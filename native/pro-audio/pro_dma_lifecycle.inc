/* SPDX-License-Identifier: GPL-2.0-only */
static void pro_dma_free_table(void)
{
	enum dma_transaction_type cap;

	for_each_dma_cap_mask(cap, dma_cap_mask_all) {
		free_percpu(channel_table[cap]);
		channel_table[cap] = NULL;
	}
}

static int __init pro_dma_core_init(void)
{
	int ret = dma_channel_table_init();

	if (ret)
		return ret;
	ret = dma_bus_init();
	if (ret) {
		dmaengine_destroy_unmap_pool();
		pro_dma_free_table();
	}
	return ret;
}

static void __exit pro_dma_core_exit(void)
{
	/* Consumers/controllers carry module dependencies on this core. */
#ifdef CONFIG_DEBUG_FS
	debugfs_remove_recursive(rootdir);
#endif
	class_unregister(&dma_devclass);
	rcu_barrier();
	dmaengine_destroy_unmap_pool();
	pro_dma_free_table();
}

module_init(pro_dma_core_init);
module_exit(pro_dma_core_exit);
MODULE_LICENSE("GPL v2");
