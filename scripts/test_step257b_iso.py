#!/usr/bin/env python3
"""Synthetic layout tests, optionally using the genuinely compiled EFI PE.
These fixtures are NOT bootable release images; never publish them.
"""
import struct
import sys
from pathlib import Path
from verify_uefi_iso import verify, validate_pe
from test_step257_tools import elf


def fixture(pe, kernel, config):
    b=bytearray(16*1024*1024)
    # FAT16: one reserved sector, two 64-sector FATs, 512 root entries,
    # 2 sectors per cluster; >4085 clusters.
    struct.pack_into('<HBHBHHBHHHII',b,11,512,2,1,2,512,32768,0xf8,64,32,64,0,0)
    b[510:512]=b'\x55\xaa'; fat=bytearray(64*512)
    struct.pack_into('<HH',fat,0,0xfff8,0xffff)
    root=129*512; data=161*512; next_c=2
    def allocate(content):
        nonlocal next_c
        first=next_c; count=max(1,(len(content)+1023)//1024)
        for c in range(first,first+count):
            struct.pack_into('<H',fat,c*2,c+1 if c+1<first+count else 0xffff)
        off=data+(first-2)*1024; b[off:off+len(content)]=content; next_c+=count
        return first
    def entry(name,attr,c,n):
        e=bytearray(32); e[:11]=name; e[11]=attr
        struct.pack_into('<HI',e,26,c,n); return e
    efi=allocate(pe); k=allocate(kernel)
    boot=allocate(entry(b'BOOTX64 EFI',32,efi,len(pe)))
    edir=allocate(entry(b'BOOT       ',16,boot,0))
    b[root:root+32]=entry(b'EFI        ',16,edir,0)
    b[root+32:root+64]=entry(b'KERNEL  ELF',32,k,len(kernel))
    if config is not None:
        c=allocate(config); b[root+64:root+96]=entry(b'CONFIG  INI',32,c,len(config))
    b[512:65*512]=fat; b[65*512:129*512]=fat
    iso=bytearray(24*2048+len(b)); n=len(iso)//2048
    for lba,typ in [(16,1),(17,0),(18,255)]:
        p=lba*2048; iso[p:p+7]=bytes([typ])+b'CD001\x01'
    struct.pack_into('<I',iso,16*2048+80,n)
    p=17*2048; iso[p+7:p+30]=b'EL TORITO SPECIFICATION'; struct.pack_into('<I',iso,p+71,20)
    p=20*2048; iso[p:p+2]=b'\x01\xef'; iso[p+30:p+32]=b'\x55\xaa'
    struct.pack_into('<H',iso,p+28,(-sum(struct.unpack('<16H',iso[p:p+32])))&65535)
    iso[p+32]=0x88; struct.pack_into('<H',iso,p+38,32768); struct.pack_into('<I',iso,p+40,24)
    iso[24*2048:]=b
    return bytes(iso),bytes(b)


def reject(*args):
    try: verify(*args)
    except ValueError: return
    raise AssertionError('invalid fixture accepted')


def main():
    if len(sys.argv)>1:
        pe=Path(sys.argv[1]).read_bytes(); validate_pe(pe)
    else:
        pe=bytearray(512); pe[:2]=b'MZ'; struct.pack_into('<I',pe,60,64); pe[64:68]=b'PE\0\0'
        struct.pack_into('<H',pe,68,0x8664); struct.pack_into('<H',pe,84,112)
        struct.pack_into('<H',pe,88,0x20b); struct.pack_into('<I',pe,104,0x1000)
        struct.pack_into('<I',pe,144,0x2000); struct.pack_into('<H',pe,156,10); pe=bytes(pe)
    k=bytes(elf()); config=b'[Boot]\n'
    iso,img=fixture(pe,k,config); verify(iso,img,pe,k,config)
    reject(iso,img,pe,k,None)
    reject(iso,img,pe,k,b'wrong')
    reject(iso,img,pe,k[:-1]+b'X',config)
    # Catalog corruption / wrong platform / bad extent / truncated ISO.
    for off in (20*2048+30,20*2048+1,20*2048+40):
        bad=bytearray(iso); bad[off]^=1; reject(bytes(bad),img,pe,k,config)
    reject(iso[:-2048],img,pe,k,config)
    # FAT mismatch, mirrored corrupt chain and missing config.
    bad=bytearray(img); bad[512+4]^=1; badiso=iso[:24*2048]+bad
    reject(badiso,bad,pe,k,config)
    bad=bytearray(img)
    for pos in (512+4,65*512+4): struct.pack_into('<H',bad,pos,2)
    reject(iso[:24*2048]+bad,bad,pe,k,config)
    iso,img=fixture(pe,k,None); verify(iso,img,pe,k,None); reject(iso,img,pe,k,config)
    print('PASS: ISO catalog/FAT/PE/ELF byte verification and corruption rejection (synthetic layout)')

if __name__=='__main__': main()
