#!/usr/bin/env python3
"""Replay STEP 177b log with scalar FP32 RMSNorm reference (default), or --fp64 baseline."""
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
assert len(sys.argv) in (2,3) and (len(sys.argv)==2 or sys.argv[2]=='--fp64')
norm=norm64 if '--fp64' in sys.argv[2:] else norm32
print('STEP 177c reference RMSNorm:',norm.__name__,flush=True)
def gelu(x):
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
 o=mm(ps[3],*shapes[3],att).astype(np.float32); x=(x+norm(o,ns[3])).astype(np.float32); z=norm(x,ns[4]).astype(np.float32)
 g,u=[mm(ps[i],*shapes[i],z).astype(np.float32) for i in (4,5)]; prod=(gelu(g)*u).astype(np.float32); d=mm(ps[6],*shapes[6],prod).astype(np.float32)
 return (x+norm(d,ns[5])).astype(np.float32)
def head(x):
 return np.concatenate([mm(oe+i*680,min(2048,262144-i),640,x) for i in range(0,262144,2048)])
cache=[[] for _ in range(18)]; chaincache=[[] for _ in range(18)]
parts=re.split(r'G177_POS:\s*0x([0-9a-fA-F]+)',s); assert len(parts)==5
for pos,tok in enumerate((2,105)):
 t=parts[2+pos*2]; assert int(parts[1+pos*2],16)==pos
 assert int(re.search(r'G177_TOKEN:\s*0x([0-9a-fA-F]+)',t)[1],16)==tok
 x=vec(t,'G177_EMBED',640); chain=embed(tok); check(f'pos {pos} embedding',x,chain)
 ls=re.split(r'G177_LAYER:\s*0x([0-9a-fA-F]+)',t); assert len(ls)==37
 for l in range(18):
  assert int(ls[1+2*l],16)==l
  section=ls[2+2*l]; actual=vec(section,'G177_X',640); ref=layer(x,l,pos,cache); chain=layer(chain,l,pos,chaincache)
  if l in (0,10):
   stages=re.split(r'^G177B_STAGE: (\w+)\s*$',section,flags=re.M)
   ds=dict(zip(stages[1::2],stages[2::2])); assert set(ds)=={'QKV','RAWQ','RAWK','RAWV','ATTN','MLP','DOWN'}
   z=vec(ds['QKV'],'G177B_INPUT',640); w=layers[l][0][0]
   zn=norm64(x,w).astype(np.float32)
   # Replicate scalar FP32 accumulation and multiplication in C.
   zs=norm32(x,w)
   print(f'DIAG pos {pos} L{l} RMSNorm fp64ref differing_bits={np.count_nonzero(z.view(np.uint32)!=zn.view(np.uint32))} scalar_fp32 differing_bits={np.count_nonzero(z.view(np.uint32)!=zs.view(np.uint32))} max_abs={np.max(abs(z-zn)):.8g}')
   for stage,n in [('QKV',640),('ATTN',1024),('MLP',640),('DOWN',2048)]:
    a=vec(ds[stage],'G177B_INPUT',n); q=vec(ds[stage],'G177B_Q',n); sx=vec(ds[stage],'G177B_SCALE',n//32)
    b=a.reshape(-1,32); mx=np.max(abs(b),axis=1); sr=mx*np.float32(1/127); inv=np.divide(np.float32(127),mx,out=np.zeros_like(mx),where=mx!=0); qr=np.clip(np.rint(b*inv[:,None]),-127,127).ravel()
    csr=int(re.search(r'G177B_MXCSR:\s*0x([0-9a-fA-F]+)',ds[stage])[1],16)
    good=np.array_equal(q,qr) and np.array_equal(sx.view(np.uint32),sr.view(np.uint32)) and (csr&0x6000)==0
    ok &= good
    print(f'[{"PASS" if good else "FAIL"}] pos {pos} L{l} {stage} quant: q_diff={np.count_nonzero(q!=qr)} scale_bit_diff={np.count_nonzero(sx.view(np.uint32)!=sr.view(np.uint32))} MXCSR=0x{csr:x}')
    if stage=='QKV':
     for label,inp in [('fp64norm',zn),('fp32norm',zs)]:
      bb=inp.reshape(-1,32); mmx=np.max(abs(bb),axis=1); ii=np.divide(np.float32(127),mmx,out=np.zeros_like(mmx),where=mmx!=0); qq=np.clip(np.rint(bb*ii[:,None]),-127,127).ravel(); print(f'DIAG pos {pos} L{l} {label} q_diff={np.count_nonzero(q!=qq)}')
     for i,name in enumerate(('RAWQ','RAWK','RAWV')):
      check(f'pos {pos} L{l} {name} actual quant',vec(ds[name],'G177B_INPUT',shapes[i][0]),mm(layers[l][1][i],*shapes[i],a,(q,sx)))
  ak,av=vec(section,'G177_K',256),vec(section,'G177_V',256)
  rk,rv=cache[l][-1]
  for name,a,b in [('K',ak,rk),('V',av,rv)]:
   print(f'DIAG pos {pos} L{l} {name} rel_rmse={np.linalg.norm(a.astype(np.float64)-b)/max(np.linalg.norm(b),1e-12):.8g}')
  # Next position's local reference uses the actual OS history, not a recomputed approximation.
  cache[l][-1]=(ak,av)
  # Quantization thresholds can amplify tiny upstream rounding differences.
  # Report normalized RMSE and cosine; provisional integrated tolerance.
  def integrated(name,a,b):
   global ok
   e=a.astype(np.float64)-b; rel=np.linalg.norm(e)/max(np.linalg.norm(b),1e-12); good=np.isfinite(a).all() and np.isfinite(b).all() and rel<=.03
   print(f'[{"PASS" if good else "FAIL"}] {name}: rel_rmse={rel:.8g} max_abs={abs(e).max():.8g}'); ok &= bool(good)
  integrated(f'pos {pos} L{l} local',actual,ref); integrated(f'pos {pos} L{l} chain',actual,chain); x=actual
 final=vec(t,'G177_FINAL',640); check(f'pos {pos} final norm',final,norm(x,np.frombuffer(read(of,2560),'<f4')))
 logits=head(final); best=int(re.search(r'G177_ARGMAX:\s*0x([0-9a-fA-F]+)',t)[1],16); assert 0<=best<262144
 check(f'pos {pos} sampled logits',vec(t,'G177_SAMPLE',257),logits[np.r_[np.arange(256)*1024,best]])
 chainfinal=norm(chain,np.frombuffer(read(of,2560),'<f4')).astype(np.float32)
 chainlogits=head(chainfinal); chainbest=int(np.argmax(chainlogits)); rel=np.linalg.norm(chainlogits[np.r_[np.arange(256)*1024,best]]-vec(t,'G177_SAMPLE',257))/max(np.linalg.norm(chainlogits[np.r_[np.arange(256)*1024,best]]),1e-12)
 goodchain=chainbest==best and rel<=.03; ok &= goodchain
 print(f'[{"PASS" if goodchain else "FAIL"}] independent chain pos {pos}: argmax={chainbest} OS={best} sampled_rel_rmse={rel:.8g}')
 refbest=int(np.argmax(logits)); good=best==refbest; ok &= good; print(f'[{"PASS" if good else "FAIL"}] pos {pos} argmax OS={best} reference={refbest}')
if '[FAIL]' in s or '[DONE] Gemma STEP 177b;' not in s or '[PASS] Arena guards, pointers, allocator, stack boundary, past/future KV, replay hashes' not in s: ok=False
print('[PASS] STEP 177c numerical comparison' if ok else '[FAIL] STEP 177c numerical comparison'); sys.exit(0 if ok else 1)
