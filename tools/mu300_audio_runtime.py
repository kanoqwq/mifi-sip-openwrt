#!/usr/bin/env python3
"""Plugin-owned MU300 audio startup after an actual RAM reservation.

Adopts usable audio first, otherwise loads the bundled modules and DSP.
Never flashes partitions, calls AT or answers a call.
"""
import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import time


class AudioError(ValueError):
    def __init__(self, code, detail):
        super().__init__(detail)
        self.code = 'mu300_audio_' + code


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def platform_check(root):
    dt = root / 'proc/device-tree'
    if b'sprd,ums9620' not in (dt / 'compatible').read_bytes().split(b'\0'):
        raise AudioError('board_mismatch', 'Not an UMS9620 device tree')
    release = root / 'etc/mu300/release.json'
    try:
        profile = json.loads(release.read_text()).get('profile')
    except (FileNotFoundError, ValueError):
        profile = None
    clients = all((root / ('opt/mu300/bin/' + name)).is_file() for name in ('mu300-at', 'mu300-sms'))
    if (root / 'etc/e5/device-profile').exists() or profile == 'e5' or not (profile == 'mu300' or clients):
        raise AudioError('board_mismatch', 'Not a MU300 installation')


def layout(root, image_size):
    platform_check(root)
    dt = root / 'proc/device-tree'
    try:
        base, size = struct.unpack('>II', (dt / 'audio-mem-mgr/sprd,ddr32-dma').read_bytes())
        command, length = struct.unpack('>II', (dt / 'audio-mem-mgr/sprd,cmdaddr').read_bytes())
    except (FileNotFoundError, struct.error) as error:
        raise AudioError('memory_layout_missing', str(error)) from error
    end = (command + length + (1 << 20) - 1) & ~((1 << 20) - 1)
    if not base or not size or not length or command < base + size or not 0 < end - base <= 16 << 20:
        raise AudioError('memory_layout_missing', 'Unrecognized audio DDR/command layout')
    if image_size <= 0 or image_size % 4096 or end + image_size > 1 << 32:
        raise ValueError('DSP image does not fit a page-aligned DDR32 region')
    regions = [(base, end - base), (end, image_size)]
    memory = (root / 'proc/iomem').read_text()
    for start, size in regions:
        cursor = start
        while cursor < start + size:
            next_cursor = cursor
            for line in memory.splitlines():
                match = re.fullmatch(r'\s*([0-9a-fA-F]+)-([0-9a-fA-F]+)\s*:\s*reserved\s*', line)
                if match:
                    a, b = (int(v, 16) for v in match.groups())
                    if a <= cursor <= b:
                        next_cursor = max(next_cursor, b + 1)
            if next_cursor == cursor:
                raise AudioError('memory_not_reserved', 'Audio DDR is not reserved; do not load audio modules')
            cursor = next_cursor
    return regions


def inputs(assets, release=None, loaded=()):
    manifest = assets / 'BUILD.json'
    try:
        record = json.loads(manifest.read_text())
    except FileNotFoundError as error:
        raise AudioError('bundle_missing', str(error)) from error
    for name in record['load_order']:
        if name in loaded:
            continue
        row = record['modules'][name]
        path = (assets / row['file']).resolve()
        if not path.is_relative_to(assets.resolve()) or digest(path) != row['sha256']:
            raise AudioError('asset_integrity_failed', 'Module file failed integrity check: ' + name)
    firmware = assets / 'agdsp.bin'
    if not firmware.is_file():
        raise AudioError('firmware_missing', str(firmware))
    receipt = assets / 'FIRMWARE.json'
    if not receipt.exists():
        receipt = assets / 'TRIAL.json'  # Older manually installed bundles.
    if receipt.exists() and digest(firmware) != json.loads(receipt.read_text())['firmware_sha256']:
        raise AudioError('asset_integrity_failed', 'DSP sample integrity check failed')
    return record, firmware


def descriptor(raw, base, size):
    if len(raw) != 40 or raw[:32].rstrip(b'\0') != b'agdsp' or struct.unpack_from('<II', raw, 32) != (base, size):
        raise AudioError('dsp_descriptor_mismatch', 'DSP boot descriptor does not match reserved image region')


