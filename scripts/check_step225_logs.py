"""Check a serial log for expected config and completed boot/SMP tests."""
import argparse,re
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('log');p.add_argument('--source',choices=['ISO','external','defaults'],required=True);p.add_argument('--context',type=int,required=True);p.add_argument('--cores',type=int,required=True);p.add_argument('--max-tokens',type=int,required=True);a=p.parse_args()
s=Path(a.log).read_text(encoding='utf-8-sig',errors='replace')
checks={'no FAIL/FATAL':not re.search(r'\[(FAIL|FATAL)\]',s),'source':re.findall(r'^\[config\] (ISO|external|defaults)\s*$',s,re.M)==[a.source]}
for key,value in [('ContextSize',a.context),('Cores',a.cores),('MaxTokens',a.max_tokens)]:
 m=re.findall(r'Configured '+key+r':\s*0x([0-9a-fA-F]+)',s);checks[key]=len(m)==1 and int(m[0],16)==value
for marker in ['Kernel model checksum','VM fragmented mapping, read/write, release and reuse','VM remote TLB remap on all online APs','Live VM allocator bridge and release']:
 checks[marker]='[PASS] '+marker in s
checks['SMP regression']=any('[PASS] '+m in s for m in ['Gemma SMP regression complete','Multicore forward logits bitwise checksum comparison'])
checks['interactive prompt']=bool(re.search(r'(?m)^asm-llm>\s*\Z',s))
if 'Architecture: Gemma3' in s:
 groups=re.split(r'SMP_TEST_CORES:\s*0x[0-9a-fA-F]+',s)[1:]; pairs=[re.findall(r'SMP_(LOGITS_HASH|TOKEN):\s*0x([0-9a-fA-F]+)',g) for g in groups];checks['Gemma SMP hashes/tokens']=len(pairs)==4 and all(len(x)==92 and x==pairs[0] for x in pairs)
for k,v in checks.items():print(('PASS' if v else 'FAIL')+': '+k)
print(f'{sum(checks.values())}/{len(checks)} checks passed');raise SystemExit(not all(checks.values()))
