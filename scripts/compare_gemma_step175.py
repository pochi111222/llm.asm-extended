#!/usr/bin/env python3
"""Independent synthetic-cache attention and stage-local Q8 O projection."""
import sys,re,struct
from pathlib import Path
import numpy as np
s=Path(sys.argv[1]).read_text(encoding='utf-8-sig')
f=Path('models/gemma-3-270m-it-q8_0.asmbin').open('rb'); h=f.read(128)
ol,stride=struct.unpack_from('<QQ',h,80)
assert h[:4]==b'ASML' and struct.unpack_from('<I',h,4)[0]==3 and stride==5931008
ok=True
def check(name,x,y,atol=2e-4,rtol=2e-4):
 global ok
 assert x.shape==y.shape
 e=x.astype(np.float64)-y
 good=np.isfinite(x).all() and np.isfinite(y).all() and np.allclose(x,y,atol=atol,rtol=rtol)
 print(f'[{"PASS" if good else "FAIL"}] {name}: max_abs={abs(e).max():.8g} rmse={np.sqrt(np.mean(e*e)):.8g}')
 ok &= bool(good)
def vec(t,name,n):
 a=re.findall(r'^'+name+r':([0-9A-Fa-f,]+)\s*$',t,re.M); assert len(a)==1,(name,len(a))
 x=np.array([int(v,16) for v in a[0].split(',')],dtype=np.uint32).view(np.float32); assert x.shape==(n,); return x
parts=re.split(r'G175_LAYER:\s*0x([0-9A-Fa-f]+)',s); assert len(parts)==5
assert [int(parts[i],16) for i in (1,3)]==[0,5]
for i in (1,3):
 l=int(parts[i],16); t=parts[i+1]; p=ol+l*stride+(640*4+256*2)*4
 for n in (1024,256,256): p=((p+63)&~63)+n*680
 p=(p+63)&~63; f.seek(p); raw=np.frombuffer(f.read(640*1088),np.uint8).reshape(640,1088)
 w=raw[:,:1024].view(np.int8).reshape(640,32,32).astype(np.int32); sw=np.ascontiguousarray(raw[:,1024:]).view('<f2').astype(np.float32)
 d=np.arange(256); tt=np.arange(2048)[:,None]; heads=np.arange(4)[:,None]
 k=((tt*13+d*7+l*3)%31-15)*.0625; v=((tt*17+d*11+l*5)%37-18)*.125
 q=((heads*19+d*3+l)%29-14)*.125
 check(f'L{l} Q fixture',vec(t,'G175_Q',1024),q.ravel(),0,0)
 pp=re.split(r'G175_POS:\s*0x([0-9A-Fa-f]+)',t); assert len(pp)==13
 assert [int(pp[j],16) for j in range(1,13,2)]==[0,1,511,512,513,2047]
 for j in range(1,13,2):
  pos=int(pp[j],16); start=max(0,pos-511) if l==0 else 0
  z=q@k[start:pos+1].T*.0625; a=np.exp(z-z.max(axis=1,keepdims=True)); a/=a.sum(axis=1,keepdims=True)
  ref=(a@v[start:pos+1]).ravel(); x=vec(pp[j+1],'G175_ATTN',1024)
  check(f'L{l} pos={pos} attention [{start}:{pos}]',x,ref)
  blocks=x.reshape(32,32); m=np.max(abs(blocks),axis=1); sx=m*np.float32(1/127); inv=np.divide(np.float32(127),m,out=np.zeros_like(m),where=m!=0)
  qx=np.clip(np.rint(blocks*inv[:,None]),-127,127).astype(np.int32)
  ref=np.sum(np.sum(w*qx,axis=2,dtype=np.int32)*(sw*sx),axis=1,dtype=np.float64)
  check(f'L{l} pos={pos} O projection',vec(pp[j+1],'G175_O',640),ref)
if '[FAIL]' in s or '[DONE] Gemma STEP 175' not in s: ok=False
print('[PASS] STEP 175 numerical comparison' if ok else '[FAIL] STEP 175 numerical comparison'); sys.exit(0 if ok else 1)
