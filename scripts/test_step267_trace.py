import tempfile
from pathlib import Path
from compare_step267 import trace,compare
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)/'a';q=Path(tmp)/'b'
    template='[backend] {} (test)\nTRACE_START_POS: 0x0\nPROMPT_TOKENS:1,2\nPREFILL_LOGITS_FNV1A64: 0x{}\nGEN_TOKENS:{}\n'
    p.write_text(template.format('FAST','123','4,5'));q.write_text(template.format('COMPAT','456','4,6'))
    a,b=trace(p,'FAST'),trace(q,'COMPAT');r=compare(a,b)
    assert not r['prefill_hash_equal'] and not r['generated_equal'] and r['common_generated_prefix']==1
    for bad in (template.format('FAST','456','4,6'),template.format('COMPAT','456','4,6').replace('0x0','0x1'),template.format('COMPAT','456','4,6')+'[FAIL]'):
        q.write_text(bad)
        try: trace(q,'COMPAT')
        except ValueError: pass
        else: raise AssertionError('bad trace accepted')
    b['prompt']=[2,1]
    try: compare(a,b)
    except ValueError: pass
    else: raise AssertionError('mismatched prompts accepted')
print('PASS trace comparison: mode / clean start / prompt match / differing hashes and generated tokens')