def save(path, state):
    temp = path.with_suffix('.new')
    with temp.open('w') as stream:
        os.chmod(temp, 0o600)
        json.dump(state, stream)
        stream.flush()
        os.fsync(stream.fileno())
    temp.replace(path)


def pcm_card(root):
    required = {'FE_ST_VOICE': ('playback', 'capture'), 'FE_ST_VOICE_PCM_P': ('playback',), 'FE_ST_DUMP': ('capture',)}
    found = {}
    for line in (root / 'proc/asound/pcm').read_text().splitlines():
        fields = line.split(':', 2)
        if len(fields) != 3 or not fields[1].split():
            continue
        name = fields[1].split()[0]
        if name not in required:
            continue
        if name in found or any(direction not in fields[2] for direction in required[name]):
            raise ValueError('Ambiguous or incomplete voice PCM endpoint')
        found[name] = int(fields[0].strip().split('-')[0])
    if len(found) != len(required) or len(set(found.values())) != 1:
        raise ValueError('Voice PCM endpoints missing or on different cards')
    return next(iter(found.values()))


def wake_existing(card):
    # Reuse the driver's actual wake handshake, then restore the previous hold.
    # No scene/route changes, DSP reset, image reload or modem access.
    ident = bytearray(64)
    struct.pack_into('<i', ident, 4, 2)
    name = b'agdsp_access_en'
    ident[16:16+len(name)] = name
    with open('/dev/snd/controlC' + str(card), 'r+b', buffering=0) as control:
        info = bytearray(272); info[:64] = ident
        fcntl.ioctl(control, (3 << 30) | (272 << 16) | (ord('U') << 8) | 0x11, info, True)
        kind, access, count = struct.unpack_from('<III', info, 64)
        if kind != 1 or count != 1 or access & 3 != 3:
            raise ValueError('DSP wake control does not provide the required boolean interface')
        value = bytearray(1224); value[:64] = info[:64]
        fcntl.ioctl(control, (3 << 30) | (1224 << 16) | (ord('U') << 8) | 0x12, value, True)
        previous = struct.unpack_from('<q', value, 72)[0]
        if previous not in (0, 1):
            raise ValueError('Invalid DSP wake state')
        try:
            struct.pack_into('<q', value, 72, 1)
            fcntl.ioctl(control, (3 << 30) | (1224 << 16) | (ord('U') << 8) | 0x13, value, True)
        finally:
            struct.pack_into('<q', value, 72, previous)
            fcntl.ioctl(control, (3 << 30) | (1224 << 16) | (ord('U') << 8) | 0x13, value, True)


def try_adopt(root, state, state_path):
    try:
        card = pcm_card(root)
    except (FileNotFoundError, ValueError):
        return False
    if not state.get('initialized'):
        try:
            wake_existing(card)
        except OSError:
            return False
    state.update(initialized=True, adopted_existing=True)
    state.setdefault('owned_modules', [])
    save(state_path, state)
    return True


def load_state(path, boot, legacy=Path('/run/e5-sip/mu300-trial-state.json')):
    # Preserve a running DSP across an upgrade without repeating its wake or
    # image startup. A new-format record is authoritative when both exist.
    source = path if path.exists() else legacy
    state = json.loads(source.read_text()) if source.exists() else {}
    if state.get('boot_id') != boot:
        return dict(boot_id=boot, owned_modules=[], initialized=False)
    return state


def start_dsp(driver, firmware, region):
    try:
        descriptor((driver / 'ldinfo').read_bytes(), *region)
        with (driver / 'stop').open('wb', buffering=0) as stream:
            if stream.write(b'1') != 1:
                raise OSError('Short DSP stop write')
        with firmware.open('rb') as source, (driver / 'agdsp').open('wb', buffering=0) as target:
            while chunk := source.read(4096):
                if target.write(chunk) != len(chunk):
                    raise OSError('Short DSP image write')
        with (driver / 'start').open('wb', buffering=0) as stream:
            if stream.write(b'1') != 1:
                raise OSError('Short DSP start write')
    except OSError as error:
        raise AudioError('dsp_start_failed', str(error)) from error


