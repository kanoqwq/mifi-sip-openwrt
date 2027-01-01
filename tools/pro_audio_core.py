"""Build optional ALSA core modules against an unchanged, registered Pro kernel.

This is a feasibility check, not an installable or validated DSP/audio package.
It never prepares/reconfigures the kernel or writes firmware/device files.
"""
import fcntl
import hashlib
import json
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import tarfile

ROOT=Path(__file__).resolve().parents[1]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def write_if_changed(path, content):
    if path.is_symlink():raise ValueError('Unexpected symlink in plugin staging')
    data=content.encode('utf-8') if isinstance(content,str) else content
    if not path.exists() or path.read_bytes()!=data:path.write_bytes(data)


def build(workspace, command, jobs=4):
    workspace=Path(workspace).resolve()
    # Hold the firmware workspace lock before reading provenance or copying
    # sources, not only while make runs. A concurrent firmware prepare/build
    # must not change the input pair between those steps.
    shared=workspace/'locks/openwrt-release.lock'
    with shared.open('a+') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        return _build_locked(workspace, command, jobs)


def _build_locked(workspace, command, jobs, layout=None, stage_suffix=''):
    source,objects=runpy.run_path(str(ROOT/'tools/pro_audio_layout.py'))['kernel_inputs'](workspace, layout=layout)
    stage=workspace/('native/e5-sip-gateway/pro-audio-core'+stage_suffix)
    # Match the live firmware ABI. No modules_prepare, Kconfig overrides on
    # disk, second source/object tree or stale module reuse.
    evidence=[objects/'.config',objects/'Module.symvers',objects/'include/generated/utsrelease.h']
    before={str(p):sha(p) for p in evidence}
    release=re.fullmatch(r'#define UTS_RELEASE "([^"]+)"\s*',evidence[2].read_text())
    if not release:
        raise ValueError('Registered kernel release metadata is missing')
    config=evidence[0].read_text()
    for required in ('CONFIG_MODULES=y','CONFIG_PROC_FS=y','CONFIG_HAS_DMA=y','CONFIG_PM=y'):
        if required not in config.splitlines():raise ValueError('Missing kernel prerequisite: '+required)
    if '# CONFIG_SOUND is not set' not in config.splitlines():
        raise ValueError('This feasibility check targets the existing sound-disabled Pro kernel')
    if not shutil.which('clang-18') or not shutil.which('ld.lld-18'):
        raise ValueError('Pro modules require the existing kernel Clang/LLD 18 toolchain')
    stage.mkdir(parents=True,exist_ok=True)
    inputs={}
    files=[source/'sound/sound_core.c']+list((source/'sound/core').glob('*'))+list((source/'sound/soc').glob('*'))
    for item in files:
        if not item.is_file() or item.suffix not in ('.c','.h') and item.name!='Makefile':continue
        relative=item.relative_to(source/'sound')
        target=stage/relative
        target.parent.mkdir(parents=True,exist_ok=True)
        if target.is_symlink():raise ValueError('Unexpected symlink in plugin staging')
        inputs[str(item.relative_to(source))]=sha(item)
        content=item.read_bytes()
        # Derive before comparison, so repeated builds don't toggle the stock
        # and filtered Makefile and unnecessarily rebuild the ALSA core.
        if relative.as_posix()=='soc/Makefile':
            content='\n'.join(line for line in content.decode().splitlines()
                if not line.startswith('obj-$(CONFIG_SND_SOC)') or 'snd-soc-core.o' in line)+'\n'
        write_if_changed(target,content)
    # These private compilation flags describe modules supplied together; the
    # running kernel .config and generated headers remain untouched.
    options={'SOUND':'m','SND':'m','SND_TIMER':'m','SND_PCM':'m',
             'SND_HWDEP':'m','SND_DMAENGINE_PCM':'m','SND_COMPRESS_OFFLOAD':'m',
             'SND_PROC_FS':'y','SND_PCM_TIMER':'y','SND_DYNAMIC_MINORS':'y',
             'SND_JACK':'y','SND_SOC':'m','SND_SOC_COMPRESS':'y'}
    header=''.join('#define CONFIG_'+name+('_MODULE 1\n' if value=='m' else ' 1\n') for name,value in options.items())
    header+='#define CONFIG_SND_MAX_CARDS 32\n'
    write_if_changed(stage/'plugin-config.h',header)
    write_if_changed(stage/'Makefile','subdir-ccflags-y := -include $(src)/plugin-config.h\nobj-m += soundcore.o core/ soc/\nsoundcore-y := sound_core.o\n')
    command(['make','-C',str(source),'O='+str(objects),'M='+str(stage),
             'ARCH=arm64','LLVM=-18','LLVM_IAS=1',
             '-j'+str(jobs),*[f'CONFIG_{k}={v}' for k,v in options.items()],
             'modules'])
    if {str(p):sha(p) for p in evidence}!=before:
        raise ValueError('Kernel inputs changed during plugin module compilation')
    modules=sorted(stage.rglob('*.ko'))
    if not modules:raise ValueError('No ALSA core modules were produced')
    details={}
    for path in modules:
        raw=path.read_bytes()
        if raw[:6]!=b'\x7fELF\x02\x01' or raw[18:20]!=b'\xb7\x00':
            raise ValueError('Expected an aarch64 ELF module: '+str(path))
        name=subprocess.check_output(['modinfo','-F','name',str(path)],text=True).strip()
        vermagic=subprocess.check_output(['modinfo','-F','vermagic',str(path)],text=True).strip()
        deps=subprocess.check_output(['modinfo','-F','depends',str(path)],text=True).strip()
        if vermagic.split()[0]!=release[1] or not re.fullmatch('[a-zA-Z0-9_]+',name) or name in details:
            raise ValueError('Unexpected module identity: '+str(path))
        details[name]={'file':str(path.relative_to(stage)),'sha256':sha(path),
                       'vermagic':vermagic,'depends':[x.replace('-','_') for x in deps.split(',') if x]}
    remaining=dict(details); order=[]
    while remaining:
        ready=sorted(name for name,row in remaining.items() if all(d in order for d in row['depends']))
        if not ready:raise ValueError('Module dependencies are not closed: '+str(remaining))
        for name in ready:order.append(name);del remaining[name]
    record={'format':1,'kernel_release':release[1],'kernel_inputs':before,
            'source_inputs':inputs,'module_only':True,'hardware_validated':False,
            'scope':'ALSA core feasibility only; no vendor DSP, call backend or automatic loading',
            'load_order':order,'modules':details}
    (stage/'BUILD.json').write_text(json.dumps(record,indent=2)+'\n')
    return stage


