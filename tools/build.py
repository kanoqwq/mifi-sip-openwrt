#!/usr/bin/env python3
"""Build/test this independent gateway in the existing WSL workspace."""
import argparse
from contextlib import contextmanager
from datetime import datetime, timezone
import hashlib
import io
import json
import os
from pathlib import Path
import re
import runpy
import shutil
import struct
import subprocess
import tarfile
import tempfile

try:
    import fcntl
except ImportError:
    fcntl=None

ROOT=Path(__file__).resolve().parents[1]
DEFAULT_WORK=Path('/home/kano/openwrt-build')
WORK=Path(os.environ.get('OPENWRT_BUILD_WORKSPACE',DEFAULT_WORK if DEFAULT_WORK.is_dir() else ROOT/'out/build-workspace'))

def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()

def go_environment(**updates):
    # Windows owns the checkout, while the registered Linux build may run as
    # another UID. Trust only this explicit repository for this subprocess;
    # retain VCS stamping without changing anybody's global Git settings.
    env=dict(os.environ,**updates)
    index=int(env.get('GIT_CONFIG_COUNT','0'))
    env['GIT_CONFIG_KEY_'+str(index)]='safe.directory'
    env['GIT_CONFIG_VALUE_'+str(index)]=str(ROOT)
    env['GIT_CONFIG_COUNT']=str(index+1)
    return env
def source_inputs():
    paths=[ROOT/'go.mod',ROOT/'go.sum',ROOT/'LICENSE',ROOT/'ORIGIN.json']
    for folder in ('cmd','internal','native','openwrt','po','tools','tests','vendor'):
        paths += [p for p in (ROOT/folder).rglob('*') if p.is_file() and '__pycache__' not in p.parts]
    return {p.relative_to(ROOT).as_posix():digest(p) for p in sorted(paths)}

def catalogs():
    return runpy.run_path(str(ROOT/'tools/catalog.py'))['load_catalogs']()

def check_frontend():
    locked=json.loads((ROOT/'tools/frontend-inputs.json').read_text())
    for name,entry in locked.items():
        bundle=ROOT/'openwrt/root/www/luci-static/resources/e5-sip/vendor'/entry['bundle']
        if not bundle.is_file() or digest(bundle)!=entry['bundle_sha256']:
            raise ValueError('Missing or changed pinned browser dependency: '+name)
        if not (ROOT/'openwrt/root/usr/share/e5-sip/licenses'/(name+'-LICENSE')).is_file():
            raise ValueError('Missing browser dependency license: '+name)


