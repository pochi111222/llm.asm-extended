#!/usr/bin/env python3
"""Mirror probe.c ELF admission limits; build-host tool, no runtime dependency."""
import struct
import sys
from pathlib import Path


def validate(b):
    def need(ok, msg):
        if not ok:
            raise ValueError(msg)
    need(64 <= len(b) <= 262144, 'ELF file size outside loader limit')
    ident, typ, machine, version, entry, phoff, _, _, ehsize, phentsize, phnum, *_ = struct.unpack_from('<16sHHIQQQIHHHHHH', b)
    need(ident[:7] == b'\x7fELF\x02\x01\x01' and typ == 2 and machine == 62 and version == 1, 'not x86-64 LE ET_EXEC')
    need(ehsize == 64 and phentsize == 56 and phnum == 1 and phoff <= len(b)-56, 'program header invalid')
    kind, flags, offset, va, pa, filesz, memsz, _ = struct.unpack_from('<IIQQQQQQ', b, phoff)
    need(kind == 1 and flags & 1 and va == pa == 0x2000000, 'unexpected mapping')
    need(0 < memsz <= 0x200000 and filesz <= memsz and offset <= len(b) and filesz <= len(b)-offset, 'segment bounds invalid')
    need(va <= entry < va+filesz, 'entry outside file-backed load segment')
    return len(b), memsz


def main():
    try:
        size, mem = validate(Path(sys.argv[1]).read_bytes())
        print(f'ELF loader limits: file={size}, PT_LOAD memsz={mem}')
    except (ValueError, OSError, IndexError, struct.error) as e:
        print(f'ELF rejected: {e}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
