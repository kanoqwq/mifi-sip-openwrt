"""Probe packaging only: fake bytes, no kernel build or device access."""
import hashlib
import fcntl
import json
from pathlib import Path
import runpy
import tarfile
import tempfile
import unittest
from unittest import mock

MODULE=runpy.run_path(str(Path(__file__).resolve().parents[1]/'tools/pro_audio_core.py'))
PACKAGE=MODULE['package']


class CoreProbePackage(unittest.TestCase):
    def fixture(self, root):
        stage=root/'stage';(stage/'core').mkdir(parents=True)
        data=b'fixture only, not a kernel module';(stage/'core/snd.ko').write_bytes(data)
        record={'hardware_validated':False,'load_order':['snd'],
                'modules':{'snd':{'file':'core/snd.ko','sha256':hashlib.sha256(data).hexdigest()}}}
        (stage/'BUILD.json').write_text(json.dumps(record))
        return stage

    def test_archived_paths_and_hashes_match_manifest_without_install_hooks(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);stage=self.fixture(root)
            archive=PACKAGE(stage,root/'output')
            with tarfile.open(archive) as tar:
                record=json.load(tar.extractfile('BUILD.json'))
                self.assertFalse(record['hardware_validated'])
                for row in record['modules'].values():
                    self.assertEqual(hashlib.sha256(tar.extractfile(row['file']).read()).hexdigest(),row['sha256'])
                self.assertEqual(sorted(tar.getnames()),['BUILD.json','modules/snd.ko'])

    def test_changed_module_or_escaping_path_is_rejected(self):
        for escape in (False,True):
            with tempfile.TemporaryDirectory() as folder:
                root=Path(folder);stage=self.fixture(root)
                if escape:
                    p=stage/'BUILD.json';record=json.loads(p.read_text())
                    record['modules']['snd']['file']='../outside.ko';p.write_text(json.dumps(record))
                else:(stage/'core/snd.ko').write_bytes(b'changed after compile')
                with self.assertRaises(ValueError):PACKAGE(stage,root/'output')


class WorkspaceLock(unittest.TestCase):
    def test_lock_covers_input_inspection_and_releases_after_failure(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);(root/'locks').mkdir()
            def inspect(*args):
                with (root/'locks/openwrt-release.lock').open('a+') as contender:
                    with self.assertRaises(BlockingIOError):
                        fcntl.flock(contender,fcntl.LOCK_EX|fcntl.LOCK_NB)
                raise RuntimeError('fixture compile failed')
            with mock.patch.dict(MODULE['build'].__globals__, {'_build_locked':inspect}):
                with self.assertRaisesRegex(RuntimeError,'fixture compile failed'):
                    MODULE['build'](root,None)
            with (root/'locks/openwrt-release.lock').open('a+') as after:
                fcntl.flock(after,fcntl.LOCK_EX|fcntl.LOCK_NB)


if __name__=='__main__':unittest.main()
