#!/usr/bin/env python3
"""Inventory historical serial evidence; counts are markers, not unique tests."""
import argparse, hashlib, re
from pathlib import Path

def inspect(p):
    raw=p.read_bytes(); s=raw.decode('utf-8-sig',errors='replace')
    def value(key):
        m=re.search(r'^Configured '+key+r':\s*0x([0-9a-f]+)',s,re.M|re.I)
        return str(int(m[1],16)) if m else '—'
    model=re.search(r'^Model FNV1a64: 0x([0-9A-F]+)',s,re.M)
    names={'9211CD97A9DF4B7C':'Qwen3 1.7B','C4C07230A15D2675':'Gemma3 270M','7F963E8E6502EE2F':'Gemma3 1B'}
    source=re.search(r'^\[config\] (\w+)',s,re.M)
    markers=['VM fragmented mapping, read/write, release and reuse','VM remote TLB remap on all online APs','Live VM allocator bridge and release']
    vm=all('[PASS] '+m in s for m in markers)
    smp=any('[PASS] '+m in s for m in ['Gemma SMP regression complete','Multicore forward logits bitwise checksum comparison'])
    failures=re.findall(r'\[(?:FAIL|FATAL)\][^\r\n]*',s)
    return [p.name,names.get(model[1],'unknown') if model else 'unknown',source[1] if source else '—',*(value(k) for k in ['ContextSize','Cores','MaxTokens']),str(s.count('[PASS]')),str(len(failures)), 'PASS' if vm else 'missing','PASS' if smp else 'missing',hashlib.sha256(raw).hexdigest()],failures

def main():
    ap=argparse.ArgumentParser();ap.add_argument('logs',nargs='+',type=Path);a=ap.parse_args()
    print('| Log | Model | Config | Context | Cores | MaxTokens | PASS markers | FAIL/FATAL | VM markers | SMP completion | SHA256 |')
    print('|'+'---|'*11)
    errors=[]
    for p in a.logs:
        row,failures=inspect(p);print('| '+' | '.join(row)+' |');errors.extend((p.name,f) for f in failures)
    print('\nFailure evidence:')
    for name,f in errors: print(f'- {name}: {f}')
if __name__=='__main__': main()
