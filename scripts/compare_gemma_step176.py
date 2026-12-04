#!/usr/bin/env python3
"""Stage-local Gemma MLP checks using ASMBIN weights and NumPy."""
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
def norm(x,w):
 x=x.astype(np.float64); return x/np.sqrt(np.mean(x*x)+1e-6)*(1+w.astype(np.float64))
def gelu(x):
 x=x.astype(np.float64); return .5*x*(1+np.tanh(np.sqrt(2/np.pi)*(x+.044715*x**3)))
def mm(p,m,k,x):
 f.seek(p); raw=np.frombuffer(f.read(m*(k+k//16)),np.uint8).reshape(m,-1)
 w=raw[:,:k].view(np.int8).reshape(m,k//32,32).astype(np.int32)
 sw=np.ascontiguousarray(raw[:,k:]).view('<f2').astype(np.float32)
 b=x.reshape(-1,32); mx=np.max(abs(b),axis=1); sx=mx*np.float32(1/127)
 inv=np.divide(np.float32(127),mx,out=np.zeros_like(mx),where=mx!=0)
 q=np.clip(np.rint(b*inv[:,None]),-127,127).astype(np.int32)
 return np.sum(np.sum(w*q,axis=2,dtype=np.int32)*(sw*sx),axis=1,dtype=np.float64)
check('GELU sweep',vec(s,'G176_GELU',257),gelu(np.arange(-128,129)*.125))
parts=re.split(r'G176_LAYER:\s*0x([0-9A-Fa-f]+)',s); assert len(parts)==5
assert [int(parts[i],16) for i in (1,3)]==[0,5]
for j in (1,3):
 l=int(parts[j],16); t=parts[j+1]; p=ol+l*stride; norms=[]; projs=[]
 for n in (640,256,256,640,640,640):
  f.seek(p); norms.append(np.frombuffer(f.read(n*4),'<f4')); p+=n*4
 for m,k in ((1024,640),(256,640),(256,640),(640,1024),(2048,640),(2048,640),(640,2048)):
  p=(p+63)&~63; projs.append(p); p+=m*(k+k//16)
 d=np.arange(640); x=((d*7+l)%41-20)*.0625; o=((d*13+l)%37-18)*.125
 x1=vec(t,'G176_X1',640); check(f'L{l} post attention + residual',x1,x+norm(o,norms[3]))
 pre=vec(t,'G176_PRE',640); check(f'L{l} pre feedforward norm',pre,norm(x1,norms[4]))
 gate=vec(t,'G176_GATE',2048); up=vec(t,'G176_UP',2048)
 check(f'L{l} gate projection',gate,mm(projs[4],2048,640,pre)); check(f'L{l} up projection',up,mm(projs[5],2048,640,pre))
 prod=vec(t,'G176_PRODUCT',2048); check(f'L{l} GELU gated product',prod,gelu(gate)*up)
 down=vec(t,'G176_DOWN',640); check(f'L{l} down projection',down,mm(projs[6],640,2048,prod))
 post=vec(t,'G176_POST',640); check(f'L{l} post feedforward norm',post,norm(down,norms[5]))
 check(f'L{l} residual output',vec(t,'G176_X2',640),x1.astype(np.float64)+post)
if '[FAIL]' in s or '[DONE] Gemma STEP 176' not in s: ok=False
print('[PASS] STEP 176 numerical comparison' if ok else '[FAIL] STEP 176 numerical comparison'); sys.exit(0 if ok else 1)
