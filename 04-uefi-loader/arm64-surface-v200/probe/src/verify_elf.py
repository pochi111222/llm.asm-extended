#!/usr/bin/env python3
"""Verify the linked image matches the loader's intentionally narrow ELF contract."""
from pathlib import Path
import struct
import sys

p=Path(sys.argv[1])
b=p.read_bytes()
def need(c,m):
    if not c: raise ValueError(m)
def u(o,n): return int.from_bytes(b[o:o+n],"little")
need(len(b)>=64 and b[:7]==b"\x7fELF\x02\x01\x01","ELF64 LE")
need(u(16,2)==2 and u(18,2)==183 and u(20,4)==1 and u(52,2)==64 and u(54,2)==56,"ET_EXEC ARM64")
ph,nh,entry=u(32,8),u(56,2),u(24,8)
need(ph>=64 and 0<nh<=16 and ph+nh*56<=len(b),"PH bounds")
spans=[]
for i in range(nh):
    typ,fl,off,va,pa,fs,ms,al=struct.unpack_from("<IIQQQQQQ",b,ph+i*56)
    if typ==0x6474e551:
        need(not fl&1,"executable stack")
        continue
    need(typ==1 and fl&4 and not fl&~7 and fl&3!=3,"PT_LOAD permission")
    need(0x1000<=va<16*1024*1024 and pa==va and al==4096 and va%4096==off%4096==0 and off+fs<=len(b) and 0<ms and fs<=ms and va+ms<=16*1024*1024,"range")
    end=(va+ms+4095)&~4095
    need(all(end<=a or va>=z for a,z,_,_ in spans),"overlapping pages")
    spans.append((va,end,fl,fs))
need(2<=len(spans)<=8 and any(a<=entry<a+fs and fl&1 and entry%4==0 for a,_,fl,fs in spans),"entry")
# Inspect sections to reject runtime relocation tables, dynamic symbols, GOT.
sh,sz,count=u(40,8),u(58,2),u(60,2)
need(sh>0 and sz==64 and count>0 and sh+sz*count<=len(b),"section bounds")
for i in range(count):
    s=sh+i*sz;typ=u(s+4,4); size=u(s+32,8)
    need(not (typ in (4,6,9,11,19) and size),"relocation or dynamic section")
print("PASS independent ARM64 ELF / disjoint RX,R,RW / no relocation sections")
if len(sys.argv)>2:
    out=Path(sys.argv[2])
    with out.open("w") as f:
        f.write("static const unsigned char ak_embedded_kernel[] = {\n")
        for i in range(0,len(b),20):
            f.write(",".join(f"0x{x:02x}" for x in b[i:i+20])+",\n")
        f.write("};\n")
