"""Stamp the shared stylesheet URL in package staging, never in the checkout."""
import argparse
import hashlib
from pathlib import Path

RESOURCES = 'www/luci-static/resources/'
STYLE = RESOURCES + 'e5-sip/style.css'
UI = RESOURCES + 'e5-sip/ui.js'
TOKEN = b'__E5_SIP_STYLE_DIGEST__'


def prepare(files):
    result = dict(files)
    digest = hashlib.sha256(result[STYLE]).hexdigest().encode()
    source = result[UI]
    if source.count(TOKEN) != 1:
        raise ValueError('Missing shared stylesheet build token')
    result[UI] = source.replace(TOKEN, digest)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', type=Path, help='SDK package staging root')
    root = parser.parse_args().root
    files = {name: (root / name).read_bytes() for name in (STYLE, UI)}
    (root / UI).write_bytes(prepare(files)[UI])


if __name__ == '__main__':
    main()
