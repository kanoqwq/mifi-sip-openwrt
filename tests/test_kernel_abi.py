import json
from pathlib import Path
import runpy
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
ABI = runpy.run_path(str(ROOT / 'tools/kernel_abi.py'))


class KernelABI(unittest.TestCase):
    def test_receipt_changes_only_for_actual_interface_inputs(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory)
            source, objects = base / 'source', base / 'objects'
            paths = [source/'include/linux/device.h', source/'arch/arm64/include/asm/io.h',
                     objects/'include/generated/autoconf.h', objects/'arch/arm64/include/generated/asm/types.h',
                     objects/'.config', objects/'Module.symvers']
            for path in paths:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text('fixture ABI\n')
            original = ABI['identity'](source, objects)
            (source/'implementation.c').write_text('new implementation, same interface')
            (objects/'include/generated/compile.h').write_text('new compiler build identity')
            (objects/'include/generated/utsversion.h').write_text('new build time')
            self.assertEqual(ABI['identity'](source, objects), original)
            for path in paths:
                before = path.read_bytes()
                path.write_bytes(before + b'changed interface\n')
                self.assertNotEqual(ABI['identity'](source, objects), original, str(path))
                path.write_bytes(before)
            self.assertEqual(ABI['identity'](source, objects), original)

    def test_missing_exports_or_config_cannot_produce_a_valid_receipt(self):
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaises((FileNotFoundError, ValueError)):
                ABI['identity'](Path(directory), Path(directory))


if __name__ == '__main__':
    unittest.main()
