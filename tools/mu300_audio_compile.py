#!/usr/bin/env python3
"""Container-side MU300 audio build, all output under the plugin staging mount."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

ROOT=Path(__file__).resolve().parents[1]
OPTIONS={'SOUND':'m','SND':'m','SND_TIMER':'m','SND_PCM':'m',
         'SND_HWDEP':'m','SND_DMAENGINE_PCM':'m','SND_COMPRESS_OFFLOAD':'m',
         'SND_PROC_FS':'y','SND_PCM_TIMER':'y','SND_DYNAMIC_MINORS':'y',
         'SND_JACK':'y','SND_SOC':'m','SND_SOC_COMPRESS':'y',
         'DMA_ENGINE':'y','DMA_OF':'y','DMA_VIRTUAL_CHANNELS':'y'}

def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def write(path,data):
    data=data.encode() if isinstance(data,str) else data
    if path.is_symlink():raise ValueError('Symlink in plugin build staging')
    path.parent.mkdir(parents=True,exist_ok=True)
    if not path.is_file() or path.read_bytes()!=data:path.write_bytes(data)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source',type=Path,required=True)
    parser.add_argument('--objects',type=Path,required=True)
    parser.add_argument('--stage',type=Path,required=True)
    args=parser.parse_args();source,objects,stage=args.source,args.objects,args.stage
    evidence=[objects/'.config',objects/'Module.symvers',objects/'include/generated/utsrelease.h',objects/'arch/arm64/boot/Image']
    before={str(p):sha(p) for p in evidence}
    if sha(Path('/artifact/Image'))!=sha(evidence[-1]) or sha(Path('/artifact/kernel.config'))!=sha(evidence[0]):
        raise ValueError('Registered Image/config do not match kernel build inputs')
    config=evidence[0].read_text()
    if '# CONFIG_SOUND is not set' not in config.splitlines():
        raise ValueError('This compile-only port expects the existing sound-disabled kernel')
    write(stage/'kernel.config',evidence[0].read_bytes())
    patches=source/'.mu300-patches'
    if patches.is_file():
        write(stage/'kernel-patches.sha256',patches.read_bytes())
    release=re.fullmatch(r'#define UTS_RELEASE "([^"]+)"\s*',evidence[2].read_text())
    if not release:raise ValueError('Missing kernel release')
    provenance=json.loads((ROOT/'native/mu300-audio/PROVENANCE.json').read_text())
    vendor=ROOT/'native/mu300-audio/vendor'
    for name,digest in provenance['files'].items():
        if sha(vendor/name)!=digest:raise ValueError('Changed MU300 vendor source: '+name)
        if name=='sprd_audio/Kbuild':continue # adapt before comparing; retain reusable object mtimes
        write(stage/name,(vendor/name).read_bytes())
    options=''.join('#define CONFIG_'+k+('_MODULE 1\n' if v=='m' else ' 1\n') for k,v in OPTIONS.items())
    options+='#define CONFIG_SND_MAX_CARDS 32\n'
    write(stage/'plugin-config.h',options)
    core=stage/'core'
    inputs={}
    files=[source/'sound/sound_core.c']+list((source/'sound/core').glob('*'))+list((source/'sound/soc').glob('*'))
    for path in files:
        if not path.is_file() or path.suffix not in ('.c','.h') and path.name!='Makefile':continue
        relative=path.relative_to(source/'sound');data=path.read_bytes();inputs[str(path.relative_to(source))]=sha(path)
        if relative.as_posix()=='soc/Makefile':
            data=('\n'.join(line for line in data.decode().splitlines() if not line.startswith('obj-$(CONFIG_SND_SOC)') or 'snd-soc-core.o' in line)+'\n').encode()
        write(core/relative,data)
    write(core/'Makefile','subdir-ccflags-y := -include $(src)/../plugin-config.h\nobj-m += soundcore.o core/ soc/\nsoundcore-y := sound_core.o\n')
    env=['ARCH=arm64','CROSS_COMPILE=aarch64-linux-gnu-','-j4']
    def make(folder,*extra):
        subprocess.run(['make','-C',str(objects),'M='+str(folder),*env,*extra,'modules'],check=True)
    # Generic DMA engine is absent in the unchanged firmware too. Compile
    # the matching kernel implementation as a plugin module, not stubs that
    # make the vendor controller appear to register successfully.
    dma=stage/'dma-core'
    for name in ('dmaengine.c','dmaengine.h','of-dma.c'):
        text=(source/'drivers/dma'/name).read_text()
        if name=='dmaengine.c':
            for call in ('arch_initcall(dma_channel_table_init);','arch_initcall(dma_bus_init);'):
                if text.count(call)!=1:raise ValueError('DMA core lifecycle changed: '+call)
                text=text.replace(call,'')
            # This helper contains only generic DMA init/unwind, no Pro PM,
            # hardware addresses, interrupt or clock configuration.
            text+='\n'+(ROOT/'native/pro-audio/pro_dma_lifecycle.inc').read_text()
        write(dma/name,text)
    write(dma/'Makefile','ccflags-y := -include $(src)/../plugin-config.h\nobj-m += mu300_dma_core.o\nmu300_dma_core-y := dmaengine.o of-dma.o\n')
    make(dma)
    make(core,'KBUILD_EXTRA_SYMBOLS='+str(dma/'Module.symvers'),*['CONFIG_'+k+'='+v for k,v in OPTIONS.items()])
    # The vendor DMA needs only the matching kernel's small virt-dma helpers.
    for name in ('virt-dma.c','virt-dma.h','dmaengine.h'):
        write(stage/'sprd_audio/dma'/name,(source/'drivers/dma'/name).read_bytes())
    kbuild=(vendor/'sprd_audio/Kbuild').read_text()
    kbuild=kbuild.replace('-DCONFIG_SND_SOC_UNISOC_CODEC_UMP9620',
        '-include $(src)/../plugin-config.h -DCONFIG_SND_SOC_UNISOC_CODEC_UMP9620')
    write(stage/'sprd_audio/Kbuild',kbuild)
    modem=Path('/src/mod-build/sprd_modem/Module.symvers')
    if not modem.is_file():raise ValueError('Existing modem export manifest is missing')
    # Pass existing owner's symbols only; never compile/load another modem.
    make(stage/'sprd_audio','KBUILD_EXTRA_SYMBOLS='+str(core/'Module.symvers')+' '+str(dma/'Module.symvers')+' '+str(modem))
    if {str(p):sha(p) for p in evidence}!=before:raise ValueError('Kernel inputs changed')
    details={};module_paths=[]
    for folder in (core,dma,stage/'sprd_audio'):
        for row in (folder/'modules.order').read_text().splitlines():
            relative=Path(row)
            if relative.is_absolute() or '..' in relative.parts:raise ValueError('Module order path escapes staging')
            path=folder/relative.with_suffix('.ko')
            if not path.is_file() or path.is_symlink():raise ValueError('Missing built module from module order')
            module_paths.append(path)
    # modules.order excludes obsolete .ko files left by an earlier version;
    # never let an unrelated old object enter a candidate through rglob.
    for path in sorted(module_paths):
        def field(name):return subprocess.check_output(['modinfo','-F',name,str(path)],text=True).strip()
        name,vermagic=field('name'),field('vermagic')
        if name in details or vermagic.split()[0]!=release[1]:raise ValueError('Wrong module identity')
        details[name]={'file':str(path.relative_to(stage)),'sha256':sha(path),'vermagic':vermagic,
            'depends':[n.replace('-','_') for n in field('depends').split(',') if n]}
        if name == 'snd_soc_sprd_card':
            details[name]['parameters'] = [line.split(':', 1)[0] for line in field('parm').splitlines()]
    remaining=dict(details);order=[];external=set()
    # External dependencies must be the already-installed modem owner.
    for row in details.values():
        for dep in row['depends']:
            if dep not in details:
                if dep not in ('sprd_modem','sipc_core'):raise ValueError('Unresolved external dependency: '+dep)
                candidates=[p for p in Path('/artifact/modules').glob('*.ko') if p.stem.replace('-','_')==dep]
                if len(candidates)!=1 or subprocess.check_output(['modinfo','-F','vermagic',str(candidates[0])],text=True).split()[0]!=release[1]:
                    raise ValueError('Existing modem dependency does not match selected kernel: '+dep)
                external.add(dep)
    while remaining:
        ready=sorted(n for n,row in remaining.items() if all(d in order or d in external for d in row['depends']))
        if not ready:raise ValueError('Audio module dependency cycle')
        for n in ready:order.append(n);del remaining[n]
    record={'format':1,'kernel_release':release[1],'kernel_inputs':before,'source_inputs':inputs,
        'vendor_provenance':provenance,'load_order':order,'modules':details,'external_dependencies':sorted(external),
        'module_only':True,'hardware_validated':False,'automatic_loading':False,
        'scope':'MU300 plugin compile-only audio candidate; requires startup memory reservation and explicitly selected DSP firmware'}
    write(stage/'BUILD.json',json.dumps(record,indent=2)+'\n')
    print('MU300 audio candidate:',release[1],len(details),'modules; no hardware accessed')

if __name__=='__main__':main()
