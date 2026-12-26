import hashlib
import json
from pathlib import Path
import runpy
import re
import subprocess
import tempfile
import tarfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
PORT=runpy.run_path(str(ROOT/'tools/pro_audio_vendor.py'))


class VendorAudio(unittest.TestCase):
    def test_codec_compact_and_full_bindings_use_device_references(self):
        with tempfile.TemporaryDirectory() as folder:
            binary=str(Path(folder)/'codec-dt-test')
            subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror',
                '-I'+str(ROOT/'native/pro-audio'),str(ROOT/'tests/pro_codec_dt.c'),'-o',binary],check=True)
            subprocess.run([binary],check=True,timeout=10)
        relative='sprd/codec/sprd/ump9650/sprd-codec.c'
        source=(ROOT/'native/pro-audio/vendor'/relative).read_text()
        adapted=PORT['adapt_stack'](relative,PORT['adapt'](relative,source))
        start,end=PORT['function_span'](adapted,'sprd_codec_probe')
        body=adapted[start:end]
        self.assertEqual(body.count('pro_codec_syscon(np,'),5)
        self.assertIn('pro_codec_clock_args(np, args)',body)
        self.assertNotIn('syscon_regmap_lookup_by_phandle(',body)

    def test_dma_power_attachment_starts_suspended_for_explicit_and_sibling_domains(self):
        source=(ROOT/'native/pro-audio/pro_audio_pm.c').read_text()
        code=source[source.index('static int pro_audio_pm_attach_dt('):source.index('MODULE_DESCRIPTION(')]
        with tempfile.TemporaryDirectory() as folder:
            folder=Path(folder)
            (folder/'attach.inc').write_text(code)
            binary=str(folder/'attach-test')
            subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror',
                '-I'+str(folder),str(ROOT/'tests/pro_pm_attach.c'),'-o',binary],check=True)
            subprocess.run([binary],check=True,timeout=5)

    def test_dsp_exchange_without_dma_balances_power_channel_and_failures(self):
        with tempfile.TemporaryDirectory() as folder:
            binary=str(Path(folder)/'dsp-exchange-test')
            subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror',
                '-Wno-unused-parameter','-I'+str(ROOT/'native/pro-audio'),
                str(ROOT/'tests/pro_dsp_exchange.c'),'-o',binary],check=True)
            subprocess.run([binary],check=True,timeout=10)

    def test_boot_register_access_is_temporary_and_preserves_prior_ownership(self):
        with tempfile.TemporaryDirectory() as folder:
            binary=str(Path(folder)/'boot-access-test')
            subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror',
                '-I'+str(ROOT/'native/pro-audio'),str(ROOT/'tests/pro_boot_access.c'),'-o',binary],check=True)
            subprocess.run([binary],check=True,timeout=10)

    def test_card_bootstrap_holds_runtime_power_and_balances_each_failure(self):
        with tempfile.TemporaryDirectory() as folder:
            binary=str(Path(folder)/'bootstrap-test')
            subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror',
                '-Wno-unused-parameter','-I'+str(ROOT/'native/pro-audio'),
                str(ROOT/'tests/pro_card_bootstrap.c'),'-o',binary],check=True)
            subprocess.run([binary],check=True,timeout=10)

    def test_dsp_readback_checks_actual_memory_in_bounded_chunks(self):
        with tempfile.TemporaryDirectory() as folder:
            binary=str(Path(folder)/'checksum-test')
            subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror',
                '-Wno-unused-parameter','-pthread','-I'+str(ROOT/'native/pro-audio'),
                str(ROOT/'tests/pro_agdsp_checksum.c'),'-o',binary],check=True)
            subprocess.run([binary],check=True,timeout=10)

    def registered(self, options):
        vendor=ROOT/'native/pro-audio/vendor'
        names={}
        for p in vendor.rglob('*.c'):
            for match in re.finditer(r'struct platform_driver\s+(\w+)\s*=\s*\{([\s\S]+?)\n\};',p.read_text()):
                name=re.search(r'\.name\s*=\s*"([^"]+)"',match[2])
                if name:names[match[1]]=name[1]
        registrations=[]
        for group in ('codec','platform','dai','machine'):
            path=vendor/'sprd'/group/('audio-'+('card' if group=='machine' else group)+'-base.c')
            source=re.sub(r'^#include.*$','',path.read_text(),flags=re.M)
            output=subprocess.check_output(['cc','-E','-P','-x','c',
                '-D'+'IS_ENABLED(x)=x',*['-DCONFIG_'+x+'=1' for x in options],'-'],input=source,text=True)
            array=re.search(r'struct platform_driver \*\w+\[\] = \{([^}]+)\}',output)
            registrations.extend(names[x] for x in re.findall(r'&(\w+)',array[1]))
        return registrations

    def test_registered_driver_names_are_unique_for_the_built_configuration(self):
        current=self.registered(PORT['STACK_OPTIONS'])
        self.assertEqual(len(current),len(set(current)))
        self.assertEqual(current.count('sprd-pcm-routing'),1)
        # Reproduce the actual prior defect, rather than merely asserting an
        # option string is absent. Both variants register the same driver.
        previous=self.registered((*PORT['STACK_OPTIONS'],'UNISOC_AUDIO_PLAT_ROUTING'))
        self.assertEqual(previous.count('sprd-pcm-routing'),2)

    def test_stack_unwinds_every_registration_failure_in_reverse_order(self):
        with tempfile.TemporaryDirectory() as folder:
            folder=Path(folder)
            entry=(ROOT/'native/pro-audio/pro_audio_stack.c').read_text()
            (folder/'pro_audio_stack_entry_test.inc').write_text(re.sub(r'^#include.*$','',entry,flags=re.M))
            binary=str(folder/'stack-test')
            subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror',
                '-I'+str(folder),str(ROOT/'tests/pro_audio_stack.c'),'-o',binary],check=True)
            subprocess.run([binary],check=True,timeout=10)

    def test_codec_teardown_preserves_consumer_supply_ownership(self):
        with tempfile.TemporaryDirectory() as folder:
            binary=str(Path(folder)/'supply-test')
            subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror',
                '-I'+str(ROOT/'native/pro-audio'),str(ROOT/'tests/pro_supply_refs.c'),'-o',binary],check=True)
            subprocess.run([binary],check=True,timeout=10)

    def test_vendor_snapshot_and_compatibility_inputs(self):
        vendor=ROOT/'native/pro-audio/vendor'
        origin=json.loads((vendor/'ORIGIN.json').read_text())
        for name,row in origin['files'].items():
            p=vendor/name
            self.assertEqual(hashlib.sha256(p.read_bytes()).hexdigest(),row['sha256'])
            updated=PORT['adapt'](name,p.read_text())
            PORT['adapt_stack'](name,updated)
            if name.endswith('agdsp_pd.c'):
                self.assertNotIn('pm_genpd_init(',updated)
                self.assertNotIn('of_genpd_add_provider_simple(',updated)
                self.assertIn('pro_audio_pm_register(',updated)
                self.assertIn('pro_audio_pm_unregister(',updated)
                self.assertIn('goto failed;',updated)

    def test_power_lifecycle_failures_and_duplex_ownership(self):
        with tempfile.TemporaryDirectory() as folder:
            binary=str(Path(folder)/'power-test')
            subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror',
                '-I'+str(ROOT/'native/pro-audio'),str(ROOT/'tests/pro_audio_power.c'),'-o',binary],check=True)
            subprocess.run([binary],check=True,timeout=10)

    def test_short_dsp_writes_are_contiguous_and_bounded(self):
        with tempfile.TemporaryDirectory() as folder:
            binary=str(Path(folder)/'write-test')
            subprocess.run(['cc','-std=gnu11','-Wall','-Wextra',
                '-Wno-unused-parameter','-Wno-sign-compare','-Werror','-pthread',
                '-I'+str(ROOT/'native/pro-audio'),str(ROOT/'tests/pro_agdsp_write.c'),'-o',binary],check=True)
            subprocess.run([binary],check=True,timeout=10)

    def test_changed_stock_api_is_not_silently_ported(self):
        with self.assertRaises(ValueError):
            PORT['adapt']('sprd_audio/agdsp_pd/agdsp_pd.c','/* missing driver */')