def prepare(assets):
    root = Path('/')
    platform_check(root)
    boot = Path('/proc/sys/kernel/random/boot_id').read_text().strip()
    state_path = Path('/run/e5-sip/mu300-audio.json')
    state = load_state(state_path, boot)
    if try_adopt(root, state, state_path):
        return state  # No bundle, version or ownership requirement for working audio.
    for status in (root / 'proc/asound').glob('card*/pcm*/sub*/status'):
        if status.read_text().strip() != 'closed':
            raise AudioError('pcm_busy', 'An existing PCM is in use; refusing to reset DSP')
    loaded = {line.split()[0] for line in Path('/proc/modules').read_text().splitlines()}
    loaded.update(p.name for p in (root / 'sys/module').iterdir())
    record, firmware = inputs(assets, loaded=loaded)
    regions = layout(root, firmware.stat().st_size)
    for name in record['load_order']:
        if name in loaded:
            continue
        args = []
        if name == 'audio_mem':
            args = [f'ddr32_base={regions[0][0]:#x}', f'ddr32_size={regions[0][1]:#x}',
                    f'dspbin_base={regions[1][0]:#x}', f'dspbin_size={regions[1][1]:#x}']
        elif name == 'snd_soc_sprd_card':
            args = ['dummy_on_defer=1']
            if 'enable_disabled_card' in record['modules'][name].get('parameters', ()):
                args.append('enable_disabled_card=1')
        result = subprocess.run(
            ['insmod', str(assets / record['modules'][name]['file']), *args],
            capture_output=True, text=True, errors='replace', timeout=25)
        if result.returncode:
            message = (result.stderr.strip() or result.stdout.strip() or f'exit {result.returncode}')
            reason = message.lower()
            code = 'module_load_failed'
            if 'invalid module format' in reason or 'exec format error' in reason or 'version magic' in reason:
                code = 'module_kernel_mismatch'
            elif 'unknown symbol' in reason or 'symbol version' in reason:
                code = 'module_symbols_missing'
            raise AudioError(code, f'{name}: {message}')
        state['owned_modules'].append(name)
        save(state_path, state)
    deadline = time.monotonic() + 10
    while True:
        try:
            card = pcm_card(root)
            break
        except (FileNotFoundError, ValueError):
            pass
        if time.monotonic() >= deadline:
            raise AudioError('driver_stack_missing', 'Sound card probe incomplete; inspect deferred devices')
        time.sleep(0.1)
    if try_adopt(root, state, state_path):
        return state
    start_dsp(Path('/sys/devices/platform/audiocp_boot'), firmware, regions[1])
    deadline = time.monotonic() + 10
    while True:
        try:
            wake_existing(card)
            break
        except OSError:
            if time.monotonic() >= deadline:
                raise AudioError('dsp_unresponsive', 'DSP did not complete its wake handshake after image startup')
            time.sleep(0.1)
    state['initialized'] = True
    save(state_path, state)
    return state


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=('prepare', 'status'))
    parser.add_argument('--assets', type=Path, default=Path('/usr/lib/e5-sip/mu300-audio'))
    args = parser.parse_args()
    if os.geteuid() != 0:
        raise PermissionError('Root is required for audio initialization')
    if args.command == 'status':
        state = Path('/run/e5-sip/mu300-audio.json')
        print(state.read_text() if state.exists() else json.dumps(dict(initialized=False, media_validated=False)))
        return
    run = Path('/run/e5-sip')
    run.mkdir(mode=0o700, exist_ok=True)
    if run.is_symlink() or run.stat().st_uid != 0 or run.stat().st_mode & 0o077:
        raise PermissionError('Audio runtime directory must be private to root')
    with (run / 'media.lock').open('a+') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        print(json.dumps(prepare(args.assets.resolve())))


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError, KeyError) as error:
        code = getattr(error, 'code', 'mu300_audio_prepare_failed')
        print(f'MU300_AUDIO_ERROR {code}: {error}', file=sys.stderr)
        raise SystemExit(1)
