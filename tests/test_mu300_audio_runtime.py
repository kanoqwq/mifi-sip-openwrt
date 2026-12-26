"""Audio-loader preflight tests: fixtures only, no module/device access."""
import importlib.util
import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest import mock

SOURCE = Path(__file__).resolve().parents[1] / 'tools/mu300_audio_runtime.py'
spec = importlib.util.spec_from_file_location('audio_runtime', SOURCE)
trial = importlib.util.module_from_spec(spec)
spec.loader.exec_module(trial)


class AudioPreflight(unittest.TestCase):
    def test_upgrade_adopts_current_boot_record_without_restarting_live_dsp(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);legacy=root/'mu300-trial-state.json';current=root/'mu300-audio.json'
            old={'boot_id':'same-boot','initialized':True,'owned_modules':['loaded-driver']}
            legacy.write_text(json.dumps(old))
            state=trial.load_state(current,'same-boot',legacy)
            pcm=root/'proc/asound/pcm';pcm.parent.mkdir(parents=True)
            pcm.write_text('04-05: FE_ST_VOICE : playback 1 : capture 1\n04-53: FE_ST_VOICE_PCM_P : playback 1\n04-16: FE_ST_DUMP : capture 1\n')
            with mock.patch.object(trial,'wake_existing',side_effect=AssertionError('must not touch live DSP')):
                self.assertTrue(trial.try_adopt(root,state,current))
            self.assertTrue(json.loads(current.read_text())['initialized'])
            self.assertEqual(json.loads(current.read_text())['owned_modules'],['loaded-driver'])
            self.assertEqual(json.loads(legacy.read_text()),old)

    def test_new_state_is_authoritative_and_old_boot_is_never_reused(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);legacy=root/'legacy.json';current=root/'current.json'
            legacy.write_text(json.dumps({'boot_id':'same-boot','initialized':True}))
            current.write_text(json.dumps({'boot_id':'same-boot','initialized':False}))
            self.assertFalse(trial.load_state(current,'same-boot',legacy)['initialized'])
            self.assertEqual(trial.load_state(current,'new-boot',legacy),
                             {'boot_id':'new-boot','owned_modules':[],'initialized':False})
            current.unlink()
            self.assertFalse(trial.load_state(current,'new-boot',legacy)['initialized'])

    def test_requires_actual_reservation_not_just_system_ram(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            files = {
                'proc/device-tree/compatible': b'sprd,ums9620\0',
                'etc/mu300/release.json': b'{"profile":"mu300"}',
                'proc/device-tree/audio-mem-mgr/sprd,ddr32-dma': struct.pack('>II', 0xaf700000, 0x200000),
                'proc/device-tree/audio-mem-mgr/sprd,cmdaddr': struct.pack('>II', 0xaf980000, 0x400),
                'proc/iomem': b'80000000-bfffffff : System RAM\n',
            }
            for path, raw in files.items():
                target = root / path
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(raw)
            with self.assertRaisesRegex(ValueError, 'not reserved'):
                trial.layout(root, 6 << 20)
            (root / 'proc/iomem').write_text('af700000-af9fffff : reserved\nafa00000-afffffff : reserved\n')
            self.assertEqual(trial.layout(root, 6 << 20), [(0xaf700000, 0x300000), (0xafa00000, 0x600000)])
            (root / 'etc/mu300/release.json').write_text('{"profile":"e5"}')
            with self.assertRaisesRegex(ValueError, 'MU300 installation'):
                trial.layout(root, 6 << 20)

    def test_dsp_descriptor_checks_full_struct_before_writing(self):
        raw = b'agdsp'.ljust(32, b'\0') + struct.pack('<II', 0xafa00000, 0x600000)
        trial.descriptor(raw, 0xafa00000, 0x600000)
        for wrong in (raw[:-1], raw.replace(b'agdsp', b'wrong'), raw[:32] + struct.pack('<II', 0xafa01000, 0x600000)):
            with self.assertRaisesRegex(ValueError, 'descriptor'):
                trial.descriptor(wrong, 0xafa00000, 0x600000)

    def test_release_labels_never_override_live_compatibility_or_file_integrity(self):
        with tempfile.TemporaryDirectory() as directory:
            assets = Path(directory)
            (assets / 'driver.ko').write_bytes(b'fixture module')
            (assets / 'agdsp.bin').write_bytes(b'fixture firmware')
            record = dict(kernel_release='fixture-kernel', load_order=['driver'],
                          modules=dict(driver=dict(file='driver.ko', sha256=trial.digest(assets / 'driver.ko'))))
            (assets / 'BUILD.json').write_text(json.dumps(record))
            (assets / 'TRIAL.json').write_text(json.dumps(dict(firmware_sha256=trial.digest(assets / 'agdsp.bin'))))
            trial.inputs(assets, 'fixture-kernel')
            trial.inputs(assets, 'another-kernel')
            (assets / 'driver.ko').write_bytes(b'tampered')
            with self.assertRaisesRegex(ValueError, 'integrity'):
                trial.inputs(assets, 'fixture-kernel')
            trial.inputs(assets, 'different-again', loaded={'driver'})

    def test_adopt_existing_audio_needs_no_bundle_or_plugin_owned_modules(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            pcm=root/'proc/asound/pcm';pcm.parent.mkdir(parents=True)
            pcm.write_text('04-05: FE_ST_VOICE : playback 1 : capture 1\n04-53: FE_ST_VOICE_PCM_P : playback 1\n04-16: FE_ST_DUMP : capture 1\n')
            path=root/'state.json'
            state={'boot_id':'current','owned_modules':[],'initialized':False}
            with mock.patch.object(trial,'wake_existing') as wake:
                self.assertTrue(trial.try_adopt(root,state,path))
                wake.assert_called_once_with(4)
            self.assertTrue(json.loads(path.read_text())['initialized'])
            state['manifest_sha256']='metadata may change freely'
            with mock.patch.object(trial,'wake_existing',side_effect=AssertionError('reset a working DSP')):
                self.assertTrue(trial.try_adopt(root,state,path))


if __name__ == '__main__':
    unittest.main()