def package(stage, destination, archive_name='pro-alsa-core-feasibility-aarch64.tar.gz'):
    """Archive the verified, dependency-closed probe without installation hooks."""
    destination.mkdir(parents=True,exist_ok=False)
    record=json.loads((stage/'BUILD.json').read_text())
    if not re.fullmatch(r'[a-z0-9][a-z0-9.-]+\.tar\.gz',archive_name):
        raise ValueError('Invalid audio archive name')
    archive=destination/archive_name
    members={}
    for row in record['modules'].values():
        relative=Path(row['file'])
        if relative.is_absolute() or '..' in relative.parts:
            raise ValueError('Invalid core probe module path')
        path=stage/relative
        if path.is_symlink() or not path.resolve().is_relative_to(stage.resolve()):
            raise ValueError('Core probe module escaped staging')
        if sha(path)!=row['sha256']:raise ValueError('Module changed before probe packaging')
        name='modules/'+path.name
        if name in members:raise ValueError('Duplicate core probe module basename')
        members[name]=path
        row['file']=name
    manifest=destination/'BUILD.json'
    manifest.write_text(json.dumps(record,indent=2)+'\n')
    members['BUILD.json']=manifest
    with tarfile.open(archive,'w:gz') as tar:
        for name,path in sorted(members.items()):tar.add(path,arcname=name,recursive=False)
    with tarfile.open(archive) as tar:
        if sorted(tar.getnames())!=sorted(members):raise ValueError('Unexpected core probe archive members')
        for name,path in members.items():
            if hashlib.sha256(tar.extractfile(name).read()).hexdigest()!=sha(path):
                raise ValueError('Core probe archive verification failed')
    (destination/'SHA256SUMS').write_text(sha(archive)+'  '+archive.name+'\n')
    return archive
