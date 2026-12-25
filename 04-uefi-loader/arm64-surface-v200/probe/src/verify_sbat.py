#!/usr/bin/env python3
import pathlib,struct,sys
b=pathlib.Path(sys.argv[1]).read_bytes()
pe=struct.unpack_from("<I",b,60)[0]
assert b[:2]==b"MZ" and b[pe:pe+4]==b"PE\0\0"
machine,n=struct.unpack_from("<HH",b,pe+4)
assert machine==0xaa64
opt=struct.unpack_from("<H",b,pe+20)[0]
found=[]
for i in range(n):
 s=pe+24+opt+i*40
 assert s+40<=len(b)
 name=b[s:s+8].rstrip(b"\0")
 vs,va,rs,off=struct.unpack_from("<IIII",b,s+8)
 if name==b".sbat":
  assert rs and off+rs<=len(b)
  found.append(b[off:off+rs].rstrip(b"\0"))
assert len(found)==1
lines=found[0].decode("ascii").splitlines()
assert len(lines)==2 and all(len(x.split(","))==6 for x in lines)
assert lines[0].startswith("sbat,1,") and lines[1].startswith("bearmeta,1,")
print("PASS 607-sbat", *lines, sep="\n")
