#!/usr/bin/env python3
"""Compare one fresh /trace turn per FAST/COMPAT capture; differences are measurements, not failures."""
import argparse, json, math, re
from pathlib import Path


def trace(path, mode):
    text = path.read_text(encoding='utf-8-sig')
    if re.search(r'\[(?:FAIL|FATAL)\]', text):
        raise ValueError(f'{path}: failure marker')
    modes = re.findall(r'(?m)^\[backend\] (FAST|COMPAT)\b', text)
    if not modes or set(modes) != {mode}:
        raise ValueError(f'{path}: capture /backend and ensure mode {mode}')
    def one(key, pattern):
        values = re.findall(rf'(?m)^{key}:[ \t]*({pattern})[ \t]*\r?$', text)
        if len(values) != 1:
            raise ValueError(f'{path}: expected one {key}')
        return values[0]
    if int(one('TRACE_START_POS', r'0x[0-9A-Fa-f]+'),16) != 0:
        raise ValueError(f'{path}: start from /clear')
    def ids(key):
        value=one(key,r'[0-9,]*')
        return [int(x) for x in value.split(',')] if value else []
    p=ids('PROMPT_TOKENS')
    if not p: raise ValueError(f'{path}: no prompt')
    return dict(prompt=p, generated=ids('GEN_TOKENS'), logits_hash=one('PREFILL_LOGITS_FNV1A64',r'0x[0-9A-Fa-f]+').lower())


def values(path):
    v=[float(x) for x in re.split(r'[,\s]+',path.read_text().strip()) if x]
    if not v or not all(math.isfinite(x) for x in v): raise ValueError('empty/nonfinite logits vector')
    return v


def compare(a,b):
    if a['prompt']!=b['prompt']: raise ValueError('prompt token IDs differ')
    prefix=0
    for x,y in zip(a['generated'],b['generated']):
        if x!=y: break
        prefix+=1
    return dict(prompt_tokens=len(a['prompt']),prefill_hash_equal=a['logits_hash']==b['logits_hash'],generated_equal=a['generated']==b['generated'],common_generated_prefix=prefix,fast_tokens=len(a['generated']),compat_tokens=len(b['generated']),fast_hash=a['logits_hash'],compat_hash=b['logits_hash'])


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('fast',type=Path);p.add_argument('compat',type=Path)
    p.add_argument('--logits',nargs=2,type=Path,metavar=('FAST_VECTOR','COMPAT_VECTOR'),help='optional externally captured raw logits, same token position/order')
    a=p.parse_args()
    try:
        result=compare(trace(a.fast,'FAST'),trace(a.compat,'COMPAT'))
        if a.logits:
            x,y=map(values,a.logits)
            if len(x)!=len(y): raise ValueError('logit vector lengths differ')
            d=[abs(i-j) for i,j in zip(x,y)];peak=max(map(abs,y))
            result['logits']={'count':len(x),'max_abs':max(d),'mean_abs':sum(d)/len(d),'relative_to_compat_peak':max(d)/peak if peak else None,'argmax_equal':max(range(len(x)),key=x.__getitem__)==max(range(len(y)),key=y.__getitem__)}
        print(json.dumps(result,indent=2,allow_nan=False))
    except (ValueError,OSError) as e:
        p.exit(1,f'ERROR: {e}\n')

if __name__=='__main__': main()
