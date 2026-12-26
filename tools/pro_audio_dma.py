"""Audio DMA lifecycle adaptation over the matching kernel source.

Stock UMS9632 registers suspended and supports both DT IRQs. Do not enable
clocks or interrupts just to register an unused controller.
"""
def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError('DMA compatibility edit no longer matches: '+old[:80])
    return text.replace(old, new, 1)


def adapt(text):
    text='#include "pro_audio_pm.h"\n'+text
    text=replace_once(text,'struct sprd_dma_dev {',
        'struct sprd_dma_dev {\n\tint *pro_irqs;\n\tunsigned int pro_nirqs;')
    text=replace_once(text,'static int sprd_dma_probe(struct platform_device *pdev)',
        '''static bool pro_trace_probe;
module_param_named(trace_probe, pro_trace_probe, bool, 0400);
static void pro_dma_trace(struct device *dev, const char *stage)
{
	if (pro_trace_probe)
		dev_info(dev, "plugin DMA probe: %s\\n", stage);
}

static void pro_dma_irqs(struct sprd_dma_dev *sdev, bool enable)
{
	unsigned int i;
	for (i = 0; i < sdev->pro_nirqs; i++) {
		if (enable)
			enable_irq(sdev->pro_irqs[i]);
		else
			disable_irq(sdev->pro_irqs[i]);
	}
}

static int sprd_dma_probe(struct platform_device *pdev)''')
    text=replace_once(text,'static int sprd_dma_probe(struct platform_device *pdev)\n{',
        '''static int sprd_dma_probe(struct platform_device *pdev)
{
	int pro_pm_ret;
	pro_dma_trace(&pdev->dev, "attach suspended power domain");
	pro_pm_ret = devm_pro_audio_pm_attach_dma(&pdev->dev);
	if (pro_pm_ret)
		return pro_pm_ret;''')
    begin=text.index('\tsdev->irq = platform_get_irq(pdev, 0);')
    end=text.index('\n\tsdev->glb_base =',begin)
    text=text[:begin]+text[end:]
    begin=text.index('\tplatform_set_drvdata(pdev, sdev);')
    end=text.index('\nstatic const struct of_device_id sprd_dma_match[]',begin)
    text=text[:begin]+'''	platform_set_drvdata(pdev, sdev);
	/* IRQs stay disabled until runtime resume. Preserve both native DT IRQs. */
	ret = platform_irq_count(pdev);
	if (ret < 0)
		return ret;
	if (ret) {
		sdev->pro_irqs = devm_kcalloc(&pdev->dev, ret, sizeof(int), GFP_KERNEL);
		if (!sdev->pro_irqs)
			return -ENOMEM;
		for (i = 0; i < ret; i++) {
			int irq = platform_get_irq(pdev, i);
			int result;
			if (irq < 0)
				return irq;
			result = devm_request_irq(&pdev->dev, irq, dma_irq_handle,
						 IRQF_NO_AUTOEN, "sprd_dma", sdev);
			if (result)
				return result;
			sdev->pro_irqs[sdev->pro_nirqs++] = irq;
		}
	}
	pro_dma_trace(&pdev->dev, "register controller without MMIO access");
	ret = dma_async_device_register(&sdev->dma_dev);
	if (ret)
		return ret;
	sprd_dma_info.dma_cap = sdev->dma_dev.cap_mask;
	ret = of_dma_controller_register(np, of_dma_simple_xlate, &sprd_dma_info);
	if (ret) {
		dma_async_device_unregister(&sdev->dma_dev);
		return ret;
	}
	pm_runtime_enable(&pdev->dev);
	pro_dma_trace(&pdev->dev, "registered suspended");
	return 0;
}

static void sprd_dma_remove(struct platform_device *pdev)
{
	struct sprd_dma_dev *sdev = platform_get_drvdata(pdev);
	struct sprd_dma_chn *c, *cn;
	bool active;
	unsigned int i;
	pm_runtime_barrier(&pdev->dev);
	pm_runtime_disable(&pdev->dev);
	active = !pm_runtime_status_suspended(&pdev->dev);
	if (active)
		pro_dma_irqs(sdev, false);
	for (i = 0; i < sdev->pro_nirqs; i++)
		devm_free_irq(&pdev->dev, sdev->pro_irqs[i], sdev);
	list_for_each_entry_safe(c, cn, &sdev->dma_dev.channels, vc.chan.device_node) {
		list_del(&c->vc.chan.device_node);
		tasklet_kill(&c->vc.task);
	}
	of_dma_controller_free(pdev->dev.of_node);
	dma_async_device_unregister(&sdev->dma_dev);
	if (active)
		sprd_dma_disable(sdev);
	pm_runtime_set_suspended(&pdev->dev);
}
'''+text[end:]
    text=replace_once(text,'\t\tif (!sdesc) {\n\t\t\tspin_unlock(&schan->vc.lock);\n\t\t\treturn IRQ_HANDLED;\n\t\t}',
        '\t\tif (!sdesc) {\n\t\t\tsprd_dma_clear_int(schan);\n\t\t\tspin_unlock(&schan->vc.lock);\n\t\t\tcontinue;\n\t\t}')
    text=replace_once(text,'\tif (!IS_ERR(sdev->ashb_clk))\n\t\tret = clk_prepare_enable(sdev->ashb_clk);',
        '\tif (!IS_ERR(sdev->ashb_clk)) {\n\t\tret = clk_prepare_enable(sdev->ashb_clk);\n\t\tif (ret)\n\t\t\tclk_disable_unprepare(sdev->clk);\n\t}')
    text=replace_once(text,'\tsprd_dma_disable(sdev);\n\treturn 0;',
        '\tpro_dma_irqs(sdev, false);\n\tsprd_dma_disable(sdev);\n\treturn 0;')
    text=replace_once(text,'\tif (ret)\n\t\tdev_err(sdev->dma_dev.dev, "enable dma failed\\n");',
        '\tif (ret)\n\t\tdev_err(sdev->dma_dev.dev, "enable dma failed\\n");\n\telse\n\t\tpro_dma_irqs(sdev, true);')
    text=replace_once(text,'return pm_runtime_get_sync(chan->device->dev);',
        'return pm_runtime_resume_and_get(chan->device->dev);')
    return text
