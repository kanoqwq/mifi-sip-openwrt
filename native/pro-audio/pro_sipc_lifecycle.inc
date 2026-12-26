/* SPDX-License-Identifier: GPL-2.0-only */
void pro_aud_smsg_quiesce(void);

static void pro_sipc_cleanup(struct audio_ipc *ipc)
{
	int i;

	if (!IS_ERR_OR_NULL(ipc->chan)) {
		mbox_free_channel(ipc->chan);
		ipc->chan = NULL;
	}
	agdsp_set_mboxchan(NULL);
	aud_smsg_set_mboxchan(NULL);
	pro_aud_smsg_quiesce();
	audio_sipc_destroy(AUD_IPC_AGDSP);
	for (i = 0; i < MAX_BLOCK_PARAMETERS; i++) {
		struct aud_block_param *p = &ipc->block_param[i];
		if (p->addr_v)
			audio_mem_unmap((void *)(unsigned long)p->addr_v);
		memset(p, 0, sizeof(*p));
	}
	if (ipc->param_addr_v)
		audio_mem_unmap((void *)ipc->param_addr_v);
	if (ipc->smsg_base_v)
		audio_mem_unmap((void *)ipc->smsg_base_v);
	ipc->param_addr_v = ipc->param_addr_p = ipc->param_size = 0;
	ipc->smsg_base_v = ipc->smsg_base_p = ipc->size_inout = 0;
}

static int audio_sipc_probe(struct platform_device *pdev)
{
	struct audio_ipc *ipc = aud_ipc_get();
	int ret;

	/* Initialize work before a mailbox can deliver a first interrupt. */
	aud_smsg_dump_init();
	ret = aud_ipc_init(0);
	if (ret)
		goto fail;
	ipc->cl.dev = &pdev->dev;
	ipc->cl.rx_callback = audio_sipc_rx_callback;
	ipc->cl.tx_done = NULL;
	ipc->cl.tx_block = false;
	ipc->cl.knows_txdone = false;
	ipc->cl.tx_tout = 500;
	ipc->chan = mbox_request_channel(&ipc->cl, 0);
	if (IS_ERR(ipc->chan)) {
		ret = PTR_ERR(ipc->chan);
		ipc->chan = NULL;
		goto fail;
	}
	aud_smsg_set_mboxchan(ipc->chan);
	agdsp_set_mboxchan(ipc->chan);
	return 0;
fail:
	pro_sipc_cleanup(ipc);
	return ret;
}
