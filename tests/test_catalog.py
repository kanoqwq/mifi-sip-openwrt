import json
from pathlib import Path
import runpy
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
compiler=runpy.run_path(str(ROOT/'tools/compile_po.py'))
catalog=runpy.run_path(str(ROOT/'tools/catalog.py'))


def lmo_lookup(raw, key):
    offset=struct.unpack('!I',raw[-4:])[0]
    for pos in range(offset,len(raw)-4,16):
        hashed,plural,start,length=struct.unpack('!IIII',raw[pos:pos+16])
        if hashed==compiler['sfh'](key):
            return raw[start:start+length].decode('utf-8')
    return key

class Catalog(unittest.TestCase):
    def test_all_languages_cover_pages_menus_and_shared_player(self):
        messages=catalog['load_catalogs']()
        self.assertEqual(set(messages),{'zh_Hans','en','tr'})
        self.assertGreater(len(catalog['required_messages']()),350)
        for language,entries in messages.items():
            self.assertIn('Call recordings',entries)
            self.assertIn('Delay after answering (ms)',entries)
            self.assertIn('Playback speed',entries)
            self.assertIn('The local audio library could not be loaded. Refresh the page and try again.',entries)
            with tempfile.TemporaryDirectory() as temporary:
                target=Path(temporary)/('e5-sip.'+catalog['LANGUAGES'][language]+'.lmo')
                catalog['write_catalog'](target,language,entries)
                if language=='en':
                    self.assertFalse(target.exists())
                    self.assertTrue(all(k==v for k,v in entries.items()))
                    continue
                for key,value in entries.items():
                    self.assertEqual(lmo_lookup(target.read_bytes(),key),value,(language,key))

    def test_turkish_characters_and_english_source_fallback(self):
        with tempfile.TemporaryDirectory() as temporary:
            target=Path(temporary)/'tr.lmo'
            catalog['write_catalog'](target,'tr')
            self.assertEqual(lmo_lookup(target.read_bytes(),'SIP gateway'),'SIP ağ geçidi')
            self.assertEqual(lmo_lookup(target.read_bytes(),'Call recordings'),'Arama kayıtları')
            self.assertEqual(lmo_lookup(target.read_bytes(),'Wait after answering before playing the greeting. Default: 500 ms; range: 0–10000 ms.'),'Yanıtladıktan sonra karşılama sesini çalmadan önce bekleyin. Varsayılan: 500 ms; aralık: 0–10000 ms.')
            catalog['write_catalog'](target,'en')
            self.assertFalse(target.exists(),'identity-only catalog was left behind')

    def test_missing_empty_or_corrupted_translation_stops_packaging(self):
        for failure in ['missing','extra','blank','replacement','english','format']:
            with self.subTest(failure=failure),tempfile.TemporaryDirectory() as temporary:
                root=Path(temporary);(root/'po').mkdir()
                messages=catalog['load_catalogs']()
                if failure=='missing':messages['tr'].pop('Voicemail')
                if failure=='extra':messages['tr']['unexpected']='x'
                if failure=='blank':messages['tr']['Voicemail']=' '
                if failure=='replacement':messages['tr']['Voicemail']='\ufffd'
                if failure=='english':messages['en']['Voicemail']='wrong'
                if failure=='format':
                    for language in messages:messages[language]['Count: %d']='Adet: %s' if language=='tr' else 'Count: %d'
                for language,entries in messages.items():(root/'po'/(language+'.json')).write_text(json.dumps(entries),encoding='utf-8')
                with self.assertRaises(ValueError):catalog['load_catalogs'](root)

    def test_extraction_handles_quotes_escapes_and_menu_only_titles(self):
        with tempfile.TemporaryDirectory() as temporary:
            root=Path(temporary);js=root/'openwrt/root/www/luci-static/resources/e5-sip/test.js';js.parent.mkdir(parents=True)
            js.write_text('''_('It\\'s ready'); _("Double quotes"); _('Unicode…');''',encoding='utf-8')
            menu=root/'openwrt/root/usr/share/luci/menu.d/fixture.json';menu.parent.mkdir(parents=True)
            menu.write_text('{"admin/example":{"title":"Only in menu"}}',encoding='utf-8')
            self.assertEqual(catalog['required_messages'](root),{"It's ready",'Double quotes','Unicode…','Only in menu'})
            (root/'openwrt/root').rename(root/'root')
            self.assertEqual(catalog['required_messages'](root),{"It's ready",'Double quotes','Unicode…','Only in menu'})

    def test_sdk_recipe_compiles_and_installs_all_languages(self):
        recipe=(ROOT/'openwrt/Makefile').read_text(encoding='utf-8')
        compile_recipe=recipe.split('define Build/Compile',1)[1].split('endef',1)[0]
        install_recipe=recipe.split('define Package/e5-sip-gateway/install',1)[1].split('endef',1)[0]
        for code in catalog['LANGUAGES'].values():
            self.assertIn('e5-sip.'+code+'.lmo',compile_recipe)
            if code!='en':self.assertIn('e5-sip.'+code+'.lmo',install_recipe)
        self.assertNotIn('e5-sip.en.lmo',install_recipe)

    def test_utf8_key_matches_luci_reference_hash(self):
        # Golden result from OpenWrt's po2lmo/lmo.c, including UTF-8 ellipsis.
        self.assertEqual(compiler['sfh']('Saving settings…'),2200012837)

    def test_catalog_matches_official_compiler_when_available(self):
        binary=shutil.which('po2lmo')
        if not binary:self.skipTest('Optional official comparison tool is not installed')
        for language,messages in catalog['load_catalogs']().items():
            with self.subTest(language=language),tempfile.TemporaryDirectory() as temporary:
                source=Path(temporary)/'source.po';target=Path(temporary)/'official.lmo'
                source.write_text(''.join('msgid '+json.dumps(k,ensure_ascii=False)+'\nmsgstr '+json.dumps(v,ensure_ascii=False)+'\n\n' for k,v in messages.items()),encoding='utf-8')
                subprocess.run([binary,str(source),str(target)],check=True)
                if language=='en' and not target.exists():
                    # Official po2lmo removes all-identity catalogs: English
                    # uses the source; never install an empty native archive.
                    self.assertTrue(all(k==v for k,v in messages.items()))
                    self.assertEqual(compiler['compile_po'](source),b'\0\0\0\0')
                else:
                    self.assertEqual(compiler['compile_po'](source),target.read_bytes())

if __name__=='__main__':unittest.main()
