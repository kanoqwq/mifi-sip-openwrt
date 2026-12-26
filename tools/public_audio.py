"""Fetch the pinned, publicly released APK audio inputs."""

import hashlib
from pathlib import Path
from tempfile import NamedTemporaryFile
from time import sleep
from urllib.request import urlopen


RELEASE = 'https://github.com/kanoqwq/mifi-sip-audio-assets/releases/download/audio-r26'
ASSETS = {
    'pro': ('pro-audio-module-candidate-aarch64.tar.gz', 6023895,
            '12c1edb09716d4cdca3f9fce1bdf3cef661a803282c2ac126cd9661be6b45dbc'),
    'mu300': ('mu300-audio-module-candidate-aarch64.tar.gz', 8402675,
              '1d6a93459adf564a14cc3ef82043894fecf8f66c8ca8964aa1c9fe178916cb98'),
    'agdsp': ('agdsp.bin', 6291456,
              '378ceea78dbf013e10625e71efd6fab487d727e371884ae8daf078da2828b937'),
}


def fetch(cache, name, size, checksum):
    cache = Path(cache)
    cache.mkdir(parents=True, exist_ok=True)
    destination = cache / name
    if destination.is_file() and destination.stat().st_size == size:
        if hashlib.sha256(destination.read_bytes()).hexdigest() == checksum:
            return destination
    url = f'{RELEASE}/{name}'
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
