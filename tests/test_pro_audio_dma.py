"""Exercise the generated controller's real IRQ handler, including stale IRQs."""
import os
from pathlib import Path
import runpy
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
PORT=runpy.run_path(str(ROOT/'tools/pro_audio_dma.py'))


class AudioDMA(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        source=Path(os.environ.get('OPENWRT_BUILD_WORKSPACE','/home/kano/openwrt-build'))/'sources/u30pro-linux-6.12.94/drivers/dma/sprd-dma.c'
        if not source.is_file():
            raise unittest.SkipTest('Matching registered kernel DMA source is unavailable')
        cls.original=source.read_text()
        cls.adapted=PORT['adapt'](cls.original)

    def test_interrupt_cannot_run_before_controller_initialization(self):
        probe=self.adapted.split('static int sprd_dma_probe(',1)[1].split('static void sprd_dma_remove(',1)[0]
        irq=probe.index('devm_request_irq(')
        for item in ('devm_pro_audio_pm_attach_dma(', 'sdev->glb_base =', 'vchan_init(',
                     'platform_set_drvdata('):
            self.assertLess(probe.index(item),irq)
        self.assertLess(irq,probe.index('dma_async_device_register('))
        self.assertIn('IRQF_NO_AUTOEN',probe)
        self.assertIn('platform_irq_count(pdev)',probe)
        for operation in ('sprd_dma_enable(', 'pm_runtime_get_sync(', 'pm_runtime_resume_and_get(', 'pm_runtime_set_active('):
            self.assertNotIn(operation,probe)

    def test_stale_interrupt_is_cleared_without_losing_other_channels(self):
        def handler(source):
            return source[source.index('static irqreturn_t dma_irq_handle('):source.index('static int sprd_dma_alloc_chan_resources(')]
        with tempfile.TemporaryDirectory() as folder:
            folder=Path(folder)
            harness=(ROOT/'tests/pro_dma_irq.c').read_text()
            for name,source in [('fixed',self.adapted),('old',self.original)]:
                (folder/'handler.inc').write_text(handler(source))
                (folder/'test.c').write_text(harness)
                binary=str(folder/name)
                subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-Wno-unused-parameter',str(folder/'test.c'),'-o',binary],check=True)
                result=subprocess.run([binary],timeout=5,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
                if name=='fixed':self.assertEqual(result.returncode,0,result.stderr)
                else:self.assertNotEqual(result.returncode,0,'Prior stale-IRQ defect must be reproduced')

    def test_changed_kernel_api_is_rejected(self):
        with self.assertRaises(ValueError):PORT['adapt']('/* unmatched kernel */')

    def test_runtime_suspend_quiesces_irq_before_clocks_and_failed_resume(self):
        source=self.adapted
        pm=source[source.index('static int __maybe_unused sprd_dma_runtime_suspend('):source.index('static const struct dev_pm_ops sprd_dma_pm_ops')]
        with tempfile.TemporaryDirectory() as folder:
            folder=Path(folder)
            (folder/'runtime.inc').write_text(pm)
            (folder/'irqs.inc').write_text(source[source.index('static void pro_dma_irqs('):source.index('static int sprd_dma_probe(')])
            (folder/'test.c').write_text((ROOT/'tests/pro_dma_pm.c').read_text())
            binary=str(folder/'test')
            subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror',str(folder/'test.c'),'-o',binary],check=True)
            subprocess.run([binary],timeout=5,check=True)
