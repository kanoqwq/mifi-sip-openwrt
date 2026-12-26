"""Compile MU300 plugin modules; kernel input volume is mounted read-only."""
import fcntl
import hashlib
import io
import json
import os
from pathlib import Path
import re
import runpy
import tarfile

ROOT=Path(__file__).resolve().parents[1]

def build(workspace, command, profile):
    config=Path(os.environ.get('E5_SIP_MU300_AUDIO_LAYOUT',ROOT/'tools/mu300-audio-build-layout.json'))
    layout=json.loads(config.read_text())
    if layout.get('format')!=1 or profile not in layout['profiles']:
        raise ValueError('Missing registered MU300 audio build profile')
    entry=layout['profiles'][profile]
    artifact=Path(entry['artifact'].format(workspace=workspace)).resolve()
    if not artifact.is_relative_to(workspace.resolve()) or not (artifact/'Image').is_file():
        raise ValueError('Missing registered MU300 kernel artifact')
    for key in ('source','objects'):
        if not re.fullmatch(r'/src/[A-Za-z0-9_.-]+',entry[key]):
            raise ValueError('Invalid registered MU300 kernel path')
    stage=workspace/'native/e5-sip-gateway/mu300-audio'/profile
    stage.mkdir(parents=True,exist_ok=True)
    with (workspace/'locks/openwrt-release.lock').open('a+') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        command(['docker','run','--rm','--network','none',
            '-v',layout['volume']+':/src:ro','-v',str(ROOT)+':/plugin:ro',
            '-v',str(stage)+':/audio','-v',str(artifact)+':/artifact:ro',
            '--entrypoint','python3',layout['image'], '/plugin/tools/mu300_audio_compile.py',
            '--source',entry['source'],'--objects',entry['objects'],'--stage','/audio'])
    return stage

def package(stage,destination):
    # Reuse module/path/hash validation, then add origin/license and the
    # corresponding imported sources. No install hooks or proprietary DSP.
    archive=runpy.run_path(str(ROOT/'tools/pro_audio_core.py'))['package'](stage,destination,archive_name='mu300-audio-module-candidate-aarch64.tar.gz')
    with tarfile.open(archive) as tar:
        members={m.name:tar.extractfile(m).read() for m in tar if m.isfile()}
    for path in sorted((ROOT/'native/mu300-audio').rglob('*')):
        if path.is_file():members['source/'+path.relative_to(ROOT).as_posix()]=path.read_bytes()
    for name in ('mu300_audio.py','mu300_audio_compile.py','mu300_audio_boot.py','mu300-audio-build-layout.json'):
        members['source/tools/'+name]=(ROOT/'tools'/name).read_bytes()
    members['source/native/pro-audio/pro_dma_lifecycle.inc']=(ROOT/'native/pro-audio/pro_dma_lifecycle.inc').read_bytes()
    members['licenses/GPL-2.0']=(ROOT/'native/pro-audio/LICENSE.GPL-2.0').read_bytes()
    members['licenses/GPL-3.0']=(ROOT/'LICENSE').read_bytes()
    temporary=archive.with_suffix('.new')
    with tarfile.open(temporary,'w:gz') as tar:
        for name,data in sorted(members.items()):
            item=tarfile.TarInfo(name);item.mode=0o600;item.size=len(data);item.mtime=315619200
            tar.addfile(item,io.BytesIO(data))
    with tarfile.open(temporary) as tar:
        if sorted(tar.getnames())!=sorted(members):raise ValueError('MU300 archive contents changed')
        for name,data in members.items():
            if tar.extractfile(name).read()!=data:raise ValueError('MU300 archive verification failed')
    temporary.replace(archive)
    (destination/'SHA256SUMS').write_text(hashlib.sha256(archive.read_bytes()).hexdigest()+'  '+archive.name+'\n')
    return archive
