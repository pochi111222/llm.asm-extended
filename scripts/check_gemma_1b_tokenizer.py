import json
from pathlib import Path
from transformers import AutoTokenizer
base=Path('models')
a,b=[base/x for x in ('gemma-3-270m-it-bf16','gemma-3-1b-it-bf16')]
x,y=[json.loads((p/'tokenizer.json').read_text()) for p in (a,b)]
assert all(x[k]==y[k] for k in x if k!='added_tokens')
x,y=[{t['id']:t for t in z['added_tokens']} for z in (x,y)]
diff=[i for i in sorted(x.keys()|y.keys()) if x.get(i)!=y.get(i)]
print('Added token differences:',len(diff))
for i in diff[:30]: print(i,x.get(i),y.get(i))
t=AutoTokenizer.from_pretrained(b,local_files_only=True)
r=json.loads(Path('validation/gemma-tokenizer/reference.json').read_text())
for c in r['encode_decode_cases']:
 ids=t.encode(c['input'],add_special_tokens=False)
 assert ids==c['token_ids'],c['id']
 assert t.encode(c['input'],add_special_tokens=True)==c['token_ids_with_special'],c['id']
 assert t.decode(ids,skip_special_tokens=False)==c['decoded'],c['id']
 assert t.decode(ids,skip_special_tokens=True)==c['decoded_skip_special'],c['id']
for c in r['chat_cases']:
 text=t.apply_chat_template(c['messages'],tokenize=False,add_generation_prompt=c['add_generation_prompt'])
 assert text==c['rendered'],c['id']
 assert t.encode(text,add_special_tokens=False)==c['token_ids'],c['id']
print('[PASS] 65 text and 10 chat reference cases')
