#!/usr/bin/env python3
"""Build-time verification of the project's single UEFI El Torito FAT16 image.
No firmware/emulator is involved. This intentionally accepts only the layout
created by build.sh, not arbitrary ISO or FAT filesystems.
"""
import argparse
import hashlib
import json
import struct
from pathlib import Path
from verify_uefi_elf import validate as validate_elf


def need(ok, message):
    if not ok:
        raise ValueError(message)


def u16(b, p):
    return struct.unpack_from('<H', b, p)[0]


def u32(b, p):
    return struct.unpack_from('<I', b, p)[0]


def validate_pe(b):
    need(len(b) >= 64 and b[:2] == b'MZ', 'missing DOS header')
    p = u32(b, 60)
    need(p <= len(b)-24 and b[p:p+4] == b'PE\0\0', 'invalid PE header')
    need(u16(b, p+4) == 0x8664, 'PE is not x86-64')
    n = u16(b, p+20)
    need(n >= 112 and p+24+n <= len(b), 'invalid PE optional header')
    opt = p+24
    need(u16(b, opt) == 0x20b and u16(b, opt+68) == 10, 'not PE32+ EFI application')
    need(0 < u32(b, opt+16) < u32(b, opt+56), 'invalid PE entry RVA')


def extract_boot_image(iso):
    sector = 2048
    need(len(iso) % sector == 0 and len(iso) >= 18*sector, 'invalid ISO length')
    catalog = None
    pvd = False
    ended = False
    for p in range(16*sector, min(len(iso), 256*sector), sector):
        d = iso[p:p+sector]
        need(d[1:7] == b'CD001\x01', 'invalid ISO descriptor')
        if d[0] == 1:
            pvd = True
            need(u32(d, 80)*sector <= len(iso), 'ISO volume truncated')
        if d[0] == 0 and d[7:39].rstrip(b'\0 ') == b'EL TORITO SPECIFICATION':
            need(catalog is None, 'multiple El Torito records')
            catalog = u32(d, 71)*sector
        if d[0] == 255:
            ended = True
            break
    need(pvd and ended and catalog is not None, 'missing ISO/El Torito descriptor')
    need(16*sector <= catalog <= len(iso)-sector, 'invalid boot catalog address')
    c = iso[catalog:catalog+sector]
    need(c[0] == 1 and c[30:32] == b'\x55\xaa' and sum(struct.unpack('<16H', c[:32])) % 65536 == 0, 'invalid boot catalog validation entry')
    # xorriso may emit the EFI entry as the default or in a section.
    entries = [(c[1], c[32:64])]
    p = 64
    while p+32 <= len(c) and c[p] in (0x90, 0x91):
        final, platform, count = c[p], c[p+1], u16(c,p+2)
        p += 32
        need(count > 0 and p+32*count <= len(c), 'invalid catalog section count')
        entries.extend((platform, c[q:q+32]) for q in range(p,p+32*count,32))
        p += 32*count
        if final == 0x91:
            break
    efi = [e for platform,e in entries if platform == 0xef and e[0] == 0x88 and e[1] == 0]
    need(len(efi) == 1, 'expected exactly one bootable EFI no-emulation entry')
    e = efi[0]; start = u32(e,8)*sector; length = u16(e,6)*512
    need(start >= 16*sector and length == 16*1024*1024 and start+length <= len(iso), 'unexpected EFI image extent')
    return iso[start:start+length]


