import hashlib
import io
import json
from pathlib import Path
import runpy
import tarfile
import tempfile
import unittest

MODULE=runpy.run_path(str(Path(__file__).resolve().parents[1]/'tools/mu300_payload.py'))


class MU300Payload(unittest.TestCase):
    def test_packages_donor_dsp_modules_and_attribution_without_runtime_data(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);candidate=root/'candidate.tar.gz';firmware=root/'agdsp.bin'
            firmware.write_bytes(b'dsp!'*1024)
            code=b'fixture module'
            record={'format':1,'kernel_release':'arbitrary-label','load_order':['driver'],
                    'modules':{'driver':{'file':'modules/driver.ko','sha256':hashlib.sha256(code).hexdigest()}}}
            with tarfile.open(candidate,'w:gz') as archive:
                for name,data in {'BUILD.json':json.dumps(record).encode(),'modules/driver.ko':code,
                                  'licenses/GPL-2.0':b'license','source/driver.c':b'source'}.items():
                    info=tarfile.TarInfo(name);info.size=len(data);archive.addfile(info,io.BytesIO(data))
            files=MODULE['payload'](candidate,firmware);prefix=MODULE['PREFIX']
            self.assertEqual(files[prefix+'agdsp.bin'],firmware.read_bytes())
            self.assertIn(prefix+'licenses/GPL-2.0',files)
            self.assertIn(prefix+'source/driver.c',files)
            self.assertTrue(all(name.startswith(prefix) for name in files))
            receipt=json.loads(files[prefix+'FIRMWARE.json'])
            self.assertEqual(receipt['firmware_sha256'],hashlib.sha256(firmware.read_bytes()).hexdigest())
            firmware.write_bytes(b'bad size')
            with self.assertRaisesRegex(ValueError,'page aligned'):MODULE['payload'](candidate,firmware)


if __name__=='__main__':unittest.main()
