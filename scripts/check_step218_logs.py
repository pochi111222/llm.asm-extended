"""Check three serial logs from STEP218, one per model. No hardware access."""
import argparse, re, sys
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('qwen');p.add_argument('gemma270');p.add_argument('gemma1b');a=p.parse_args()
expected=[('9211CD97A9DF4B7C','7DE53DE1D7A94553','89015,6313,32234,15322,124038,135384,1773,130967,32234,44934,132322,126241,124186,137652,31049,11319'),('C4C07230A15D2675','17C17D73833E5E3A','85141,237354,98662,203956,239542,236985,17125,41277,17442,237116,237536,103453,107'),('7F963E8E6502EE2F','60763D5229A3A70C','85141,237354,98662,203956,239542,236985,17125,41277,17442,237116,237536,240782,107')]
# Require the same hello trace twice (1 and 4 cores), and memory reports before/after.
failed=0
for name,path,(model,h,ids) in zip(('Qwen','Gemma270','Gemma1B'),(a.qwen,a.gemma270,a.gemma1b),expected):
 s=Path(path).read_text(encoding='utf-8-sig',errors='replace'); checks={
 'no fatal/fail':not re.search(r'\[(?:FAIL|FATAL)\]',s),
 'model checksum':bool(re.search(r'Kernel model FNV1a64:\s*0x'+model,s,re.I)),
 'four CPUs':bool(re.search(r'Online CPUs:\s*0x0*4\b',s,re.I)),
 'fragmented mapping':'[PASS] VM fragmented mapping, read/write, release and reuse' in s,
 'remote TLB':'[PASS] VM remote TLB remap on all online APs' in s,
 'live release':'[PASS] Live VM allocator bridge and release' in s,
 'hello hashes':len(re.findall(r'PREFILL_LOGITS_FNV1A64:\s*0x'+h,s,re.I))>=2,
 'hello tokens':len(re.findall(r'GEN_TOKENS:\s*'+re.escape(ids)+r'\s*$',s,re.M))>=2,
 }
 vals=re.findall(r'VM physical free bytes:\s*0x([0-9a-f]+)',s,re.I)
 checks['stable free memory']=len(vals)>=3 and len(set(vals[-3:]))==1
 checks['model SMP regression']=('[PASS] Multicore forward logits bitwise checksum comparison' if name=='Qwen' else '[PASS] Gemma SMP regression complete') in s
 for k,v in checks.items(): print(f'{name}: {"PASS" if v else "FAIL"}: {k}');failed+=not v
sys.exit(bool(failed))
