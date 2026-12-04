#!/usr/bin/env python3
"""Compare all 640 elements against STEP 171 Hugging Face hooks."""
import argparse,re
from pathlib import Path
import numpy as np
p=argparse.ArgumentParser();p.add_argument('log',type=Path);a=p.parse_args()
s=a.log.read_text(encoding='utf-8-sig')
root=Path('validation/gemma-270m-q8-ref')
refs={}
for case in ('hello','chirashi'):
    with np.load(root/f'{case}-step00.npz') as z:
        ids=z['input_ids'][0]
        # Gemma3TextScaledWordEmbedding returns the scaled embedding.
        for token in (2,85141,25057):
            where=np.flatnonzero(ids==token)
            if len(where):
                i=where[0]
                refs[token]=(z['model.embed_tokens'][0,i].copy(),z['model.layers.0.input_layernorm'][0,i].copy())
pattern=r'GEMMA_TOKEN:\s*0x([0-9a-fA-F]+)\s+GEMMA_EMBED:([0-9a-fA-F,]+)\s+GEMMA_NORM:([0-9a-fA-F,]+)'
seen=set();ok=True
for t,*vectors in re.findall(pattern,s):
    token=int(t,16)
    if token not in refs or token in seen: raise SystemExit('Unexpected/duplicate token')
    seen.add(token)
    for name,raw,ref in zip(('embedding','rmsnorm'),vectors,refs[token]):
        x=np.array([int(v,16) for v in raw.split(',')],dtype=np.uint32).view(np.float32)
        assert x.shape==ref.shape==(640,)
        err=np.abs(x.astype(np.float64)-ref)
        good=np.isfinite(x).all() and np.isfinite(ref).all() and np.allclose(x,ref,rtol=2e-5,atol=2e-5)
        print(f'[{"PASS" if good else "FAIL"}] token={token} {name}: max_abs={err.max():.9g} rmse={np.sqrt(np.mean(err**2)):.9g}')
        ok &= bool(good)
if seen!={2,85141,25057} or '[DONE] Gemma STEP 173' not in s or '[FAIL]' in s: ok=False
print('[PASS] STEP 173 numerical comparison' if ok else '[FAIL] STEP 173 numerical comparison')
raise SystemExit(0 if ok else 1)
