#!/usr/bin/env python3
"""Replay STEP199 SMP decisions on the native single-core C/NASM runtime."""
import ctypes as C
import hashlib
import re
import sys
from pathlib import Path
import numpy as np

PROMPTS = [[2,105,2364,107,85141,106,107,105,4368,107],
 [2,105,2364,107,25057,237010,184492,236945,71394,142122,113040,15142,236924,106,107,105,4368,107]]

def parse(s):
    if '[PASS] Gemma SMP regression complete' not in s or '[FAIL]' in s:
        raise ValueError('OS regression missing or failed')
    blocks = re.split(r'SMP_TEST_CORES:\s*0x([0-9a-fA-F]+)', s)
    if len(blocks)!=9: raise ValueError('Expected four core blocks')
    baseline = None
    for i in range(4):
        if int(blocks[2*i+1],16)!=i+1: raise ValueError('Core order')
        t=blocks[2*i+2]
        cases=re.split(r'\[PASS\] Gemma SMP case hashes, tokens, guards and future KV',t)
        if len(cases)!=3: raise ValueError('Missing case PASS')
        rows=[]
        for j in range(2):
            part=cases[j]
            r=[(int(h,16),int(k,16)) for h,k in re.findall(r'SMP_LOGITS_HASH:\s*0x([0-9a-fA-F]+)\s*SMP_TOKEN:\s*0x([0-9a-fA-F]+)',part)]
            if len(r)!=[14,32][j] or any(k>=262144 for h,k in r): raise ValueError('Unexpected decision count or ID')
            if int(re.search(r'SMP_CASE:\s*0x([0-9a-fA-F]+)',part)[1],16)!=j or int(re.search(r'SMP_COUNT:\s*0x([0-9a-fA-F]+)',part)[1],16)!=len(r): raise ValueError('Case metadata mismatch')
            rows.append(r)
        if baseline is None: baseline=rows
        elif rows!=baseline: raise ValueError('OS core mismatch')
    return baseline

def main():
    rows=parse(Path(sys.argv[1]).read_text(encoding='utf-8-sig'))
    print('[PASS] OS 138/138 cross-core decisions',flush=True)
    path=Path('models/gemma-3-1b-it-q8_0.asmbin')
    with path.open('rb') as f: digest=hashlib.file_digest(f,'sha256').hexdigest()
    if digest!='2c734c0f56fdb409e47f316aa8e40db2ea63ea57448f8de29750363f73cdd05e': raise ValueError('Model SHA256 mismatch')
    flags=Path('/proc/cpuinfo').read_text().split('flags',1)[1].splitlines()[0].split()
    if not all(x in flags for x in ('avx2','fma','f16c')): raise RuntimeError('CPU flags missing')
    lib=C.CDLL(str(Path('build/gemma-step178b-host/libgemma178b.so').resolve()))
    lib.host_init.argtypes=[C.c_void_p,C.c_ulonglong]; lib.host_init.restype=C.c_int
    lib.host_reset.argtypes=[]; lib.host_reset.restype=C.c_int
    lib.host_close.argtypes=[]; lib.host_close.restype=None
    lib.host_step.argtypes=[C.c_uint,C.c_uint,C.c_int,C.c_void_p]; lib.host_step.restype=C.c_int
    lib.host_hash.argtypes=[C.c_void_p,C.c_size_t]; lib.host_hash.restype=C.c_uint64
    model=np.memmap(path,mode='r',dtype=np.uint8)
    logits=np.empty(262144,np.float32)
    good=0
    try:
        if not lib.host_init(model.ctypes.data,model.nbytes): raise RuntimeError('host init failed')
        for case,prompt in enumerate(PROMPTS):
            if not lib.host_reset(): raise RuntimeError('host reset failed')
            seq=prompt+[k for h,k in rows[case][:-1]]
            for pos,token in enumerate(seq):
                finish=pos>=len(prompt)-1
                if not lib.host_step(token,pos,int(finish),logits.ctypes.data): raise RuntimeError(f'host step failed {case}:{pos}')
                if not finish: continue
                h,k=rows[case][pos-len(prompt)+1]
                actual=lib.host_hash(logits.ctypes.data,logits.nbytes)
                best=int(np.argmax(logits)); ok=actual==h and best==k and bool(np.isfinite(logits).all())
                good+=ok
                print(f'[{"PASS" if ok else "FAIL"}] case={case} pos={pos} OS={h:016X}/{k} Linux={actual:016X}/{best}',flush=True)
    finally: lib.host_close()
    print(f'[SUMMARY] {good}/46 full-logits hash + argmax + finite',flush=True)
    return 0 if good==46 else 1

if __name__=='__main__': sys.exit(main())
