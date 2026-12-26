import hashlib
import json
import runpy
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

MODULE=runpy.run_path(str(Path(__file__).resolve().parents[1]/'tools/package_apk.py'))

class APK(unittest.TestCase):
    def files(self):
        code=b'module-fixture'
        bundle={'format':1,'kernel_build_id':'fixture','load_order':['fixture'],
                'modules':{'fixture':{'file':'modules/fixture.ko','sha256':hashlib.sha256(code).hexdigest()}}}
        files={'BUILD.json':b'{}','LICENSE':b'fixture',
                'usr/sbin/e5-sip-gateway':b'fixture-ELF','usr/lib/e5-sip/pro-audio/BUILD.json':json.dumps(bundle).encode(),
                'usr/lib/e5-sip/pro-audio/modules/fixture.ko':code,
                'etc/init.d/e5-sip-gateway':b'fixture-script','www/cgi-bin/e5-sip-notifications':b'fixture-cgi'}
        prefix='usr/lib/e5-sip/mu300-audio/'
        files[prefix+'BUILD.json']=json.dumps(bundle).encode()
        files[prefix+'modules/fixture.ko']=code
        files[prefix+'agdsp.bin']=b'\0'*4096
        files[prefix+'FIRMWARE.json']=json.dumps({'firmware_sha256':hashlib.sha256(files[prefix+'agdsp.bin']).hexdigest()}).encode()
        files['usr/libexec/e5-sip-mu300-audio']=b'fixture bootstrap'
        return files

    def test_common_package_keeps_private_runtime_data_out(self):
        data=MODULE['payload'](self.files())
        self.assertNotIn('BUILD.json',data)
        self.assertIn('usr/share/e5-sip/BUILD.json',data)
        self.assertFalse(any('mu300-trial' in name or name.endswith('/TRIAL.json') for name in data))
        self.assertEqual(data['lib/apk/packages/e5-sip-gateway.conffiles'],b'/etc/e5-sip/\n')
        self.assertEqual(MODULE['file_mode']('usr/sbin/e5-sip-gateway'),0o755)
        self.assertEqual(MODULE['file_mode']('www/cgi-bin/e5-sip-notifications'),0o755)
        self.assertEqual(MODULE['file_mode']('usr/lib/e5-sip/pro-audio/modules/fixture.ko'),0o644)
        f=self.files();f['etc/e5-sip/config.json']=b'secret'
        with self.assertRaises(ValueError):MODULE['payload'](f)

    def test_universal_package_rejects_missing_or_changed_pro_bundle(self):
        for change in ('no-manifest','missing-module','changed-module','missing-order'):
            f=self.files()
            if change=='no-manifest':del f['usr/lib/e5-sip/pro-audio/BUILD.json']
            elif change=='missing-module':del f['usr/lib/e5-sip/pro-audio/modules/fixture.ko']
            elif change=='changed-module':f['usr/lib/e5-sip/pro-audio/modules/fixture.ko']=b'changed'
            else:
                p=json.loads(f['usr/lib/e5-sip/pro-audio/BUILD.json']);p['load_order']=[]
                f['usr/lib/e5-sip/pro-audio/BUILD.json']=json.dumps(p).encode()
            with self.subTest(change=change),self.assertRaises(ValueError):MODULE['payload'](f)

    def test_universal_package_cannot_omit_mu300_assets(self):
        prefix='usr/lib/e5-sip/mu300-audio/'
        for member in ('BUILD.json','modules/fixture.ko','agdsp.bin','FIRMWARE.json'):
            with self.subTest(member=member):
                f=self.files();del f[prefix+member]
                with self.assertRaises(ValueError):MODULE['payload'](f)
        f=self.files();f[prefix+'agdsp.bin']=b'altered'+b'\0'*(4096-7)
        with self.assertRaises(ValueError):MODULE['payload'](f)
        f=self.files();f[prefix+'modules/fixture.ko']=b'altered'
        with self.assertRaises(ValueError):MODULE['payload'](f)
        f=self.files();del f['usr/libexec/e5-sip-mu300-audio']
        with self.assertRaises(ValueError):MODULE['payload'](f)

    @unittest.skipUnless(shutil.which('sh') and os.name=='posix','POSIX package hooks')
    def test_package_lifecycle_does_not_interrupt_an_active_call(self):
        for kind,state in [('idle',{'calls':[]}),('web',{'bridge':{'active':True},'calls':[]}),
                           ('native',{'calls':[{'id':'fixture'}]}),('offline',{})]:
            with self.subTest(kind=kind),tempfile.TemporaryDirectory() as tmp:
                root=Path(tmp);log=root/'calls';script=MODULE['POST_INSTALL']
                cache=root/'luci-indexcache-fixture';cache.write_text('old menu')
                script=script.replace('/tmp/luci-indexcache',str(root/'luci-indexcache'))
                for source,name in [('/usr/sbin/e5-sip-gateway','gateway'),('/etc/init.d/e5-sip-gateway','service'),
                                    ('/etc/init.d/rpcd','rpcd'),('/etc/uci-defaults/95-e5-sip-i18n','language')]:
                    target=root/name
                    if name=='language':body='#!/bin/sh\necho language >> "$HOOK_LOG"\n'
                    else:body='#!'+sys.executable+'\nimport os,sys,json\nwith open(os.environ["HOOK_LOG"],"a") as f:f.write('+repr(name+' ')+ '+" ".join(sys.argv[1:])+"\\n")\nif sys.argv[1:]==["rpc","call","status"]:print(os.environ["FIXTURE_STATE"])\n'
                    target.write_text(body);target.chmod(0o755);script=script.replace(source,str(target))
                selector=root/'jsonfilter'
                selector.write_text('#!'+sys.executable+'\nimport sys,json\ns=json.load(sys.stdin)\np=sys.argv[-1]\nif p=="@":print(json.dumps(s));sys.exit(0)\nx=(s.get("bridge") or {}).get("active") if p=="@.bridge.active" else (s.get("calls") or [{}])[0].get("id")\nif x is None:sys.exit(1)\nprint(str(x).lower() if isinstance(x,bool) else x)\n')
                selector.chmod(0o755)
                hook=root/'hook';hook.write_text(script)
                env=dict(os.environ,PATH=str(root)+os.pathsep+os.environ['PATH'],HOOK_LOG=str(log),FIXTURE_STATE=json.dumps(state),
                         IPKG_NO_SCRIPT='0',IPKG_INSTROOT='/fixture-root' if kind=='offline' else '')
                p=subprocess.run(['sh',str(hook)],env=env,capture_output=True,text=True)
                self.assertEqual(p.returncode,0,p.stderr)
                actions=log.read_text().splitlines() if log.exists() else []
                self.assertEqual('service restart' in actions,kind=='idle')
                if kind=='offline':self.assertEqual(actions,[])
                else:self.assertIn('gateway init',actions);self.assertIn('rpcd reload',actions)
                self.assertEqual(cache.exists(),kind=='offline')

if __name__=='__main__':unittest.main()
