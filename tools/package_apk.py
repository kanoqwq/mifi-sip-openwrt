"""Assemble OpenWrt v3 APKs with apk-tools."""
import hashlib
import io
import json
import re
import tarfile
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
NAME='e5-sip-gateway'
ARCH='aarch64_generic'
APK='/sdk/openwrt/staging_dir/host/bin/apk'
PUBLIC_BUILDER='alpine:3.23.2@sha256:865b95f46d98cf867a156fe4a135ad3fe50d2056aa3f25ed31662dff6da4eb62'

POST_INSTALL='''#!/bin/sh
set -eu
[ "${IPKG_NO_SCRIPT:-}" = 1 ] && exit 0
[ -n "${IPKG_INSTROOT:-}" ] && exit 0
/usr/sbin/e5-sip-gateway init
/bin/sh /etc/uci-defaults/95-e5-sip-i18n
rm -f /tmp/luci-indexcache*
/etc/init.d/e5-sip-gateway enable
# Installation preserves existing settings and never interrupts a live call.
state=$(printf '{}\\n' | /usr/sbin/e5-sip-gateway rpc call status)
printf '%s' "$state" | jsonfilter -e '@' >/dev/null
active=$(printf '%s' "$state" | jsonfilter -e '@.bridge.active' || :)
call=$(printf '%s' "$state" | jsonfilter -e '@.calls[0].id' || :)
if [ "$active" = true ] || [ -n "$call" ]; then
    echo 'SIP files updated; an active call is using the previous process. Restart the SIP service after the call.' >&2
else
    /etc/init.d/e5-sip-gateway restart
fi
/etc/init.d/rpcd reload
'''
PRE_REMOVE='''#!/bin/sh
set -eu
[ "${IPKG_NO_SCRIPT:-}" = 1 ] && exit 0
[ -n "${IPKG_INSTROOT:-}" ] && exit 0
/etc/init.d/e5-sip-gateway stop
/etc/init.d/e5-sip-gateway disable
'''

def version():
    text=(ROOT/'openwrt/Makefile').read_text()
    return re.search(r'^PKG_VERSION:=(\S+)$',text,re.M)[1]+'-r'+re.search(r'^PKG_RELEASE:=(\d+)$',text,re.M)[1]

def payload(files):
    selected={name:data for name,data in files.items() if name.startswith(('etc/','usr/','www/'))}
    if any(name.startswith('etc/e5-sip/') for name in selected):raise ValueError('Runtime settings must not be shipped')
    for name in selected:
        if Path(name).is_absolute() or '..' in Path(name).parts:raise ValueError('Unsafe APK path')
    prefix='usr/lib/e5-sip/pro-audio/'
    if prefix+'BUILD.json' not in selected:raise ValueError('Universal APK requires the matching Pro audio bundle')
    bundle=json.loads(selected[prefix+'BUILD.json'])
    if bundle.get('format')!=1 or not bundle.get('load_order'):
        raise ValueError('Incomplete Pro audio receipt')
    if set(bundle['load_order'])!=set(bundle.get('modules',{})):raise ValueError('Incomplete Pro module load order')
    for row in bundle['modules'].values():
        member=prefix+row['file']
        if member not in selected or hashlib.sha256(selected[member]).hexdigest()!=row['sha256']:
            raise ValueError('Missing or changed Pro audio module')
    prefix='usr/lib/e5-sip/mu300-audio/'
    if prefix+'BUILD.json' not in selected or 'usr/libexec/e5-sip-mu300-audio' not in selected:
        raise ValueError('Universal APK requires the MU300 audio bundle and startup helper')
    bundle=json.loads(selected[prefix+'BUILD.json'])
    if bundle.get('format')!=1 or not bundle.get('load_order') or set(bundle['load_order'])!=set(bundle.get('modules',{})):
        raise ValueError('Incomplete MU300 module receipt')
    for row in bundle['modules'].values():
        member=prefix+row['file']
        if member not in selected or hashlib.sha256(selected[member]).hexdigest()!=row['sha256']:
            raise ValueError('Missing or changed MU300 audio module')
    receipt=json.loads(selected.get(prefix+'FIRMWARE.json',b'{}'))
    image=selected.get(prefix+'agdsp.bin',b'')
    if not image or len(image)%4096 or hashlib.sha256(image).hexdigest()!=receipt.get('firmware_sha256'):
        raise ValueError('Missing or changed MU300 DSP image')
    selected['usr/share/e5-sip/BUILD.json']=files['BUILD.json']
    selected['usr/share/e5-sip/LICENSE']=files['LICENSE']
    selected['lib/apk/packages/'+NAME+'.conffiles']=b'/etc/e5-sip/\n'
    selected['lib/apk/packages/'+NAME+'.list']=(''.join('/'+p+'\n' for p in sorted(selected))).encode()
    return selected

