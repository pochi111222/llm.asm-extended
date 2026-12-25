#!/usr/bin/env python3
"""Minimal structural check of ARM64 UEFI PE32+, not a firmware test."""
import struct,sys
from pathlib import Path
b=Path(sys.argv[1]).read_bytes()
def need(ok,s):
    if not ok:raise ValueError(s)
def u16(p):return struct.unpack_from("<H",b,p)[0]
def u32(p):return struct.unpack_from("<I",b,p)[0]
need(len(b)>=64 and b[:2]==b"MZ","DOS")
p=u32(60)
need(p<=len(b)-24 and b[p:p+4]==b"PE\0\0" and u16(p+4)==0xaa64,"ARM64 PE")
n=u16(p+20);o=p+24
need(n>=112 and o+n<=len(b) and u16(o)==0x20b and u16(o+68)==10,"PE32+ EFI application")
need(0<u32(o+16)<u32(o+56),"entry RVA")
print("PASS ARM64 EFI PE32+ header")
