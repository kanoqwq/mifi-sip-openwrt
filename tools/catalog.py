#!/usr/bin/env python3
"""Build the LuCI catalog without requiring a local firmware source tree."""
import argparse
import ast
from collections import Counter
import json
from pathlib import Path
import re
import runpy
import tempfile

compile_po = runpy.run_path(str(Path(__file__).with_name('compile_po.py')))['compile_po']

ROOT = Path(__file__).resolve().parents[1]
LANGUAGES = {'zh_Hans': 'zh-cn', 'en': 'en', 'tr': 'tr'}


def required_messages(root=ROOT):
    # The SDK prepares the same tracked assets as root/, without the OpenWrt
    # package directory around them. Validate both build entry points.
    assets = root / 'openwrt/root'
    if not assets.is_dir():
        assets = root / 'root'
    resources = assets / 'www/luci-static/resources'
    paths = list((resources / 'view/e5-sip').glob('*.js')) + list((resources / 'e5-sip').glob('*.js'))
    required = set()
    literal = re.compile(r'''\b_\(\s*((?:'(?:[^'\\]|\\.)*')|(?:"(?:[^"\\]|\\.)*"))\s*\)''')
    for path in paths:
        required.update(ast.literal_eval(match.group(1)) for match in literal.finditer(path.read_text(encoding='utf-8')))
    for path in (assets / 'usr/share/luci/menu.d').glob('*.json'):
        for entry in json.loads(path.read_text(encoding='utf-8')).values():
            if entry.get('title'):
                required.add(entry['title'])
    return required


def load_catalogs(root=ROOT):
    catalogs = {language: json.loads((root / 'po' / (language + '.json')).read_text(encoding='utf-8'))
                for language in LANGUAGES}
    required = required_messages(root)
    keys = set(catalogs['en'])
    placeholders = lambda value: Counter(re.findall(r'%(?:\d+\$)?[-+ #0]*\d*(?:\.\d+)?[sdifh]', value))
    for language, entries in catalogs.items():
        if set(entries) != keys or required - entries.keys():
            raise ValueError('Incomplete ' + language + ' translations: missing=' + repr(sorted((keys | required) - entries.keys())) + ', extra=' + repr(sorted(entries.keys() - keys)))
        for key, value in entries.items():
            if not isinstance(value, str) or not value.strip() or '\ufffd' in value:
                raise ValueError('Invalid ' + language + ' translation: ' + key)
            if placeholders(key) != placeholders(value):
                raise ValueError('Changed ' + language + ' placeholders: ' + key)
            if language == 'en' and key != value:
                raise ValueError('English catalog must preserve source messages: ' + key)
    return catalogs

def write_catalog(destination, language='zh_Hans', entries=None):
    if language not in LANGUAGES:
        raise ValueError('Unsupported catalog language: ' + language)
    if entries is None:
        entries = load_catalogs()[language]
    destination = Path(destination)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='e5-sip-catalog-', dir=destination.parent) as temp:
        source = Path(temp) / 'messages.po'
        source.write_text(''.join('msgid ' + json.dumps(key, ensure_ascii=False) + '\nmsgstr ' +
                                  json.dumps(value, ensure_ascii=False) + '\n\n'
                                  for key, value in entries.items()), encoding='utf-8')
        data = compile_po(source)
        if data == b'\0\0\0\0':
            # Match po2lmo: no identity-only archive. Some native LMO readers
            # cannot safely search a zero-entry archive. English uses source.
            destination.unlink(missing_ok=True)
        else:
            destination.write_bytes(data)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--language', choices=LANGUAGES, default='zh_Hans')
    args = parser.parse_args()
    write_catalog(args.output, args.language)
