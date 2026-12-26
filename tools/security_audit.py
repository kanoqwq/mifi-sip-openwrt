#!/usr/bin/env python3
"""Scan the shipped Go target and pinned browser dependencies; never contact hardware."""
import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import subprocess
import urllib.request

ROOT=Path(__file__).resolve().parents[1]
WORK=Path(os.environ.get('OPENWRT_BUILD_WORKSPACE','/home/kano/openwrt-build'))

def objects(text):
    decoder=json.JSONDecoder()
    while text.strip():
        value,end=decoder.raw_decode(text.lstrip())
        yield value
        text=text.lstrip()[end:]

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary',type=Path,help='Also inspect an already-built executable')
    args=parser.parse_args()
    scanner=Path(os.environ.get('GOVULNCHECK_BIN',str(WORK/'native/e5-sip-gateway/audit/bin/govulncheck')))
    if not scanner.is_file():
        raise SystemExit('Install the official golang.org/x/vuln/cmd/govulncheck@v1.8.0 into OPENWRT_BUILD_WORKSPACE/native/e5-sip-gateway/audit/bin, or set GOVULNCHECK_BIN')
    destination=ROOT/'out/security-reports'/datetime.now(timezone.utc).strftime('%Y%m%d-%H%M%S')
    destination.mkdir(parents=True)
    summary={'hardware_access':False,'scans':[]}
    jobs=[('source',['-json','./cmd/e5-sip-gateway'])]
    if args.binary:jobs.append(('binary',['-json','-mode=binary',str(args.binary.resolve())]))
    for name,arguments in jobs:
        env=dict(os.environ,GOOS='linux',GOARCH='arm64',CGO_ENABLED='0')
        run=subprocess.run([str(scanner),*arguments],cwd=ROOT,env=env,capture_output=True,text=True,timeout=300)
        (destination/(name+'.json')).write_text(run.stdout,encoding='utf-8')
        (destination/(name+'.stderr.txt')).write_text(run.stderr,encoding='utf-8')
        if run.returncode not in (0,3):raise SystemExit('Scanner failed; inspect '+str(destination))
        rows=list(objects(run.stdout))
        config=next((v['config'] for v in rows if 'config' in v),{})
        advisories={v['osv']['id']:v['osv'] for v in rows if 'osv' in v}
        findings={}
        for row in rows:
            if 'finding' not in row:continue
            f=row['finding'];item=findings.setdefault(f['osv'],{'id':f['osv'],'summary':advisories.get(f['osv'],{}).get('summary'),'symbol_reported':False,'modules':[],'fixes':[]})
            trace=f.get('trace',[{}])[0]
            item['symbol_reported']|=bool(trace.get('function'))
            item['modules']=sorted(set(item['modules']+[trace.get('module','')]))
            item['fixes']=sorted(set(item['fixes']+[f.get('fixed_version','')]))
        summary['scans'].append({'kind':name,'config':config,'findings':list(findings.values()),'symbol_findings':sum(v['symbol_reported'] for v in findings.values())})
    frontend=json.loads((ROOT/'tools/frontend-inputs.json').read_text())
    request=urllib.request.Request('https://registry.npmjs.org/-/npm/v1/security/advisories/bulk',json.dumps({k:[v['version']] for k,v in frontend.items()}).encode(),headers={'Content-Type':'application/json'},method='POST')
    with urllib.request.urlopen(request,timeout=30) as response:advisories=json.load(response)
    (destination/'npm-advisories.json').write_text(json.dumps(advisories,indent=2),encoding='utf-8')
    summary['frontend']={'versions':{k:v['version'] for k,v in frontend.items()},'advisory_groups':len(advisories)}
    (destination/'summary.json').write_text(json.dumps(summary,indent=2)+'\n',encoding='utf-8')
    print('Security report:',destination)
    print(json.dumps({'go_symbol_findings':{v['kind']:v['symbol_findings'] for v in summary['scans']},'frontend_advisory_groups':len(advisories)}))
    if advisories or any(v['symbol_findings'] for v in summary['scans']):raise SystemExit(1)

if __name__=='__main__':main()
