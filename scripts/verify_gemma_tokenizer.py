"""STEP185b host test. C initializes tables from the existing ASMBIN JSON."""
import ctypes as C
import json, struct, subprocess, sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
U=C.c_uint32
class Token(C.Structure):
    _fields_=[(k,U) for k in ('offset','len','flags')]
class Merge(C.Structure):
    _fields_=[(k,U) for k in ('a','b','out','rank1')]
class GT(C.Structure):
    _fields_=[('pool',C.c_void_p),('tokens',C.POINTER(Token)),('hash',C.POINTER(U)),('merges',C.POINTER(Merge)),('added',C.POINTER(U))]+[(k,U) for k in ('count','hcap','mcap','nadded')]
def hashstr(b):
    h=2166136261
    for x in b:h=((h^x)*16777619)&0xffffffff
    return h
def main():
    model=Path(sys.argv[1]) if len(sys.argv)>1 else ROOT/'models/gemma-3-270m-it-q8_0.asmbin'
    with model.open('rb') as f:
        h=f.read(128)
        assert h[:4]==b'ASML' and struct.unpack_from('<I',h,4)[0]==3
        off=struct.unpack_from('<Q',h,64)[0]; f.seek(off)
        n=struct.unpack('<Q',f.read(8))[0]; assert 0<n<64*1024*1024
        raw=f.read(n)
        assert len(raw)==n
    t=GT()
    build=ROOT/'build/gemma-tokenizer'; build.mkdir(parents=True,exist_ok=True); so=build/'libgemma_tokenizer.so'
    subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-shared','-fPIC',str(ROOT/'04-uefi-loader/gemma_tokenizer.c'),str(ROOT/'04-uefi-loader/gemma_tokenizer_json.c'),'-o',str(so)],check=True)
    lib=C.CDLL(str(so)); lib.gt_encode.argtypes=[C.POINTER(GT),C.c_char_p,C.c_size_t,C.POINTER(U),C.c_size_t,C.c_int]; lib.gt_decode.argtypes=[C.POINTER(GT),C.POINTER(U),C.c_size_t,C.c_void_p,C.c_size_t,C.c_int]; lib.gt_model_safe.argtypes=[C.POINTER(U),C.c_size_t]
    lib.gt_json_arena_bytes.argtypes=[C.c_size_t]; lib.gt_json_arena_bytes.restype=C.c_size_t
    lib.gt_json_init_arena.argtypes=[C.POINTER(GT),C.c_char_p,C.c_size_t,C.c_void_p,C.c_size_t]
    size=lib.gt_json_arena_bytes(len(raw)); arena=C.create_string_buffer(size+128)
    C.memset(arena,0xA5,len(arena)); ptr=C.addressof(arena)+64
    assert not lib.gt_json_init_arena(C.byref(t),raw,len(raw),ptr,size-1)
    assert lib.gt_json_init_arena(C.byref(t),raw,len(raw),ptr,size), "C JSON initialization failed"
    import hashlib
    before=hashlib.sha256(C.string_at(ptr,size)).digest()
    print(f"[PASS] arena bytes={size}")
    print(f"[PASS] C JSON initialization: vocab={t.count} added={t.nadded}")
    ref=json.loads((ROOT/'validation/gemma-tokenizer/reference.json').read_text()); passed=total=0
    def check(name,ok):
        nonlocal passed,total
        total+=1;passed+=bool(ok);print('[PASS]' if ok else '[FAIL]',name)
    def enc(s,bos):
        b=s.encode(); out=(U*(len(b)*3+1))(); n=lib.gt_encode(C.byref(t),b,len(b),out,len(out),bos); return list(out[:n]) if n>=0 else None
    for c in ref['encode_decode_cases']:
        i=c['id']; ids=c['token_ids']; check(f'{i} encode',enc(c['input'],0)==ids);check(f'{i} BOS',enc(c['input'],1)==c['token_ids_with_special']); arr=(U*len(ids))(*ids)
        for skip,key in [(0,'decoded'),(1,'decoded_skip_special')]:
            out=C.create_string_buffer(65536); n=lib.gt_decode(C.byref(t),arr,len(ids),out,len(out),skip);check(f'{i} {key}',n>=0 and out.raw[:n]==c[key].encode())
        check(f'{i} model range',bool(lib.gt_model_safe(arr,len(ids)))==c['in_model_vocab'])
    for c in ref['chat_cases']:check(f"chat {c['id']} generation={c['add_generation_prompt']}",enc(c['rendered'],0)==c['token_ids'])
    b='こんにちは 猫🐱'.encode(); out=(U*128)(); decoded=C.create_string_buffer(1024)
    expected=enc(b.decode(),0)
    for _ in range(1000):
        n=lib.gt_encode(C.byref(t),b,len(b),out,len(out),0)
        assert n>=0 and list(out[:n])==expected
        k=lib.gt_decode(C.byref(t),out,n,decoded,len(decoded),0)
        assert k==len(b) and decoded.raw[:k]==b
    assert hashlib.sha256(C.string_at(ptr,size)).digest()==before
    assert arena.raw[:64]==bytes([0xA5])*64 and arena.raw[-64:]==bytes([0xA5])*64
    print('[PASS] 1000 reuse cycles; arena unchanged; guards intact')
    print(f'[SUMMARY] {passed}/{total} PASS');return int(passed!=total)
if __name__=='__main__':sys.exit(main())
