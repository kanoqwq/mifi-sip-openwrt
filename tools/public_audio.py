"""Fetch the pinned, publicly released APK audio inputs."""

import hashlib
from pathlib import Path
from tempfile import NamedTemporaryFile
from time import sleep
from urllib.request import urlopen


RELEASE = 'https://github.com/kanoqwq/mifi-sip-audio-assets/releases/download/audio-r26'
MU300_RELEASE = 'https://github.com/kanoqwq/mifi-sip-audio-assets/releases/download/audio-r29'
V610_RELEASE = 'https://github.com/kanoqwq/mifi-sip-audio-assets/releases/download/audio-r30'
ASSETS = {
    'pro': ('pro-audio-module-candidate-aarch64.tar.gz', 6023895,
            '12c1edb09716d4cdca3f9fce1bdf3cef661a803282c2ac126cd9661be6b45dbc'),
    'agdsp': ('agdsp.bin', 6291456,
              '378ceea78dbf013e10625e71efd6fab487d727e371884ae8daf078da2828b937'),
}
V610_ASSET = ('pro-audio-v610-module-candidate-aarch64.tar.gz', 1625965,
              'e9925638d4dbcde77f68cf5d807f34c3ac9b52d52d9c7d6de54f684258fd66ac')
MU300_ASSETS = {
    '6.18': ('6.18.54', ('mu300-audio-modules-6.18.54-aarch64.tar.gz', 9004896,
                         '2bd085ec161cb63b96ceb1b8678c5955dc58ea8e6d642b18bde0c2b187064909')),
    '7.2': ('7.2.8', ('mu300-audio-modules-7.2.8-aarch64.tar.gz', 9069512,
                       '2ece0d8deb17d357c56031b3564f8cafbf40f7d2a3d3fc5a154996bb7085e27c')),
}


def inputs(profile):
    kernel, asset = MU300_ASSETS[profile]
    shared = {key: (*spec, RELEASE) for key, spec in ASSETS.items()}
    return kernel, {**shared, 'pro_v610': (*V610_ASSET, V610_RELEASE), 'mu300': (*asset, MU300_RELEASE)}


def fetch(cache, name, size, checksum, release=RELEASE):
    cache = Path(cache)
    cache.mkdir(parents=True, exist_ok=True)
    destination = cache / name
    if destination.is_file() and destination.stat().st_size == size:
        if hashlib.sha256(destination.read_bytes()).hexdigest() == checksum:
            return destination
    url = f'{release}/{name}'
    for attempt in range(3):
        try:
            with urlopen(url, timeout=45) as response:
                data = response.read(size + 1)
            break
        except OSError:
            if attempt == 2:
                raise
            sleep(attempt + 1)
    if len(data) != size or hashlib.sha256(data).hexdigest() != checksum:
        raise ValueError(f'Public audio asset failed integrity check: {name}')
    with NamedTemporaryFile(dir=cache, delete=False) as temporary:
        temp_path = Path(temporary.name)
        try:
            temporary.write(data)
            temporary.close()
            temp_path.replace(destination)
        finally:
            temp_path.unlink(missing_ok=True)
    return destination
