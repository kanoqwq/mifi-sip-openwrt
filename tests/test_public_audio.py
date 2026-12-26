"""Check that public APK inputs are verified before use."""

import hashlib
import io
from pathlib import Path
import runpy
import tempfile
import unittest
from unittest.mock import Mock, patch


fetch = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'tools/public_audio.py'))['fetch']


class PublicAudio(unittest.TestCase):
    def test_bad_cache_is_replaced_and_valid_cache_is_reused(self):
        wanted = b'valid'
        digest = hashlib.sha256(wanted).hexdigest()
        with tempfile.TemporaryDirectory() as folder:
            cache = Path(folder)
            asset = cache / 'agdsp.bin'
            asset.write_bytes(b'wrong')
            download = Mock(return_value=io.BytesIO(wanted))
            with patch.dict(fetch.__globals__, urlopen=download):
                self.assertEqual(fetch(cache, asset.name, len(wanted), digest), asset)
                self.assertEqual(fetch(cache, asset.name, len(wanted), digest), asset)
            self.assertEqual(asset.read_bytes(), wanted)
            download.assert_called_once()

    def test_wrong_download_is_not_cached(self):
        wanted = b'valid'
        digest = hashlib.sha256(wanted).hexdigest()
        with tempfile.TemporaryDirectory() as folder:
            cache = Path(folder)
            with patch.dict(fetch.__globals__, urlopen=Mock(return_value=io.BytesIO(b'wrong'))):
                with self.assertRaisesRegex(ValueError, 'integrity check'):
                    fetch(cache, 'agdsp.bin', len(wanted), digest)
            self.assertEqual(list(cache.iterdir()), [])