class Fat16:
    """Read only the fixed-size FAT16 boot image and its 8.3 file names."""
    def __init__(self, b):
        self.b = b
        need(len(b) == 16*1024*1024 and b[510:512] == b'\x55\xaa', 'invalid FAT boot sector')
        bps, spc, reserved, fats, roots = u16(b,11), b[13], u16(b,14), b[16], u16(b,17)
        total, fatsec = u16(b,19) or u32(b,32), u16(b,22)
        need(bps == 512 and spc in (1,2,4,8,16,32,64,128) and reserved > 0 and fats == 2 and roots > 0 and fatsec > 0 and total*512 == len(b), 'unexpected FAT geometry')
        self.cluster_size = spc*512
        fat_start, fat_size = reserved*512, fatsec*512
        self.root_start = fat_start + fats*fat_size
        self.root_bytes = roots*32
        self.data_start = self.root_start + ((self.root_bytes+511)//512)*512
        self.count = (len(b)-self.data_start)//self.cluster_size
        need(4085 <= self.count < 65525 and (self.count+2)*2 <= fat_size, 'not a valid FAT16 geometry')
        self.fat = b[fat_start:fat_start+fat_size]
        need(self.fat == b[fat_start+fat_size:fat_start+2*fat_size], 'FAT copies differ')

    def chain(self, c, max_bytes):
        seen = set(); chunks = []; size = 0
        while True:
            need(2 <= c < self.count+2 and c not in seen, 'invalid or cyclic FAT chain')
            seen.add(c)
            start = self.data_start + (c-2)*self.cluster_size
            chunks.append(self.b[start:start+self.cluster_size]); size += self.cluster_size
            need(size <= max_bytes, 'FAT chain exceeds expected bound')
            c = u16(self.fat,c*2)
            if c >= 0xfff8:
                return b''.join(chunks)

    @staticmethod
    def entry(data, name):
        found = []
        for p in range(0,len(data)-31,32):
            e = data[p:p+32]
            if e[0] == 0:
                break
            if e[0] == 0xe5 or e[11] & 8 or e[:11] != name:
                continue
            found.append(e)
        need(len(found) <= 1, 'duplicate FAT directory entry')
        return found[0] if found else None

    def read(self, names):
        data = self.b[self.root_start:self.root_start+self.root_bytes]
        for i,name in enumerate(names):
            e = self.entry(data,name)
            if e is None:
                return None
            directory = i+1 < len(names)
            need(bool(e[11]&16) == directory and u16(e,20) == 0, 'unexpected FAT entry type')
            c, size = u16(e,26), u32(e,28)
            if directory:
                data = self.chain(c, len(self.b))
            else:
                if size == 0:
                    need(c == 0, 'empty file has cluster chain')
                    return b''
                need(size <= len(self.b), 'FAT file exceeds image')
                data = self.chain(c, ((size+self.cluster_size-1)//self.cluster_size)*self.cluster_size)
                need(len(data) >= size, 'truncated FAT file')
                return data[:size]


def verify(iso, image, pe, elf, config):
    validate_pe(pe)
    file_size, mem_size = validate_elf(elf)
    need(extract_boot_image(iso) == image, 'ISO boot catalog does not point at supplied FAT image')
    fat = Fat16(image)
    need(fat.read([b'EFI        ',b'BOOT       ',b'BOOTX64 EFI']) == pe, 'BOOTX64.EFI differs or missing')
    need(fat.read([b'KERNEL  ELF']) == elf, 'KERNEL.ELF differs or missing')
    need(fat.read([b'CONFIG  INI']) == config, 'CONFIG.INI differs or unexpected presence/absence')
    sha = lambda b: hashlib.sha256(b).hexdigest()
    return dict(iso_sha256=sha(iso), boot_image_sha256=sha(image), efi_sha256=sha(pe), kernel_sha256=sha(elf), config_sha256=None if config is None else sha(config), elf_file_bytes=file_size, elf_memory_bytes=mem_size)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('iso','image','efi','elf'):
        p.add_argument(name,type=Path)
    p.add_argument('--config',type=Path)
    p.add_argument('--report',type=Path,required=True)
    a=p.parse_args()
    try:
        result=verify(*(getattr(a,n).read_bytes() for n in ('iso','image','efi','elf')), a.config.read_bytes() if a.config else None)
        a.report.write_text(json.dumps(result,indent=2)+'\n')
    except (OSError,ValueError,struct.error) as e:
        p.exit(1,f'ISO verification failed: {e}\n')
    print('PASS: EFI catalog, FAT contents, PE and ELF admission, SHA256')

if __name__ == '__main__':
    main()
