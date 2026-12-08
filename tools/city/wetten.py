#!/usr/bin/env python3
"""Makes the street wet in already generated blocks without regenerating them: patches the 'road' and 'paving' materials' roughnessFactor inside every
   assets/models/city/block_*.glb (JSON chunk only; the binary chunk is untouched). Idempotent. Keep the values in sync with gen_city_blocks.base_tile."""
import glob, json, os, struct
HERE = os.path.dirname(os.path.abspath(__file__)); WET = {'road': .4, 'paving': .5}
for f in sorted(glob.glob(os.path.join(HERE, '..', '..', 'assets', 'models', 'city', 'block_*.glb'))):
    d = open(f, 'rb').read(); jl = struct.unpack('<I', d[12:16])[0]; j = json.loads(d[20:20+jl]); rest = d[20+jl:]; ch = 0
    for m in j.get('materials', []):
        if m.get('name') in WET:
            pbr = m.setdefault('pbrMetallicRoughness', {})
            if pbr.get('roughnessFactor') != WET[m['name']]: pbr['roughnessFactor'] = WET[m['name']]; ch += 1
    if not ch: continue
    js = json.dumps(j, separators=(',', ':')).encode(); js += b' '*(-len(js) % 4)
    open(f, 'wb').write(struct.pack('<III', 0x46546C67, 2, 20+len(js)+len(rest)) + struct.pack('<II', len(js), 0x4E4F534A) + js + rest)
    print(os.path.basename(f), 'patched', ch)