def file_mode(name):
    return 0o755 if name=='usr/sbin/e5-sip-gateway' or name.startswith(('etc/init.d/','etc/uci-defaults/','usr/libexec/rpcd/','www/cgi-bin/')) else 0o644

def build(files,destination,command,*,sdk_volume=None,builder_image=None):
    container=['docker','run','--rm','--network','none']
    if sdk_volume is not None:
        for value in (sdk_volume,builder_image):
            if not re.fullmatch(r'[A-Za-z0-9_.:/-]+',value):raise ValueError('Invalid registered APK build input')
        command(['docker','image','inspect',builder_image])
        command(['docker','volume','inspect',sdk_volume])
        container+=['-v',sdk_volume+':/sdk:ro']
        apk=APK
    else:
        builder_image=PUBLIC_BUILDER
        apk='apk'
    selected=payload(files)
    output=destination/(NAME+'-'+version()+'.apk')
    if output.exists():raise ValueError('APK release already exists')
    stage=destination/'.apk-input.tar'
    if stage.exists():raise ValueError('APK staging already exists')
    scripts={'post-install':POST_INSTALL,'post-upgrade':POST_INSTALL,'pre-deinstall':PRE_REMOVE}
    with tarfile.open(stage,'w') as tar:
        for name,data in sorted(selected.items()):
            item=tarfile.TarInfo('root/'+name);item.size=len(data);item.mtime=315619200;item.mode=file_mode(name)
            tar.addfile(item,io.BytesIO(data))
        for name,body in scripts.items():
            data=body.encode();item=tarfile.TarInfo('scripts/'+name);item.size=len(data);item.mtime=315619200;item.mode=0o755
            tar.addfile(item,io.BytesIO(data))
    shell='set -eu; mkdir /tmp/sip-apk; tar -xf /package/.apk-input.tar -C /tmp/sip-apk; exec "$@"'
    args=container+['-v',str(destination)+':/package',builder_image,
          'sh','-c',shell,'sh',apk,'mkpkg','--info','name:'+NAME,'--info','version:'+version(),
          '--info','arch:'+ARCH,'--info','license:GPL-3.0-only','--info','description:Cellular SIP gateway for E5, Pro and MU300 with LuCI, WebRTC and voicemail',
          '--info','url:https://github.com/kanoqwq/mifi-sip-openwrt','--info','origin:e5-sip-gateway',
          '--info','depends:luci-base rpcd jsonfilter python3-light','--files','/tmp/sip-apk/root','--output','/package/'+output.name]
    for name in scripts:args+=['--script',name+':/tmp/sip-apk/scripts/'+name]
    command(args)
    inspect=container+['-v',str(destination)+':/package:ro',builder_image,apk]
    command(inspect+['verify','--allow-untrusted','/package/'+output.name])
    command(inspect+['adbdump','/package/'+output.name])
    record={'format':1,'name':NAME,'version':version(),'arch':ARCH,'sha256':hashlib.sha256(output.read_bytes()).hexdigest(),
            'signed':False,'sdk_volume':sdk_volume,'builder_image':builder_image,
            'files':{n:hashlib.sha256(v).hexdigest() for n,v in sorted(selected.items())}}
    (destination/'APK-BUILD.json').write_text(json.dumps(record,indent=2)+'\n')
    stage.unlink()
    print('Installable APK:',output,flush=True)
    return output
