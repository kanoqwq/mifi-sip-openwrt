"""MU300 snapshot/build boundary checks; no hardware or kernel compiler."""
import hashlib
import json
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]

class MU300AudioInputs(unittest.TestCase):
    def test_all_imported_vendor_bytes_match_the_reviewed_history(self):
        base=ROOT/'native/mu300-audio'
        record=json.loads((base/'PROVENANCE.json').read_text())
        self.assertEqual(record['commit'],'c760e49e28e872cc0a51a656f36206cecaaf091f')
        actual={p.relative_to(base/'vendor').as_posix():hashlib.sha256(p.read_bytes()).hexdigest()
            for p in (base/'vendor').rglob('*') if p.is_file()}
        self.assertEqual(actual,record['files'])

    def test_build_mounts_original_kernel_and_firmware_artifacts_read_only(self):
        text=(ROOT/'tools/mu300_audio.py').read_text()
        self.assertIn("layout['volume']+':/src:ro'",text)
        self.assertIn("str(artifact)+':/artifact:ro'",text)
        compiler=(ROOT/'tools/mu300_audio_compile.py').read_text()
        for prohibited in ('modules_prepare','olddefconfig','KBUILD_MODPOST_WARN=1','insmod','modprobe'):
            self.assertNotIn(prohibited,compiler)
        self.assertIn("sha(Path('/artifact/Image'))",compiler)
        self.assertIn("'hardware_validated':False",compiler)

if __name__=='__main__':unittest.main()