def portable_audio_tests():
    """Run the real audio Manager against fake hosts, without Linux/device access."""
    task=datetime.now(timezone.utc).strftime('%Y%m%d-%H%M%S')+'-audio-offline-'+str(os.getpid())
    destination=ROOT/'out/diagnostics'/task
    destination.mkdir(parents=True)
    state={'task':task,'state':'running','hardware_tested':False,'linux_runtime_executed':False}
    with (destination/'command.log').open('wb') as log:
        def command(argv,env=None):
            log.write(('RUN '+str(argv)+'\n').encode());log.flush()
            subprocess.run(argv,cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
        try:
            tags=['-tags=proaudio_offline'] if os.name=='nt' else []
            command(['go','test','-mod=vendor',*tags,'-v','./internal/proaudio'])
            # Compile the actual Linux tests too; do not label cross compilation
            # as Linux execution or a successful device trial.
            env=go_environment(CGO_ENABLED='0',GOOS='linux',GOARCH='arm64')
            command(['go','test','-mod=vendor','-c','-o',str(destination/'audio-linux-arm64.test'),'./internal/proaudio'],env)
            command(['go','build','-mod=vendor','-trimpath','-o',os.devnull,'./cmd/e5-sip-gateway'],env)
            state['state']='complete'
        except BaseException as error:
            state.update(state='failed',error=str(error));raise
        finally:
            (destination/'BUILD.json').write_text(json.dumps(state,indent=2)+'\n')
    print(json.dumps({**state,'output':str(destination)},indent=2))

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument('--test-only',action='store_true')
    mode.add_argument('--portable-audio-test',action='store_true',help='Run audio protocol/runtime fixtures natively, then compile the actual Linux tests; no device or Docker access')
    mode.add_argument('--fuzz-only',action='store_true',help='Bounded mutation of JSON, greeting ZIP/WAV and SIP inputs, without hardware access')
    parser.add_argument('--fuzz-seconds',type=int,default=15,help='Seconds per parser, 1 to 120 (default: 15)')
    mode.add_argument('--arm-smoke',type=Path,metavar='ARCHIVE',help='Check an existing package in the local disposable network-disabled ARM64 image')
    mode.add_argument('--pcm-probe',action='store_true',help='Build the bounded reference PCM diagnostic, without assembling a release')
    mode.add_argument('--mu300-pcm-probe',action='store_true',help='Build the bounded MU300 PCM diagnostic; no device access or firmware changes')
    mode.add_argument('--pro-audio-core',action='store_true',help='Check plugin-only ALSA core modules against the registered unchanged Pro kernel; no device access')
    mode.add_argument('--mu300-audio',choices=('6.18','7.2'),help='Compile a MU300 plugin audio candidate against registered read-only kernel inputs; no firmware changes or hardware access')
    mode.add_argument('--pro-audio-vendor',action='store_true',help='Compile the plugin-owned stock Pro audio foundation and PM bridge; never load drivers or build firmware')
    mode.add_argument('--pro-audio-stack',action='store_true',help='Compile Pro sound-card/DAI/PCM/codec plugin drivers against the unchanged kernel; no device access')
    mode.add_argument('--pro-plugin',action='store_true',help='Assemble the Pro gateway and matching plugin-owned audio modules, without device access')
    mode.add_argument('--apk',action='store_true',help='Build an installable OpenWrt APK from pinned public audio assets')
    mode.add_argument('--apk-local',action='store_true',help='Build an APK with the registered local kernel, DSP and SDK inputs')
    parser.add_argument('--rebuild-mu300-modules', action='store_true',
                        help='With --apk, rebuild the selected MU300 modules and reuse the public Pro and DSP assets')
    parser.add_argument('--mu300-dsp',type=Path,help='Override the local APK build DSP input')
    parser.add_argument('--mu300-module-profile',choices=('6.18','7.2'),default='7.2',
                        help='Select the MU300 kernel for the APK (default: 7.2)')
    mode.add_argument('--apk-smoke',type=Path,metavar='APK',help='Install, inspect and remove an APK only in the existing disposable network-disabled ARM64 image')
    parser.add_argument('--apk-sdk-volume',help='Existing OpenWrt SDK/source Docker volume for local APK builds')
    parser.add_argument('--apk-builder-image',help='Existing native image for local APK builds')
    parser.add_argument('--apk-smoke-deps',type=Path,help='Existing offline Python APK cache for the disposable installation fixture only')
    args=parser.parse_args()
    if args.portable_audio_test:
        portable_audio_tests();return
    if fcntl is None:
        raise ValueError('Use the existing Linux workspace for builds; --portable-audio-test runs Windows fixtures only')
    local_apk=args.apk_local or (args.apk and any((args.mu300_dsp,args.apk_sdk_volume,args.apk_builder_image)))
    public_apk=args.apk and not local_apk
    if args.rebuild_mu300_modules and not public_apk:
        parser.error('--rebuild-mu300-modules requires --apk without local overrides')
    build_apk=public_apk or local_apk
    if local_apk:
        firmware=args.mu300_dsp or WORK/'firmware/mu300/agdsp.bin'
        if not firmware.is_file():
            parser.error('Missing MU300 DSP input; select the donor image with --mu300-dsp')
    if build_apk:args.pro_plugin=True
    if not 1<=args.fuzz_seconds<=120:parser.error('fuzz-seconds must be between 1 and 120')
    if public_apk:WORK.mkdir(parents=True,exist_ok=True)
    if not WORK.is_dir():raise ValueError('Existing workspace is missing; select OPENWRT_BUILD_WORKSPACE')
    locks=WORK/'locks';locks.mkdir(exist_ok=True)
    task=datetime.now(timezone.utc).strftime('%Y%m%d-%H%M%S')+'-sip-'+str(os.getpid())
    logs=ROOT/'out/build-logs'/task;logs.mkdir(parents=True)
    state={'task':task,'state':'running','workspace':str(WORK)}
    def save():
        (logs/'status.json').write_text(json.dumps(state,indent=2)+'\n')
        latest=ROOT/'out/build-state';latest.mkdir(parents=True,exist_ok=True)
        temp=latest/'latest.new';temp.write_text(json.dumps(state,indent=2)+'\n');temp.replace(latest/'latest.json')
    save();print('Build log:',logs/'command.log',flush=True)
    # Only Go and this repository's namespaced native output are touched here;
    # no kernel, SDK, rootfs or installer staging is shared with firmware jobs.
    with (locks/'e5-sip-gateway.lock').open('a+') as lock,(logs/'command.log').open('wb') as log:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        def command(argv,env=None):
            log.write(('RUN '+str(argv)+'\n').encode());log.flush()
            subprocess.run(argv,cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
        try:
            check_frontend()
            before=source_inputs()
            if args.mu300_audio:
                # This is a compile-only hardware candidate. Keep its checks
                # scoped to vendor provenance/build/packaging; Go/UI runtime
                # regressions remain available separately via --test-only.
                command(['python3','-m','unittest','discover','-s','tests','-p','test_mu300_audio*.py','-v'])
                module=runpy.run_path(str(ROOT/'tools/mu300_audio.py'))
                result=module['build'](WORK,command,args.mu300_audio)
                if source_inputs()!=before:raise ValueError('Sources changed while building')
                state.update(state='complete',hardware_tested=False,output=str(module['package'](result,ROOT/'out/diagnostics'/task)))
                save();print(json.dumps(state,indent=2));return
            if args.apk_smoke:
                package=args.apk_smoke.resolve()
                if not package.is_file() or package.suffix!='.apk':raise ValueError('Missing APK smoke input')
                fixture=os.environ.get('E5_SIP_SMOKE_IMAGE','u30pro-rootfs:25.12.5')
                command(['docker','image','inspect',fixture])
                smoke=['docker','run','--rm','--platform','linux/arm64','--network','none',
                         '--cap-drop','ALL','--security-opt','no-new-privileges',
                         '-e','E5_SIP_DISPOSABLE_CONTAINER=1','-v',str(ROOT)+':/src:ro',
                         '-v',str(package.parent)+':/candidate:ro']
                if args.apk_smoke_deps:
                    deps=args.apk_smoke_deps.resolve()
                    if not deps.is_dir():raise ValueError('Missing offline fixture dependency cache')
                    smoke+=['-v',str(deps)+':/deps:ro']
                smoke+=['--entrypoint','/bin/sh',fixture]
                if args.apk_smoke_deps:
                    smoke+=['-c','set -eu; apk --no-network --no-scripts add --allow-untrusted /deps/libatomic1-*.apk /deps/libpython3-*.apk /deps/libbz2-*.apk /deps/python3-base-*.apk /deps/python3-light-*.apk; exec /bin/sh "$@"','sh']
                command(smoke+['/src/tests/apk-smoke.sh','/candidate/'+package.name])
                if source_inputs()!=before:raise ValueError('Sources changed during APK smoke test')
                state.update(state='complete',checked_apk=str(package),apk_sha256=digest(package),hardware_tested=False)
                save();print(json.dumps(state,indent=2));return
            if args.arm_smoke:
                archive=args.arm_smoke.resolve()
                if not archive.is_file():raise ValueError('Smoke package is missing')
                fixture=os.environ.get('E5_SIP_SMOKE_IMAGE','u30pro-rootfs:25.12.5')
                command(['docker','image','inspect',fixture])
                command(['docker','run','--rm','--platform','linux/arm64','--network','none',
                         '--cap-drop','ALL','--security-opt','no-new-privileges',
                         '-e','E5_SIP_DISPOSABLE_CONTAINER=1','-v',str(ROOT)+':/src:ro',
                         '-v',str(archive.parent)+':/candidate:ro','--entrypoint','/bin/sh',fixture,
                         '/src/tests/arm64-smoke.sh','/candidate/'+archive.name])
                # Run the shipped CGI under real uhttpd too: direct CGI unit
                # tests cannot catch its Status parser or relay buffering.
                if not shutil.which('openssl'):raise ValueError('OpenSSL is required for the isolated HTTPS CGI test')
                # Windows Docker Desktop can bind the shared D: checkout, but
                # cannot resolve arbitrary paths in the WSL home filesystem.
                scratch=ROOT/'out/diagnostics';scratch.mkdir(parents=True,exist_ok=True)
                with tempfile.TemporaryDirectory(prefix='https-fixture-',dir=scratch) as temp:
                    command(['openssl','req','-x509','-newkey','rsa:2048','-nodes',
                             '-keyout',str(Path(temp)/'fixture.key'),'-out',str(Path(temp)/'fixture.crt'),
                             '-days','1','-subj','/CN=offline.fixture'])
                    # Disposable TLS fixture only: allow the cap-drop container
                    # to read a host-UID-owned bind mount. No real keys here.
                    os.chmod(temp,0o755)
                    os.chmod(Path(temp)/'fixture.key',0o644)
                    command(['docker','run','--rm','--platform','linux/arm64','--network','none',
                             '--cap-drop','ALL','--security-opt','no-new-privileges',
                             '-e','E5_SIP_DISPOSABLE_CONTAINER=1','-v',str(ROOT)+':/src:ro',
                             '-v',str(temp)+':/fixture:ro','-v',str(archive.parent)+':/candidate:ro',
                             '--entrypoint','/bin/sh',fixture,'/src/tests/uhttpd-smoke.sh','/candidate/'+archive.name])
                if source_inputs()!=before:raise ValueError('Sources changed during the smoke check')
                state.update(state='complete',checked_archive=str(archive),archive_sha256=digest(archive),hardware_tested=False)
                save();print(json.dumps(state,indent=2));return
            go_version=subprocess.check_output(['go','env','GOVERSION'],cwd=ROOT,text=True).strip()
            command(['go','version'])
            if args.fuzz_only:
                for package,target in [('openapi','FuzzStrictJSON'),('mailbox','FuzzGreetingParts'),('sip','FuzzSIPMessage')]:
                    command(['go','test','-run','^$','-fuzz',target,'-fuzztime',str(args.fuzz_seconds)+'s','-parallel','2','./internal/'+package])
                if source_inputs()!=before:raise ValueError('Sources changed during fuzz testing')
                state.update(state='complete',hardware_tested=False,go_version=go_version);save();print(json.dumps(state,indent=2));return
            command(['go','test','-race','-count=1','./...'])
            command(['go','vet','./...'])
            for view in sorted(list((ROOT/'openwrt/root/www/luci-static/resources/view/e5-sip').glob('*.js'))+list((ROOT/'openwrt/root/www/luci-static/resources/e5-sip').glob('*.js'))+list((ROOT/'openwrt/root/www/luci-static/resources/preload').glob('*.js'))):
                command(['node','--check',str(view)])
            command(['node','tests/panel.cjs'])
            command(['node','tests/local-pages.cjs'])
            command(['node','tests/audio-levels.cjs'])
            command(['node','tests/incoming.cjs'])
            command(['node','tests/media-player.cjs'])
            command(['node','tests/api-panel.cjs'])
            command(['python3','-m','unittest','discover','-s','tests','-p','test_*.py','-v'])
            translations=catalogs()
            for path in (ROOT/'openwrt/root/usr/share').rglob('*.json'):json.loads(path.read_text())
            if args.pro_audio_vendor or args.pro_audio_stack:
                module=runpy.run_path(str(ROOT/'tools/pro_audio_vendor.py'))
                result=module['build'](WORK,command,stack=args.pro_audio_stack)
                helper=None
                if args.pro_audio_stack:
                    helper=result/'e5-sip-pro-audio'
                    env=go_environment(CGO_ENABLED='0',GOOS='linux',GOARCH='arm64')
                    command(['go','build','-trimpath','-ldflags=-s -w','-o',str(helper),'./cmd/e5-sip-pro-audio'],env)
                    head=helper.read_bytes()[:64]
                    if head[:6]!=b'\x7fELF\x02\x01' or struct.unpack_from('<H',head,18)[0]!=183:raise ValueError('Expected ARM64 DSP helper')
                if source_inputs()!=before:raise ValueError('Sources changed while building')
                state['output']=str(module['package'](result,ROOT/'out/diagnostics'/task,helper=helper))
            elif args.pro_audio_core:
                module=runpy.run_path(str(ROOT/'tools/pro_audio_core.py'))
                result=module['build'](WORK,command)
                if source_inputs()!=before:raise ValueError('Sources changed while building')
                archive=module['package'](result,ROOT/'out/diagnostics'/task)
                state['output']=str(archive)
            elif args.pcm_probe or args.mu300_pcm_probe:
                native=WORK/'native/e5-sip-gateway';native.mkdir(parents=True,exist_ok=True)
                name='e5-sip-mu300-pcm-probe' if args.mu300_pcm_probe else 'e5-sip-pcm-probe'
                binary=native/name
                env=go_environment(CGO_ENABLED='0',GOOS='linux',GOARCH='arm64')
                command(['go','build','-trimpath','-ldflags=-s -w','-o',str(binary),'./cmd/'+name],env)
                head=binary.read_bytes()[:64]
                if head[:6]!=b'\x7fELF\x02\x01' or struct.unpack_from('<H',head,18)[0]!=183:raise ValueError('Expected aarch64 ELF')
                if source_inputs()!=before:raise ValueError('Sources changed while building')
                destination=ROOT/'out/diagnostics'/task;destination.mkdir(parents=True)
                shutil.copy2(binary,destination/binary.name)
                (destination/'BUILD.json').write_text(json.dumps(dict(inputs=before,binary_sha256=digest(binary),hardware_tested=False),indent=2)+'\n')
                state['output']=str(destination)
            elif not args.test_only:
                native=WORK/'native/e5-sip-gateway';native.mkdir(parents=True,exist_ok=True)
                binary=native/'e5-sip-gateway'
                env=go_environment(CGO_ENABLED='0',GOOS='linux',GOARCH='arm64')
                command(['go','build','-trimpath','-ldflags=-s -w','-o',str(binary),'./cmd/e5-sip-gateway'],env)
                head=binary.read_bytes()[:64]
                if head[:6]!=b'\x7fELF\x02\x01' or struct.unpack_from('<H',head,18)[0]!=183:raise ValueError('Expected aarch64 ELF')
                catalog=runpy.run_path(str(ROOT/'tools/catalog.py'))
                lmos={}
                for language,entries in translations.items():
                    target=native/('e5-sip.'+catalog['LANGUAGES'][language]+'.lmo')
                    catalog['write_catalog'](target,language,entries)
                    if target.exists():lmos[target.name]=target.read_bytes()
                manifest=dict(format=1,stage='call-sms-development',hardware_tested=False,inputs=before,go_version=go_version,
                              binary_sha256=digest(binary),features=['sip-register-unregister-udp-tcp','per-request-digest-auth','luci-panel',
                              'sim-account-mapping','incoming-outgoing-call-state-machine','pcmu-rtp','rfc4733-info-dtmf',
                              'alsa-stock-profile-backend','reference-voice-pcm-writer','native-post-pcm-dsp-reapply',
                              'prepared-capture-start-handshake','direct-alsa-capture-readback','t551m-validated-media-auto-init',
                              'played-pcm-echo-reference','explicit-mixed-capture-protection',
                              'sms-message-send','durable-incoming-sms-queue','call-owner-recovery','linphone-qr-provisioning','expiring-revocable-binding-codes',
                              'luci-account-filters','confirmed-password-rotation','manual-connection-details','unsaved-form-preservation','webrtc-pcmu-dtls-srtp','authenticated-local-control-socket','microphone-before-call',
                              'web-call-owner-arbiter','event-driven-voicemail','voicemail-recording-overlapping-greeting-with-reduced-level-mix','configurable-voicemail-mix-volume','per-slot-voicemail-number-glob-whitelist','event-driven-automatic-cellular-recordings','authenticated-registered-client-internal-calls','greeting-upload-validation','manual-duplex-call-recordings','private-contacts-and-call-history','browser-independent-mic-speaker-mute-and-levels','actual-dtmf-result','local-call-tone-feedback','vendored-wavesurfer-player','private-recording-crud-download','interrupted-recording-recovery',
                              'scoped-revocable-api-keys','https-rest-openapi-v1','event-driven-sse-replay','durable-idempotent-api-operations','api-webrtc-owner-policy','api-voicemail-recordings-management','python-standard-library-client',
                              'luci-global-incoming-sse','rpcd-session-acl-validation','single-use-https-answer-handoff','microphone-free-incoming-rejection','shared-multi-tab-incoming-stream'],
                              pending_hardware=['per-device-alsa-duplex-media-profile','web-browser-real-calls','unattended-cellular-voicemail'],
                              runtime_dependencies=['E5 patched ModemManager','e5-voice-native','e5-sms-send','ALSA amixer','dbus-send'])
                destination=ROOT/'out/releases'/task;destination.mkdir(parents=True)
                archive=destination/('e5-sip-gateway-pro-development-aarch64.tar.gz' if args.pro_plugin else 'e5-sip-gateway-call-sms-development-aarch64.tar.gz')
                mu300_kernel=None
                files={p.relative_to(ROOT/'openwrt/root').as_posix():p.read_bytes() for p in (ROOT/'openwrt/root').rglob('*') if p.is_file() and '__pycache__' not in p.parts and p.suffix not in ('.pyc','.pyo')}
                files=runpy.run_path(str(ROOT/'tools/frontend_assets.py'))['prepare'](files)
                audio_payload=runpy.run_path(str(ROOT/'tools/mu300_payload.py'))
                if public_apk:
                    public=runpy.run_path(str(ROOT/'tools/public_audio.py'))
                    mu300_kernel, specs=public['inputs'](args.mu300_module_profile)
                    if args.rebuild_mu300_modules:
                        del specs['mu300']
                    archive=destination/f'mifi-sip-openwrt-mu300-{mu300_kernel}-aarch64.tar.gz'
                    cache=native/'public-audio'
                    assets={key:public['fetch'](cache,*spec) for key,spec in specs.items()}
                    manifest['mu300_kernel_release']=mu300_kernel
                    manifest['public_audio_assets']={name:{'url':release+'/'+filename,'sha256':checksum}
                        for name,(filename,_,checksum,release) in specs.items()}
                if args.pro_plugin:
                    if public_apk:
                        candidate=assets['pro']
                    else:
                        module=runpy.run_path(str(ROOT/'tools/pro_audio_vendor.py'))
                        result=module['build'](WORK,command,stack=True)
                        candidate=module['package'](result,ROOT/'out/diagnostics'/(task+'-audio'))
                    files.update({'usr/lib/e5-sip/pro-audio/'+name:data
                        for name,data in audio_payload['archive_members'](candidate).items()})
                    if public_apk and 'pro_v610' in assets:
                        files.update({'usr/lib/e5-sip/pro-audio-v610/'+name:data
                            for name,data in audio_payload['archive_members'](assets['pro_v610']).items()})
                    else:
                        v610_layout=ROOT/'tools/audio-build-layout-v610.json'
                        if v610_layout.is_file():
                            try:
                                runpy.run_path(str(ROOT/'tools/pro_audio_layout.py'))['kernel_inputs'](WORK, layout=v610_layout)
                                has_v610=True
                            except Exception:
                                has_v610=False
                            if has_v610:
                                v610_mod=runpy.run_path(str(ROOT/'tools/pro_audio_vendor.py'))
                                v610_res=v610_mod['build'](WORK,command,stack=True,layout=v610_layout,stage_suffix='-v610')
                                v610_cand=v610_mod['package'](v610_res,ROOT/'out/diagnostics'/(task+'-audio-v610'),stage_suffix='-v610')
                                files.update({'usr/lib/e5-sip/pro-audio-v610/'+name:data
                                    for name,data in audio_payload['archive_members'](v610_cand).items()})
                    manifest['features']+=['pro-existing-at-owner','nr0-published-event-observer','sim-scoped-call-lifetimes','native-pro-sms-pool','pro-dsp-native-handshake','pro-hostless-voice-lifecycle']
                    manifest['runtime_dependencies']={'e5':['existing ModemManager/voice/SMS owners','ALSA amixer'],
                        'pro':['existing mu300.modem and mu300-sms owners','bundled modules validated against the actual running kernel; no Build ID allowlist']}
                    manifest['pro_media_default']='product-selected media profile; preserve user overrides'
                    manifest['pro_audio_startup']={'owner':'plugin','entry':'e5-sip-gateway serve',
                        'bundle':'/usr/lib/e5-sip/pro-audio','dsp':'adopt bootloader DSP using native replies; never reset or reload automatically',
                        'firmware_changes_required':False,'temporary_uploads_required':False}
                files['usr/sbin/e5-sip-gateway']=binary.read_bytes()
                files['usr/libexec/e5-sip-mu300-audio']=(ROOT/'tools/mu300_audio_runtime.py').read_bytes()
                if build_apk:
                    if public_apk:
                        firmware=assets['agdsp']
                        firmware_source=manifest['public_audio_assets']['agdsp']['url']
                    if public_apk and not args.rebuild_mu300_modules:
                        candidate=assets['mu300']
                    else:
                        module=runpy.run_path(str(ROOT/'tools/mu300_audio.py'))
                        result=module['build'](WORK,command,args.mu300_module_profile)
                        candidate=module['package'](result,ROOT/'out/diagnostics'/(task+'-mu300-audio'))
                    if not public_apk:
                        firmware_source='local build input'
                    files.update(audio_payload['payload'](
                        candidate,firmware,firmware_source=firmware_source,kernel_release=mu300_kernel))
                    manifest['features']+=['mu300-existing-modem-owner','mu300-donor-dsp-and-audio-modules','mu300-live-pcm-capability-detection']
                    manifest['runtime_dependencies']['mu300']=['existing mu300.modem and SMS owners','python3-light','actual reserved audio RAM when loading the bundled DSP']
                    manifest['mu300_audio_startup']={'owner':'plugin','bundle':'/usr/lib/e5-sip/mu300-audio',
                        'adopt_existing_audio':True,'version_or_model_allowlist':False,'automatic_partition_writes':False,
                        'first_install_requirement':'Working existing audio, or audio DDR reserved at boot for plugin-owned DSP loading'}
                for name,data in lmos.items():files['usr/lib/lua/luci/i18n/'+name]=data
                manifest['languages']=list(translations)
                files['BUILD.json']=(json.dumps(manifest,indent=2)+'\n').encode()
                files['LICENSE']=(ROOT/'LICENSE').read_bytes()
                files['usr/share/e5-sip/licenses/THIRD-PARTY-NOTICES']=runpy.run_path(str(ROOT/'tools/vendor-notices.py'))['render']()
                files['usr/share/e5-sip/licenses/go-qrcode-LICENSE']=(ROOT/'vendor/github.com/skip2/go-qrcode/LICENSE').read_bytes()
                files['SHA256SUMS']=''.join(hashlib.sha256(v).hexdigest()+'  '+k+'\n' for k,v in sorted(files.items())).encode()
                with tarfile.open(archive,'w:gz') as tar:
                    for name,data in sorted(files.items()):
                        info=tarfile.TarInfo(name);info.size=len(data);info.mtime=315619200
                        info.mode=0o755 if name=='usr/sbin/e5-sip-gateway' or name.startswith(('etc/init.d/','etc/uci-defaults/','usr/libexec/rpcd/','www/cgi-bin/')) else 0o644
                        tar.addfile(info,io.BytesIO(data))
                with tarfile.open(archive) as tar:
                    for name,data in files.items():
                        if tar.extractfile(name).read()!=data:raise ValueError('Archive validation failed: '+name)
                if build_apk:
                    runpy.run_path(str(ROOT/'tools/package_apk.py'))['build'](
                        files,destination,command,
                        sdk_volume=(args.apk_sdk_volume or 'e5-openwrt-src') if local_apk else None,
                        builder_image=args.apk_builder_image or ('ubuntu:26.04' if local_apk else None),
                        mu300_kernel=mu300_kernel)
                if source_inputs()!=before:raise ValueError('Sources changed while building')
                (destination/'SHA256SUMS').write_text(''.join(digest(p)+'  '+p.name+'\n' for p in sorted(destination.iterdir()) if p.is_file() and p.suffix in ('.gz','.apk')))
                (native/'build.json').write_text(json.dumps(manifest,indent=2)+'\n')
                state['output']=str(destination)
            state['state']='complete';save()
        except BaseException as error:
            state.update(state='failed',error=str(error));save();raise
    print(json.dumps(state,indent=2))

if __name__=='__main__':main()
