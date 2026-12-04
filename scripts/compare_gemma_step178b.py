#!/usr/bin/env python3
"""STEP 178b: baseline or FP32 attention/GELU diagnostic, using existing STEP 178 log."""
import sys,re,struct
from pathlib import Path
import numpy as np
s=Path(sys.argv[1]).read_text(encoding='utf-8-sig')
f=Path('models/gemma-3-270m-it-q8_0.asmbin').open('rb'); h=f.read(128)
ol,stride=struct.unpack_from('<QQ',h,80)
assert h[:4]==b'ASML' and struct.unpack_from('<I',h,4)[0]==3 and stride==5931008
ok=True
def check(name,x,y):
 global ok
 assert x.shape==y.shape
 e=x.astype(np.float64)-y
 good=np.isfinite(x).all() and np.isfinite(y).all() and np.allclose(x,y,atol=2e-4,rtol=2e-4)
 print(f'[{"PASS" if good else "FAIL"}] {name}: max_abs={abs(e).max():.8g} rmse={np.sqrt(np.mean(e*e)):.8g}')
 ok &= bool(good)
def vec(t,name,n):
 a=re.findall(r'^'+name+r':([0-9A-Fa-f,]+)\s*$',t,re.M); assert len(a)==1,(name,len(a))
 x=np.array([int(v,16) for v in a[0].split(',')],dtype=np.uint32).view(np.float32); assert x.shape==(n,); return x
def norm64(x,w):
 x=x.astype(np.float64); return x/np.sqrt(np.mean(x*x)+1e-6)*(1+w.astype(np.float64))
def norm32(x,w):
 x=np.asarray(x,dtype=np.float32); w=np.asarray(w,dtype=np.float32)
 ss=np.float32(0)
 for v in x: ss=np.float32(ss+np.float32(v*v))
 root=np.sqrt(np.float32(ss/np.float32(x.size)+np.float32(1e-6)))
 inv=np.float32(np.float32(1)/root)
 return (x*inv)*(np.float32(1)+w)
assert len(sys.argv) in (2,3)
mode=sys.argv[2] if len(sys.argv)==3 else "native"
assert mode in ("baseline","attention32","gelu32","both32","native")
print("STEP 178b mode:",mode,flush=True)
norm=norm32
print('STEP 178 reference RMSNorm:',norm.__name__,flush=True)
def gelu(x):
 if mode in ("gelu32","both32"):
  x=x.astype(np.float32); z=np.float32(.7978845608028654)*(x+((np.float32(.044715)*x)*x)*x); e=np.exp(np.float32(-2)*abs(z)); y=np.where(z<0,x*e/(np.float32(1)+e),x/(np.float32(1)+e)); return np.where(x>=10,x,np.where(x<=-10,np.float32(0),y))
 x=x.astype(np.float64); return .5*x*(1+np.tanh(np.sqrt(2/np.pi)*(x+.044715*x**3)))
