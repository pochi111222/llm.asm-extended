#!/usr/bin/env python3
"""Recompute RC1 VM numerical regression from preserved operator logs.
These are RC1 results, never evidence of RC2 execution or HF equivalence.
"""
import re, hashlib
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
DIR=ROOT/'validation/step258/rc1'
def read(p): return p.read_text(encoding='utf-8-sig')
def pairs(s,h,t):
    return [(a.upper(),b.upper()) for a,b in zip(re.findall(r'^'+h+r':\s*0x([0-9A-Fa-f]+)',s,re.M),re.findall(r'^'+t+r':\s*0x([0-9A-Fa-f]+)',s,re.M),strict=True)]
def smp(s):
    return [pairs(x,'SMP_LOGITS_HASH','SMP_TOKEN') for x in re.split(r'^SMP_TEST_CORES:.*$',s,flags=re.M)[1:]]
def main():
    files=[DIR/f'v1.7-0{i}.txt' for i in range(1,5)]
    q,n,g270,g1=map(read,files)
    for p in files: print(p.name,hashlib.sha256(p.read_bytes()).hexdigest())
    for log,model in [(q,'9211CD97A9DF4B7C'),(n,'C4C07230A15D2675'),(g270,'C4C07230A15D2675'),(g1,'7F963E8E6502EE2F')]:
        assert 'step257-rc1' in log and 'Kernel model FNV1a64: 0x'+model in log
        assert not re.search(r'\[(FAIL|FATAL)\]',log)
    q1=pairs(q,'Logits FNV1a64','Next token'); old=pairs(read(ROOT/'validation/step219/qwen.txt'),'Logits FNV1a64','Next token')
    assert len(q1)==len(old)==16 and q1==old and q1==q1[:4]*4
    print('PASS RC1 Qwen: 16/16 hash-token pairs vs STEP219; all four core counts')
    for log,name in [(g270,'gemma270'),(g1,'gemma1b')]:
        curr=smp(log); old=smp(read(ROOT/f'validation/step219/{name}.txt'))
        assert len(curr)==len(old)==4 and all(len(x)==46 for x in curr+old)
        assert curr==old and all(x==curr[0] for x in curr)
        assert '[PASS] Gemma SMP regression complete' in log and 'GEN_TOKENS:' in log
        print(f'PASS RC1 {name}: 184/184 pairs vs STEP219; 138/138 vs one core; serial generation')
    groups={}
    for x in re.split(r'^G178_CASE:.*$',n,flags=re.M)[1:]:
        run=re.search(r'^G178_RUN:\s*0x([0-9A-Fa-f]+)',x,re.M); assert run
        groups.setdefault(int(run[1],16),[]).extend(pairs(x,'G178_HASH','G178_TOKEN'))
    assert set(groups)=={0,1} and len(groups[0])==len(groups[1])==46 and groups[0]==groups[1]==smp(g270)[0]
    print('PASS RC1 Gemma270 numeric replay: 46/46 pairs; match SMP boot')
    for name,log in [('Qwen',q),('Gemma270',g270),('Gemma1B',g1)]:
        assert '[net] admission failed: PCI device already active; serial only' in log
        print('FAIL RC1 '+name+' NIC admission (observed); DHCP/TCP/Web NOT_RUN')
    print('RC2 firmware/VM execution NOT_RUN; no release verdict')
if __name__=='__main__':main()
