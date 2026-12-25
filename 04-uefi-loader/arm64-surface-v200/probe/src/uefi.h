#ifndef BM_ARM64_UEFI_H
#define BM_ARM64_UEFI_H
#include <stdint.h>
#include <stddef.h>
/* UEFI AArch64 uses the AAPCS64 calling convention, unlike x64 ms_abi.
 * Only the prefix/slots actually used are declared. */
typedef uint64_t EStatus;
typedef void *Handle;
typedef uint16_t Char16;
struct efi_hdr {uint64_t sig;uint32_t rev,size,crc,reserved;};
struct efi_out {
    void *reset;
    EStatus (*print)(struct efi_out *,Char16 *);
};
struct efi_bs {
    struct efi_hdr hdr;
    void *raise,*restore;
    EStatus (*alloc)(unsigned,unsigned,uint64_t,uint64_t *);
    EStatus (*free)(uint64_t,uint64_t);
    EStatus (*map)(uint64_t *,void *,uint64_t *,uint64_t *,uint32_t *);
    void *allocpool;
    EStatus (*freepool)(void *);
    void *before_handle[9]; /* offsets 80 .. 144 */
    EStatus (*handle)(Handle,void *,void **);
    void *before_exit[9]; /* offsets 160 .. 224 */
    EStatus (*exit_boot)(Handle,uint64_t);
    void *monotonic;
    EStatus (*stall)(uint64_t);
    EStatus (*watchdog)(uint64_t,uint64_t,uint64_t,Char16 *);
    void *connect,*disconnect,*open_protocol,*close_protocol,*open_info,*protocols;
    EStatus (*locate)(unsigned,void *,void *,uint64_t *,Handle **);
    EStatus (*locate_protocol)(void *,void *,void **);
};
struct efi_rt {
    struct efi_hdr hdr;
    void *before_get_variable[6];
    EStatus (*get_variable)(Char16 *,void *,uint32_t *,uint64_t *,void *);
};
_Static_assert(offsetof(struct efi_rt,get_variable)==72,"GetVariable ABI");
struct efi_st {
    struct efi_hdr hdr;
    void *vendor;
    uint32_t revision;
    void *cin_handle,*cin,*cout_handle;
    struct efi_out *out;
    void *err_handle,*err,*runtime;
    struct efi_bs *bs;
    uint64_t config_count;
    void *config;
};
struct efi_desc {uint32_t type,pad;uint64_t phys,virt,pages,attr;};
_Static_assert(sizeof(struct efi_desc)==40,"descriptor size");
_Static_assert(offsetof(struct efi_st,bs)==96,"system table ABI");
_Static_assert(offsetof(struct efi_bs,map)==56,"memory map ABI");
_Static_assert(offsetof(struct efi_bs,exit_boot)==232,"exit ABI");
_Static_assert(offsetof(struct efi_bs,freepool)==72,"free pool ABI");
_Static_assert(offsetof(struct efi_bs,handle)==152,"handle protocol ABI");
_Static_assert(offsetof(struct efi_bs,locate)==312,"locate ABI");
_Static_assert(offsetof(struct efi_bs,locate_protocol)==320,"LocateProtocol ABI");
#define EFI_ERR(n) (0x8000000000000000ULL|(n))
#define EFI_INVALID_PARAMETER EFI_ERR(2)
#define EFI_BUFFER_TOO_SMALL EFI_ERR(5)
#define EFI_DEVICE_ERROR EFI_ERR(7)
#endif
