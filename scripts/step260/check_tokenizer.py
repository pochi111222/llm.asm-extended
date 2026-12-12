#!/usr/bin/env python3
"""Compare actual kernel tokenizer + chat renderer against official metadata and reference vectors.
No model weights, PyTorch or remote Python code are loaded.
"""
import ctypes as C
import json, subprocess, sys, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'scripts'))
from export_gemma_v180 import profile, read_json, require
class GT(C.Structure):
    _fields_=[(x,C.c_void_p) for x in ('pool','tokens','hash','merges','added')]+[(x,C.c_uint32) for x in ('count','hcap','mcap','nadded')]
class Message(C.Structure):
    _fields_=[('role',C.c_uint),('text',C.c_char_p),('len',C.c_size_t)]
def load_lib(cc, directory):
    path=Path(directory)/'tokenizer.so'
    subprocess.run([cc,'-O2','-Wall','-Wextra','-Werror','-shared','-fPIC',*[str(ROOT/'04-uefi-loader'/f'{n}.c') for n in ('gemma_tokenizer','gemma_tokenizer_json','gemma_chat')],'-o',str(path)],check=True)
    lib=C.CDLL(str(path)); vp=C.c_void_p; sz=C.c_size_t; ui=C.c_uint32
    for name,args,ret in [('gt_json_arena_bytes',[sz],sz),('gt_json_init_arena',[C.POINTER(GT),vp,sz,vp,sz],C.c_int),('gt_4b_text_profile',[C.POINTER(GT)],C.c_int),('gt_encode',[C.POINTER(GT),vp,sz,C.POINTER(ui),sz,C.c_int],C.c_int),('gt_decode',[C.POINTER(GT),C.POINTER(ui),sz,vp,sz,C.c_int],C.c_int),('gt_chat_render',[C.POINTER(Message),sz,C.c_int,vp,sz],C.c_int)]:
        fn=getattr(lib,name); fn.argtypes=args; fn.restype=ret
    return lib

def render(lib,messages,gen):
    texts=[m['content'].encode() for m in messages]
    a=(Message*len(texts))(*(Message({'user':0,'assistant':1,'system':2}[m['role']],b,len(b)) for m,b in zip(messages,texts)))
    out=C.create_string_buffer(16384); n=lib.gt_chat_render(a,len(a),gen,out,len(out)); require(n>=0,'chat render rejected')
    return out.raw[:n].decode()

def check(root, cc):
    from tokenizers import Tokenizer
    from jinja2.sandbox import ImmutableSandboxedEnvironment
    dims,v,nested=profile(root); require(v==4 and nested,'Expected official multimodal 4B config')
    cfg=read_json(root/'config.json'); generation=read_json(root/'generation_config.json')
    for key,value in {'boi_token_index':255999,'eoi_token_index':256000,'image_token_index':262144}.items():
        require(cfg.get(key)==value,f'{key}: {cfg.get(key)!r}, expected {value}')
    eos=generation.get('eos_token_id'); require(isinstance(eos,list) and set(eos)=={1,106},f'EOS policy differs: {eos!r}')
    p=root/'tokenizer.json'; require(p.stat().st_size<=64*1024**2,'Tokenizer too large'); raw=p.read_bytes()
    ref=Tokenizer.from_file(str(p)); require(ref.get_vocab_size()==262145,'Tokenizer count differs')
    vocab=ref.get_vocab(); require(set(vocab.values())==set(range(262145)),'Tokenizer IDs not contiguous')
    config=read_json(root/'tokenizer_config.json'); template=read_json(root/'chat_template.json')['chat_template'] if (root/'chat_template.json').exists() else config['chat_template']
    require(isinstance(template,str),'Unsupported template representation')
    env=ImmutableSandboxedEnvironment(trim_blocks=True,lstrip_blocks=True)
    def reject(msg): raise ValueError(msg)
    env.globals['raise_exception']=reject
    tmpl=env.from_string(template)
    golden=read_json(ROOT/'validation/gemma-tokenizer/reference.json')
    with tempfile.TemporaryDirectory() as tmp:
        lib=load_lib(cc,tmp); gt=GT(); size=lib.gt_json_arena_bytes(len(raw)); require(size>0,'Invalid arena size')
        arena=C.create_string_buffer(size+128); C.memset(arena,0xa5, len(arena)); addr=C.addressof(arena)+64
        require(lib.gt_json_init_arena(C.byref(gt),raw,len(raw),addr,size)==1,'C JSON parser rejected official tokenizer')
        require(lib.gt_4b_text_profile(C.byref(gt))==1,'C special-token profile mismatch')
        out=(C.c_uint32*16385)(); decoded=C.create_string_buffer(65536)
        def encode(s,bos=False):
            b=s.encode(); n=lib.gt_encode(C.byref(gt),b,len(b),out,len(out),bos); require(n>=0,'C encode failed'); return list(out[:n])
        for case in golden['encode_decode_cases']:
            s=case['input']; key=case['id']; ids=encode(s)
            require(ids==ref.encode(s,add_special_tokens=False).ids==case['token_ids'],f'encode {key}')
            require(encode(s,True)==ref.encode(s,add_special_tokens=True).ids==case['token_ids_with_special'],f'BOS {key}')
            arr=(C.c_uint32*len(ids))(*ids)
            for skip,field in [(False,'decoded'),(True,'decoded_skip_special')]:
                n=lib.gt_decode(C.byref(gt),arr,len(ids),decoded,len(decoded),skip); require(n>=0,f'decode {key}')
                require(decoded.raw[:n].decode()==ref.decode(ids,skip_special_tokens=skip)==case[field],f'decode {key} skip={skip}')
        for case in golden['chat_cases']:
            messages=case['messages']; gen=case['add_generation_prompt']; actual=render(lib,messages,gen)
            structured=[{'role':m['role'],'content':[{'type':'text','text':m['content']}]} for m in messages]
            expected=tmpl.render(messages=structured,add_generation_prompt=gen,bos_token='<bos>',eos_token='<eos>')
            require(actual==expected==case['rendered'],f'chat template mismatch case {case["id"]} gen={gen}: C={actual!r} official={expected!r}')
            require(encode(actual)==ref.encode(expected,add_special_tokens=False).ids==case['token_ids'],f'chat tokens {case["id"]}')
        require(C.string_at(C.addressof(arena),64)==bytes([0xa5])*64 and C.string_at(C.addressof(arena)+len(arena)-64,64)==bytes([0xa5])*64,'arena guard corrupted')
    print(f'PASS {cc}: actual C tokenizer, 65 historical + official tokenizers cases; 10 chat template cases; arena guards')
if __name__=='__main__':
    check(Path(sys.argv[1]),sys.argv[2] if len(sys.argv)>2 else 'gcc')
