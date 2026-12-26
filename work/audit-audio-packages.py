import hashlib, json, pathlib, tarfile, re

root = pathlib.Path(__file__).resolve().parents[1]
for version, folder in [('r6','20261110-072056-sip-80127'),('r7','20261110-095344-sip-1046'),('r8','20261110-165441-sip-76925')]:
    path = root/'out/releases'/folder
    record = json.loads((path/'APK-BUILD.json').read_text())
    apk = path/('e5-sip-gateway-0.4.0-'+version+'.apk')
    with tarfile.open(path/'e5-sip-gateway-pro-development-aarch64.tar.gz') as archive:
        binary = archive.extractfile('usr/sbin/e5-sip-gateway').read()
        bundle = json.load(archive.extractfile('usr/lib/e5-sip/pro-audio/BUILD.json'))
        build = json.load(archive.extractfile('BUILD.json'))
        modules_ok = all(hashlib.sha256(archive.extractfile('usr/lib/e5-sip/pro-audio/'+row['file']).read()).hexdigest() == row['sha256'] for row in bundle['modules'].values())
        release = sorted(set(re.findall(rb'vermagic=([^\x00]+)',archive.extractfile('usr/lib/e5-sip/pro-audio/'+next(iter(bundle['modules'].values()))['file']).read())))
    print(json.dumps(dict(version=version,apk_sha_verified=hashlib.sha256(apk.read_bytes()).hexdigest()==record['sha256'],binary_matches_apk_record=hashlib.sha256(binary).hexdigest()==record['files']['usr/sbin/e5-sip-gateway'],modules_verified=modules_ok,kernel=bundle['kernel_release'],vermagic=[x.decode() for x in release],binary_sha=hashlib.sha256(binary).hexdigest(),runtime_dependencies=build.get('runtime_dependencies'),module_count=len(bundle['modules'])),ensure_ascii=False))

deployment=json.loads((root/'out/deployments/20261110-152806-u30pro-r6-admission/deployment.json').read_text())
print('last_recorded_deployment:',deployment['version'])
