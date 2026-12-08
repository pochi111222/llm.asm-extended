"""Regression for model-aware cached/rebuilt-prefix comparison."""
from compare_step257_serial import extract

def turn(start,prompt,gen,ctx,hash_):
    return (f'TRACE_START_POS: 0x{start:X}\nPROMPT_TOKENS:{prompt}\n'
            f'PREFILL_LOGITS_FNV1A64: 0x{hash_}\nGEN_TOKENS:{gen}\n[chat] ctx={ctx}/2048\n')
first=turn(0,'1,2','3,4',4,'ABCD')
base=first+turn(4,'1,2,3,4,5,6','7',7,'BCDE')
inter=first+turn(0,'1,2,3,4,5,6','7',7,'BCDE')
assert extract(base,'gemma3-270m')==extract(inter,'gemma3-270m',True)
assert extract(base,'gemma3-1b')!=extract(inter.replace('0xBCDE','0xBCDF'),'gemma3-1b',True)
for bad in [inter.replace('1,2,3,4,5,6','9,2,3,4,5,6'),inter.replace('ctx=7','ctx=8'),base]:
    try: extract(bad,'gemma3-270m',True)
    except ValueError: pass
    else: raise AssertionError('bad trace accepted')
assert extract(base)==extract(base)
try:extract(inter)
except ValueError:pass
else:raise AssertionError('Qwen zero position accepted')
print('PASS: strict model-aware two-turn trace comparison; lost transcript, incorrect context, wrong prefix and hash mismatch rejected')