class ModuleCandidate(unittest.TestCase):
    def fixture(self, root, failure=''):
        core=root/'pro-audio-core';stage=root/'pro-audio-stack'
        core.mkdir();stage.mkdir()
        magic='6.12.94-u30pro-p1 SMP mod_unload aarch64'
        def row(path, deps):
            path.write_bytes(('fixture '+path.name).encode())
            return {'file':path.name,'sha256':hashlib.sha256(path.read_bytes()).hexdigest(),'depends':deps,'vermagic':magic}
        base=row(stage/'pro_audio_base.ko','snd')
        stack=row(stage/'pro_audio_stack.ko','pro_audio_base')
        snd=row(core/'snd.ko',[])
        if failure=='cycle':snd['depends']=['pro_audio_stack']
        if failure=='missing':base['depends']='unavailable_module'
        if failure=='changed':(stage/'pro_audio_base.ko').write_bytes(b'changed')
        (core/'BUILD.json').write_text(json.dumps({'kernel_release':'6.12.94-u30pro-p1',
            'modules':{'snd':snd},'source_inputs':{}}))
        (stage/'BUILD.json').write_text(json.dumps({'modules':{'pro_audio_base':base,'pro_audio_stack':stack},
            'kernel_build_id':'fixture-build','kernel_abi':'a'*64,'kernel_inputs':{},'source_inputs':{}}))
        return stage

    def test_candidate_is_dependency_closed_and_split_around_dsp_start(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);stage=self.fixture(root)
            archive=PORT['package'](stage,root/'candidate')
            with tarfile.open(archive) as tar:
                record=json.load(tar.extractfile('BUILD.json'))
                self.assertEqual(record['load_order'],['snd','pro_audio_base','pro_audio_stack'])
                self.assertEqual(record['before_dsp'],['snd','pro_audio_base'])
                self.assertEqual(record['after_dsp'],['pro_audio_stack'])
                self.assertFalse(record['hardware_validated'])
                self.assertFalse(record['automatic_loading'])
                for row in record['modules'].values():
                    self.assertEqual(hashlib.sha256(tar.extractfile(row['file']).read()).hexdigest(),row['sha256'])
                self.assertFalse(any(n.startswith(('etc/','usr/')) for n in tar.getnames()))

    def test_broken_module_graph_or_changed_binary_is_not_packaged(self):
        for failure in ('cycle','missing','changed'):
            with self.subTest(failure=failure),tempfile.TemporaryDirectory() as folder:
                root=Path(folder);stage=self.fixture(root,failure)
                with self.assertRaises(ValueError):PORT['package'](stage,root/'candidate')


if __name__=='__main__':unittest.main()
