"""Resolve explicitly registered kernel inputs; no firmware-version allowlist."""
import json
import os
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]


def kernel_inputs(workspace, layout=None):
    workspace=Path(workspace).resolve()
    config=Path(layout) if layout else Path(os.environ.get('E5_SIP_AUDIO_BUILD_LAYOUT',ROOT/'tools/audio-build-layout.json'))
    data=json.loads(config.read_text(encoding='utf-8'))
    if data.get('format')!=1:
        raise ValueError('Invalid audio build layout')
    result=[]
    for key in ('source','objects'):
        path=Path(data[key].format(workspace=str(workspace))).resolve()
        if not path.is_relative_to(workspace) or path==workspace or not path.is_dir():
            raise ValueError('Missing/invalid registered audio kernel '+key+': '+str(path))
        result.append(path)
    if result[0]==result[1] or result[0].is_relative_to(result[1]) or result[1].is_relative_to(result[0]):
        raise ValueError('Kernel source and objects must remain separate')
    return tuple(result)
