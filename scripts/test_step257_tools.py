import struct
from verify_uefi_elf import validate

def elf():
    b = bytearray(128)
    struct.pack_into('<16sHHIQQQIHHHHHH', b, 0, b'\x7fELF\x02\x01\x01', 2, 62, 1, 0x2000000, 64, 0, 0, 64, 56, 1, 0, 0, 0)
    struct.pack_into('<IIQQQQQQ', b, 64, 1, 7, 120, 0x2000000, 0x2000000, 8, 0x200000, 4096)
    return b
assert validate(elf()) == (128, 0x200000)
for off, fmt, value in [(16,'H',3),(56,'H',2),(32,'Q',128),(24,'Q',0x2000008),(64,'I',2),(68,'I',6),(72,'Q',129),(96,'Q',9),(104,'Q',0x200001)]:
    b=elf();struct.pack_into('<'+fmt,b,off,value)
    try: validate(b)
    except ValueError: pass
    else: raise AssertionError((off, value))
for b in [b'',elf()+bytes(262144)]:
    try: validate(b)
    except ValueError: pass
    else: raise AssertionError('size accepted')
print('PASS: ELF loader admission mirror: valid boundary and malformed headers/segments')
