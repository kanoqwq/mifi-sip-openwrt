import os, json, hashlib, pathlib, shlex, time, tarfile, io, sys
import paramiko

ROOT = pathlib.Path(__file__).resolve().parents[1]
client = paramiko.SSHClient()
client.set_missing_host_key_policy(paramiko.AutoAddPolicy())
client.connect('192.168.77.1', username='root', password=os.environ.get('E5_SIP_SSH_PASSWORD','root'), timeout=6, allow_agent=False, look_for_keys=False)
def run(cmd, timeout=30, check=True):
    _, out, err = client.exec_command(cmd, timeout=timeout)
    data = out.read(); error = err.read(); code = out.channel.recv_exit_status()
    if check and code: raise RuntimeError('remote command failed: '+error.decode(errors='replace')[:500])
    return data
try:
    if '--stop-download' in sys.argv:
        assert run("tr '\\0' ' ' < /proc/26350/cmdline").decode().startswith('apk add --allow-untrusted /tmp/e5-sip-gateway-r8-20261111-233612.apk')
        print(run('kill -TERM 26350 29138 2>/dev/null || true').decode())
        sys.exit(0)
    if '--progress' in sys.argv:
        print(run("ps w | grep -E 'apk add|e5-sip-gateway serve|apk.*script|insmod|opkg|wget|uclient' | grep -v grep; for p in /proc/[0-9]*/cmdline; do case $(cat \"$p\" 2>/dev/null | tr '\\0' ' ') in 'apk add --allow-untrusted /tmp/e5-sip-gateway-r8-'*) d=${p%/cmdline}; cat \"$d/wchan\"; cat \"$d/task/${d##*/}/children\";; esac; done",check=False).decode())
        sys.exit(0)
    model=run('cat /etc/mu300/model').decode().strip()
    kernel=run('uname -r').decode().strip()
    version=run('apk info -v e5-sip-gateway',check=False).decode().strip()
    state=json.loads(run("printf '{}\\n' | /usr/sbin/e5-sip-gateway rpc call status"))
    error=run('cat /run/e5-sip/pro-audio.json.error 2>/dev/null',check=False).decode()
    print(json.dumps(dict(model=model,kernel=kernel,version=version,running=state.get('running'),audio_ready=state.get('audio_ready'),audio_reason=state.get('audio_reason'),call_count=len(state.get('calls') or []),bridge_active=(state.get('bridge') or {}).get('active'),initialization_error=error),ensure_ascii=False),flush=True)
    if '--install' in sys.argv:
        assert model=='u30pro' and not state.get('calls') and not (state.get('bridge') or {}).get('active'), 'wrong device or call active'
        source=ROOT/'out/releases/20261110-165441-sip-76925'
        manifest=json.loads((source/'APK-BUILD.json').read_text())
        apk=source/'e5-sip-gateway-0.4.0-r8.apk'
        raw=apk.read_bytes()
        assert hashlib.sha256(raw).hexdigest()==manifest['sha256']
        current=run('sha256sum /usr/sbin/e5-sip-gateway').decode().split()[0]
        known=[]
        for record in (ROOT/'out/releases').glob('*/APK-BUILD.json'):
            item=json.loads(record.read_text())
            if item['files'].get('usr/sbin/e5-sip-gateway')==current: known.append(item['version'])
        print(json.dumps(dict(installed_binary_matches_versions=known)),flush=True)
        stamp=time.strftime('%Y%m%d-%H%M%S')
        record_dir=ROOT/'out/deployments'/(stamp+'-u30pro-r8')
        record_dir.mkdir(parents=True)
        persistent=run('find /etc/e5-sip -type f -exec sha256sum {} \\;').decode()
        files=list(manifest['files'])+['etc/e5-sip']
        existing=[]
        for name in files:
            if run('test -e '+shlex.quote('/'+name)+' && echo yes',check=False).strip()==b'yes': existing.append(name)
        backup=run('tar -czf - -C / '+' '.join(shlex.quote(x) for x in existing),timeout=90)
        with tarfile.open(fileobj=io.BytesIO(backup)) as tar:
            assert tar.extractfile('usr/sbin/e5-sip-gateway')
        (record_dir/'before.tar.gz').write_bytes(backup)
        remote='/tmp/e5-sip-gateway-r8-'+stamp+'.apk'
        inp,out,err=client.exec_command('umask 077; cat > '+shlex.quote(remote),timeout=90)
        inp.channel.sendall(raw); inp.channel.shutdown_write(); out.read(); errors=err.read()
        assert out.channel.recv_exit_status()==0, errors.decode(errors='replace')
        assert run('sha256sum '+remote).decode().split()[0]==manifest['sha256']
        latest=json.loads(run("printf '{}\\n' | /usr/sbin/e5-sip-gateway rpc call status"))
        assert not latest.get('calls') and not (latest.get('bridge') or {}).get('active'), 'call started; update deferred'
        _,output,error_stream=client.exec_command('apk --no-network add --allow-untrusted '+shlex.quote(remote),timeout=180)
        install_out=output.read(); install_error=error_stream.read(); rc=output.channel.recv_exit_status()
        (record_dir/'install.log').write_bytes(install_out+install_error)
        print('APK_INSTALL_RC='+str(rc),flush=True)
        if rc: raise RuntimeError('APK install failed; logs retained at '+str(record_dir))
        verified=0
        for name, digest in manifest['files'].items():
            if name.startswith('etc/uci-defaults/'): continue
            check=run('sha256sum '+shlex.quote('/'+name),check=False).decode().split()
            assert check and check[0]==digest, 'installed file differs: '+name
            verified+=1
        after=run('find /etc/e5-sip -type f -exec sha256sum {} \\;').decode()
        assert sorted(persistent.splitlines())==sorted(after.splitlines()), 'persistent config changed'
        deadline=time.monotonic()+35
        while True:
            status=json.loads(run("printf '{}\\n' | /usr/sbin/e5-sip-gateway rpc call status"))
            if status.get('audio_ready') or time.monotonic()>deadline: break
            time.sleep(1)
        result=dict(state='verified',version='0.4.0-r8',previous_binary_matches=known,package_sha256=manifest['sha256'],config_preserved=True,files_verified=verified,running=status.get('running'),audio_ready=status.get('audio_ready'),audio_reason=status.get('audio_reason'),voice_ready=status.get('voice_ready'),error=run('cat /run/e5-sip/pro-audio.json.error 2>/dev/null',check=False).decode())
        (record_dir/'deployment.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result,ensure_ascii=False),flush=True)
        print('Record: '+str(record_dir),flush=True)
finally:
    client.close()
