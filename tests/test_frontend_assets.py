import hashlib
import json
import runpy
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MODULE = runpy.run_path(str(ROOT / 'tools/frontend_assets.py'))
STYLE, UI = MODULE['STYLE'], MODULE['UI']


class FrontendAssets(unittest.TestCase):
    def test_css_changes_get_a_new_url_without_mutating_sources(self):
        files = {name: (ROOT / 'openwrt/root' / name).read_bytes() for name in (STYLE, UI)}
        original = dict(files)
        built = MODULE['prepare'](files)
        digest = hashlib.sha256(files[STYLE]).hexdigest().encode()
        self.assertIn(b'?v=' + digest, built[UI])
        self.assertNotIn(MODULE['TOKEN'], built[UI])
        self.assertEqual(files, original)
        self.assertEqual(MODULE['prepare'](files), built)
        files[STYLE] += b'\n/* Changed stylesheet */\n'
        self.assertNotEqual(MODULE['prepare'](files)[UI], built[UI])

    def test_sdk_and_local_package_paths_stamp_identical_bytes(self):
        files = {name: (ROOT / 'openwrt/root' / name).read_bytes() for name in (STYLE, UI)}
        with tempfile.TemporaryDirectory() as tmp:
            for name, data in files.items():
                path = Path(tmp) / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
            subprocess.run([sys.executable, str(ROOT / 'tools/frontend_assets.py'), tmp], check=True)
            self.assertEqual((Path(tmp) / UI).read_bytes(), MODULE['prepare'](files)[UI])
            self.assertEqual((Path(tmp) / STYLE).read_bytes(), files[STYLE])

    def test_every_plugin_page_uses_the_shared_stylesheet(self):
        for page in (ROOT / 'openwrt/root/www/luci-static/resources/view/e5-sip').glob('*.js'):
            with self.subTest(page=page.name):
                text = page.read_text(encoding='utf-8')
                self.assertIn('sipui.stylesheet()', text)
                self.assertNotIn('e5-sip/style.css', text)

    def test_open_api_is_the_last_plugin_menu(self):
        menu = json.loads((ROOT / 'openwrt/root/usr/share/luci/menu.d/luci-app-e5-sip.json').read_text(encoding='utf-8'))
        pages = {name: value for name, value in menu.items() if name.startswith('admin/services/e5-sip/')}
        ordered = sorted(pages, key=lambda name: pages[name]['order'])
        self.assertEqual(ordered[-1], 'admin/services/e5-sip/api')
        self.assertGreater(pages[ordered[-1]]['order'], max(pages[name]['order'] for name in ordered[:-1]))
