#!/usr/bin/env python3
"""Collect the notices of the actually vendored Go dependencies, without network."""
from pathlib import Path
import sys

def render(root=None):
    root=Path(root) if root is not None else Path(__file__).resolve().parents[1]/'vendor'
    names={'license','license.txt','license.md','copying','notice'}
    files=sorted(p for p in root.rglob('*') if p.is_file() and (p.name.lower() in names or p.name.lower().startswith('license-bsd-')))
    if not files:raise ValueError('Vendored licenses are missing')
    return ('Third-party Go dependencies (vendored, version locked in go.mod/go.sum)\n\n'+''.join(
        '==== '+p.relative_to(root).as_posix()+' ====\n'+p.read_text(encoding='utf-8').rstrip()+'\n\n' for p in files)).encode()

if __name__=='__main__':
    if len(sys.argv)!=2:raise SystemExit('usage: vendor-notices.py OUTPUT')
    output=Path(sys.argv[1]);output.parent.mkdir(parents=True,exist_ok=True);output.write_bytes(render())
