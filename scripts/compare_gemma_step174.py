#!/usr/bin/env python3
"""Stage-local comparison against independent NumPy calculations."""
import sys,re,struct
from pathlib import Path
import numpy as np
s=Path(sys.argv[1]).read_text(encoding='utf-8-sig')
b=Path('models/gemma-3-270m-it-q8_0.asmbin')
f=b.open('rb'); h=f.read(128); ol,stride=struct.unpack_from('<QQ',h,80)
assert h[:4]==b'ASML' and struct.unpack_from('<I',h,4)[0]==3 and stride==5931008
ok=True
def check(name,x,y,atol=2e-4,rtol=2e-4):
 global ok
 assert x.shape==y.shape
 e=x.astype(np.float64)-y
 good=np.isfinite(x).all() and np.isfinite(y).all() and np.allclose(x,y,atol=atol,rtol=rtol)
 print(f'[{"PASS" if good else "FAIL"}] {name}: max_abs={abs(e).max():.8g} rmse={np.sqrt(np.mean(e*e)):.8g}')
 ok &= bool(good)
def read(off,n):
 f.seek(off); a=f.read(n); assert len(a)==n; return a
def norm(x,w):
 x=x.reshape(-1,256); return (x/np.sqrt(np.mean(x*x,axis=1,keepdims=True)+np.float32(1e-6))*(1+w)).ravel()
def vec(t,name,n):
 a=re.findall(r'^'+name+r':([0-9A-Fa-f,]+)\s*$',t,re.M); assert len(a)==1,(name,len(a))
 x=np.array([int(v,16) for v in a[0].split(',')],dtype=np.uint32).view(np.float32); assert x.shape==(n,); return x
parts=re.split(r'G174_LAYER:\s*0x([0-9A-Fa-f]+)',s); assert len(parts)==5
assert [int(parts[i],16) for i in (1,3)]==[0,5]
for i in (1,3):
 l=int(parts[i],16); t=parts[i+1]; p=ol+l*stride
 x=vec(t,'G174_INPUT',640); blocks=x.reshape(20,32); a=np.max(abs(blocks),axis=1); sx=a*np.float32(1/127); inv=np.divide(np.float32(127),a,out=np.zeros_like(a),where=a!=0); qx=np.clip(np.rint(blocks*inv[:,None]),-127,127).astype(np.int32)
 wnq=np.frombuffer(read(p+640*4,256*4),'<f4'); wnk=np.frombuffer(read(p+(640+256)*4,256*4),'<f4')
 p+=(640*4+256*2)*4
 actual={}
 for name,n in [('Q',1024),('K',256),('V',256)]:
  p=(p+63)&~63; raw=np.frombuffer(read(p,n*680),np.uint8).reshape(n,680); p+=n*680
  w=raw[:,:640].view(np.int8).reshape(n,20,32).astype(np.int32); sw=np.ascontiguousarray(raw[:,640:]).view('<f2').astype(np.float32)
  ref=np.sum(np.sum(w*qx,axis=2,dtype=np.int32)*(sw*sx),axis=1,dtype=np.float64)
  y=vec(t,'G174_'+name,n); actual[name]=y; check(f'L{l} {name} Q8 activation reference',y,ref)
  fp=np.sum(w.astype(np.float64)*sw[:,:,None]*blocks,axis=(1,2)); print(f'  vs dequantized FP32: rmse={np.sqrt(np.mean((y-fp)**2)):.8g}')
 qn=vec(t,'G174_QN',1024); kn=vec(t,'G174_KN',256); check(f'L{l} Q norm',qn,norm(actual['Q'],wnq)); check(f'L{l} K norm',kn,norm(actual['K'],wnk))
 posparts=re.split(r'G174_POS:\s*0x([0-9A-Fa-f]+)',t); assert len(posparts)==13
 assert [int(posparts[j],16) for j in range(1,13,2)]==[0,1,17,511,512,2047]
 for j in range(1,13,2):
  pos=int(posparts[j],16); theta=1e6 if l==5 else 1e4; angle=pos*theta**(-np.arange(128,dtype=np.float64)/128); c=np.cos(angle); si=np.sin(angle)
  for name,z in [('Q',qn),('K',kn)]:
   z=z.reshape(-1,256); a,b=z[:,:128],z[:,128:]; ref=np.concatenate([a*c-b*si,b*c+a*si],axis=1).ravel(); check(f'L{l} pos={pos} {name} RoPE',vec(posparts[j+1],'G174_'+name+'R',ref.size),ref)
# Stage 173 already verifies embedding and layer-0 norm against HF.
if '[FAIL]' in s or '[DONE] Gemma STEP 174' not in s: ok=False
print('[PASS] STEP 174 numerical comparison' if ok else '[FAIL] STEP 174 numerical comparison'); sys.exit(0 if ok else 1)