def mm(p,m,k,x,quant=None):
 f.seek(p); raw=np.frombuffer(f.read(m*(k+k//16)),np.uint8).reshape(m,-1)
 w=raw[:,:k].view(np.int8).reshape(m,k//32,32).astype(np.int32)
 sw=np.ascontiguousarray(raw[:,k:]).view('<f2').astype(np.float32)
 b=x.reshape(-1,32); mx=np.max(abs(b),axis=1); sx=mx*np.float32(1/127)
 inv=np.divide(np.float32(127),mx,out=np.zeros_like(mx),where=mx!=0)
 q=np.clip(np.rint(b*inv[:,None]),-127,127).astype(np.int32)
 if quant is not None: q,sx=quant; q=q.reshape(-1,32).astype(np.int32)
 return np.sum(np.sum(w*q,axis=2,dtype=np.int32)*(sw*sx),axis=1,dtype=np.float64)
# Independent sequential Q8 reference. Compare each layer with actual prior
# layer input to localize error; also propagate an independent full chain.
oe=struct.unpack_from('<Q',h,72)[0]; of=struct.unpack_from('<Q',h,96)[0]
def read(p,n):
 f.seek(p); b=f.read(n); assert len(b)==n; return b
def embed(tok):
 b=read(oe+tok*680,680); return (np.frombuffer(b[:640],np.int8).astype(np.float32).reshape(20,32)*np.frombuffer(b[640:],'<f2').astype(np.float32)[:,None]).ravel()*np.float32(np.sqrt(640))
shapes=((1024,640),(256,640),(256,640),(640,1024),(2048,640),(2048,640),(640,2048))
layers=[]
for l in range(18):
 p=ol+l*stride; ns=[]; ps=[]
 for n in (640,256,256,640,640,640): ns.append(np.frombuffer(read(p,n*4),'<f4')); p+=n*4
 for m,k in shapes: p=(p+63)&~63; ps.append(p); p+=m*(k+k//16)
 layers.append((ns,ps))
def layer(x,l,pos,cache):
 ns,ps=layers[l]; z=norm(x,ns[0]).astype(np.float32)
 q,k,v=[mm(ps[i],*shapes[i],z).astype(np.float32) for i in range(3)]
 q=np.stack([norm(a,ns[1]) for a in q.reshape(4,256)]); k=norm(k,ns[2]); a=pos*(1e6 if l%6==5 else 1e4)**(-np.arange(128)/128)
 def rot(z): return np.concatenate((z[...,:128]*np.cos(a)-z[...,128:]*np.sin(a),z[...,128:]*np.cos(a)+z[...,:128]*np.sin(a)),axis=-1).astype(np.float32)
 q,k=rot(q),rot(k); cache[l].append((k,v)); kv=cache[l][max(0,pos-511) if l%6!=5 else 0:]; ks,vs=map(np.stack,zip(*kv)); scores=q.astype(np.float64)@ks.astype(np.float64).T*.0625; a=np.exp(scores-scores.max(axis=1,keepdims=True)); att=(a/a.sum(axis=1,keepdims=True)@vs).astype(np.float32).ravel()
 if mode in ("attention32","both32"):
  scores=np.zeros((4,len(ks)),np.float32)
  for d in range(256): scores += q[:,d,None]*ks[None,:,d]
  scores*=np.float32(.0625); z=scores-scores.max(axis=1,keepdims=True); a=np.where(z<np.float32(-87),np.float32(0),np.exp(z)); total=np.zeros(4,np.float32)
  for t in range(len(ks)): total+=a[:,t]
  out=np.zeros((4,256),np.float32)
  for t in range(len(ks)): out+=(a[:,t]/total)[:,None]*vs[t]
  att=out.ravel()
 o=mm(ps[3],*shapes[3],att).astype(np.float32); x=(x+norm(o,ns[3])).astype(np.float32); z=norm(x,ns[4]).astype(np.float32)
 g,u=[mm(ps[i],*shapes[i],z).astype(np.float32) for i in (4,5)]; prod=(gelu(g)*u).astype(np.float32); d=mm(ps[6],*shapes[6],prod).astype(np.float32)
 return (x+norm(d,ns[5])).astype(np.float32)
def head(x):
 return np.concatenate([mm(oe+i*680,min(2048,262144-i),640,x) for i in range(0,262144,2048)])

# Native replay is a same-code cross-environment check, not an independent model reference.
if mode == "native":
 import ctypes as C, atexit
 flags=Path('/proc/cpuinfo').read_text().split('flags',1)[1].splitlines()[0].split()
 if not all(v in flags for v in ('avx2','fma','f16c')): raise SystemExit('Native replay requires AVX2/FMA/F16C')
 lib=C.CDLL(str(Path('build/gemma-step178b-host/libgemma178b.so').resolve()))
 lib.host_init.argtypes=[C.c_void_p,C.c_ulonglong]; lib.host_init.restype=C.c_int
 lib.host_reset.argtypes=[]; lib.host_reset.restype=C.c_int
 lib.host_close.argtypes=[]; lib.host_close.restype=None
 lib.host_step.argtypes=[C.c_uint,C.c_uint,C.c_int,C.c_void_p]; lib.host_step.restype=C.c_int
 lib.host_hash.argtypes=[C.c_void_p,C.c_size_t]; lib.host_hash.restype=C.c_uint64
 model=np.memmap('models/gemma-3-270m-it-q8_0.asmbin',mode='r',dtype=np.uint8)
 assert lib.host_init(model.ctypes.data,model.nbytes), 'Native init failed'
 atexit.register(lib.host_close)
 native_logits=np.empty(262144,np.float32)
 print('Native replay: same C/NASM runtime, MXCSR=0x1f80',flush=True)

from transformers import AutoTokenizer
tok=AutoTokenizer.from_pretrained('models/gemma-3-270m-it-bf16',local_files_only=True)
prompts=[[2,105,2364,107,85141,106,107,105,4368,107],[2,105,2364,107,25057,237010,184492,236945,71394,142122,113040,15142,236924,106,107,105,4368,107]]
parts=re.split(r'G178_CASE:\s*0x([0-9a-fA-F]+)',s); assert len(parts)==9
stats=[]
native_exact=[]
for case,prompt in enumerate(prompts):
 records=[]
 for run in range(2):
  i=case*2+run; assert int(parts[1+2*i],16)==case; t=parts[2+2*i]
  assert int(re.search(r'G178_RUN:\s*0x([0-9a-fA-F]+)',t)[1],16)==run
  rows=re.findall(r'G178_POS:\s*0x([0-9a-fA-F]+)\s*G178_TOKEN:\s*0x([0-9a-fA-F]+)\s*G178_HASH:\s*0x([0-9a-fA-F]+)',t)
  rows=[tuple(int(v,16) for v in row) for row in rows]; assert 1<=len(rows)<=32
  assert int(re.search(r'G178_COUNT:\s*0x([0-9a-fA-F]+)',t)[1],16)==len(rows)
  assert [r[0] for r in rows]==list(range(len(prompt)-1,len(prompt)-1+len(rows)))
  assert all(0<=r[1]<262144 for r in rows) and not any(r[1] in (1,106) for r in rows[:-1])
  assert len(rows)==32 or rows[-1][1] in (1,106)
  records.append(rows)
  if not run: samples=re.findall(r'^G178_SAMPLE:([0-9A-Fa-f,]+)\s*$',t,re.M)
 assert records[0]==records[1] and len(samples)==len(records[0])
 ids=[r[1] for r in records[0]]; print('CASE',case,'OS tokens:',ids,flush=True); print(tok.decode(ids,skip_special_tokens=True),flush=True)
 cache=[[] for _ in range(18)]; seq=prompt+ids[:-1]
 if mode=="native": assert lib.host_reset()
 for pos,token in enumerate(seq):
  if mode=="native":
   assert lib.host_step(token,pos,int(pos>=len(prompt)-1),native_logits.ctypes.data), ('native step failed',case,pos)
  else:
   x=embed(token)
   for l in range(18): x=layer(x,l,pos,cache)
  if pos<len(prompt)-1: continue
  j=pos-len(prompt)+1; best=ids[j]
  logits=native_logits if mode=="native" else head(norm(x,np.frombuffer(read(of,2560),'<f4')).astype(np.float32))
  ref=int(np.argmax(logits))
  actual=np.array([int(v,16) for v in samples[j].split(',')],dtype=np.uint32).view(np.float32); assert actual.shape==(257,)
  expected=logits[np.r_[np.arange(256)*1024,best]]; rel=np.linalg.norm(actual-expected)/max(np.linalg.norm(expected),1e-12)
  if mode=="native":
   hh=lib.host_hash(logits.ctypes.data,logits.nbytes); expected_hash=records[0][j][2]
   bitdiff=int(np.count_nonzero(actual.view(np.uint32)!=expected.view(np.uint32)))
   print(f'NATIVE case={case} pos={pos} hash_match={hh==expected_hash} sample_bitdiff={bitdiff} host_hash={hh:016x} OS_hash={expected_hash:016x}',flush=True)
   native_exact.append(hh==expected_hash and bitdiff==0)
  top=np.argsort(-logits,kind="stable")[:10]; rank=1+int(np.count_nonzero(logits>logits[best])); stats.append((case,pos,float(rel),ref==best))
  if ref!=best or rel>.03:
   print(f"DIAG case={case} pos={pos} ref_margin={logits[top[0]]-logits[top[1]]:.9g} ref_OS_rank={rank} ref_gap={logits[ref]-logits[best]:.9g} OS_selected_logit={actual[-1]:.9g} ref_selected_logit={logits[best]:.9g}",flush=True)
   for i in top: print(f"  REF TOP id={i} logit={logits[i]:.9g} text={tok.decode([int(i)])!r}")
   print(f"  OS selected id={best} text={tok.decode([best])!r}")
   if ref%1024==0: print(f"  OS ref-candidate sampled logit={actual[ref//1024]:.9g}")
   else: print("  OS ref-candidate logit unavailable in saved samples")
  good=bool(np.isfinite(actual).all() and np.isfinite(logits).all() and ref==best and rel<=.03);ok &= good
  print(f'[{"PASS" if good else "FAIL"}] case {case} pos {pos} OS={best} ref={ref} sampled_rel_rmse={rel:.8g}',flush=True)
for case in range(2):
 a=[r for r in stats if r[0]==case]; print(f"SUMMARY case={case} count={len(a)} argmax={sum(r[3] for r in a)} rmse_pass={sum(r[2]<=.03 for r in a)} max_rmse={max(r[2] for r in a):.9g}")
if mode=="native": print(f"NATIVE EXACT: {sum(native_exact)}/{len(native_exact)} (full logits hash + sample bits)")
print("OS guard marker:", "PASS" if "[PASS] Gemma generation guards, past/future KV and replay hashes" in s else "MISSING")
print("OS replay rows: identical (asserted for both cases)")
if '[FAIL]' in s or '[DONE] Gemma STEP 178;' not in s or '[PASS] Gemma generation guards, past/future KV and replay hashes' not in s: ok=False
print('[PASS] STEP 178b numerical comparison' if ok else '[FAIL] STEP 178b numerical comparison');sys.exit(0 if ok else 1)
