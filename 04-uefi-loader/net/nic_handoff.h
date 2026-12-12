#ifndef NIC_HANDOFF_H
#define NIC_HANDOFF_H
#include "pci_bar.h"
/* Plain data only across ExitBootServices; never pass a firmware pointer. */
enum { FW_NIC_NONE, FW_NIC_DISCOVERY, FW_NIC_CLAIM, FW_NIC_COMMAND,
       FW_NIC_RESET, FW_NIC_BAR, FW_NIC_MAP, FW_NIC_READY, FW_NIC_POST_EXIT };
struct fw_nic_handoff {
 unsigned stage, bdf, device, command_before, command_after, reset_ctrl;
 unsigned long long base, size, status;
};
_Static_assert(sizeof(struct fw_nic_handoff)==48,"NIC handoff ABI");
static inline unsigned pci_bdf(struct pci_nic n){return (n.bus<<8)|(n.dev<<3)|n.fn;}
static inline int pci_handoff_identity(struct pci_control *p){
 struct pci_nic n=p->nic;
 unsigned id=p->read(p->ctx,n.bus,n.dev,n.fn,0),lo=p->read(p->ctx,n.bus,n.dev,n.fn,16);
 if(id!=((n.device<<16)|0x8086U)||!pci_nic_supported(n.device)||
    (p->read(p->ctx,n.bus,n.dev,n.fn,8)>>16)!=0x0200||
    (p->read(p->ctx,n.bus,n.dev,n.fn,12)&0x7f0000)||lo==~0U||(lo&1)||((lo&6)!=0&&(lo&6)!=4))return 0;
 unsigned long long base=lo&~15U;
 if((lo&6)==4)base|=(unsigned long long)p->read(p->ctx,n.bus,n.dev,n.fn,20)<<32;
 return base==n.bar;
}
/* Only the firmware-side exclusively claimed controller may change I/O decode.
 * Never write PCI Status W1C bits. Bus mastering must remain disabled. */
static inline int pci_handoff_command(struct pci_control *p,unsigned decode,unsigned *actual){
 struct pci_nic n=p->nic;
 if((decode!=0&&decode!=2)||!pci_handoff_identity(p))return 0;
 unsigned old=p->read(p->ctx,n.bus,n.dev,n.fn,4);
 if(old==~0U)return 0;
 unsigned want=(old&0xfff8U)|decode;
 p->write16(p->ctx,n.bus,n.dev,n.fn,4,(unsigned short)want);
 unsigned got=p->read(p->ctx,n.bus,n.dev,n.fn,4);*actual=got&65535U;
 return got!=~0U&&*actual==want&&pci_handoff_identity(p);
}
/* Candidate 32-bit PCI apertures on VMware and Q35 (2–4 GiB).
 * This is not proof of a PCI hole: the final firmware map must exclude
 * RAM across every rounded 2 MiB page, and the kernel revalidates it. */
static inline int fw_nic_window(unsigned long long base,unsigned long long size){
 return size>=0x20000ULL&&!(size&(size-1))&&!(base&(size-1))&&
 base>=0x80000000ULL&&base<0x100000000ULL&&size<=0x100000000ULL-base&&size<=0x2000000ULL;
}
/* EFI_SUCCESS or EFI_NOT_FOUND permits attempting (not granting) claim. */
static inline int fw_nic_disconnect_allows_claim(unsigned long long status){
 return status==0||status==0x800000000000000eULL;
}
struct fw_nic_io {void *ctx;int (*read)(void*,unsigned,unsigned*);int (*write)(void*,unsigned,unsigned);int (*stall)(void*,unsigned);};
static inline int fw_nic_read(struct fw_nic_io io,unsigned reg,unsigned *v){return io.read(io.ctx,reg,v)&&*v!=~0U;}
/* PCI I/O protocol validates BAR-relative access; bus master is OFF before
 * any engine/reset write. Failure leaves the caller responsible for decode off. */
static inline int fw_nic_reset(struct fw_nic_io io,unsigned *ctrl){
 unsigned x,r,t;
 if(!io.read||!io.write||!io.stall||!fw_nic_read(io,8,&x)||
    !io.write(io.ctx,0xd8,~0U)||!io.write(io.ctx,0x100,0)||!io.write(io.ctx,0x400,0)||
    !fw_nic_read(io,8,&x)||!fw_nic_read(io,0,ctrl)||!io.write(io.ctx,0,*ctrl|(1U<<26)))return 0;
 for(unsigned i=0;i<1000;i++){
  if(!io.stall(io.ctx,100)||!fw_nic_read(io,0,ctrl))return 0;
  if(!(*ctrl&(1U<<26))){
   if(!io.stall(io.ctx,10000)||!io.write(io.ctx,0xd8,~0U)||!fw_nic_read(io,0xc0,&x)||
      !fw_nic_read(io,0x100,&r)||!fw_nic_read(io,0x400,&t))return 0;
   return !(r&2)&&!(t&2);
  }
 }
 return 0;
}
static inline int fw_nic_prepare(struct pci_control *p,pci_write32_fn wr,struct fw_nic_io io,struct fw_nic_handoff *h){
 struct pci_nic n=p->nic;struct pci_aperture a;
 h->stage=FW_NIC_COMMAND;
 if(!pci_handoff_identity(p))return 0;
 h->command_before=p->read(p->ctx,n.bus,n.dev,n.fn,4)&65535U;
 if(!pci_handoff_command(p,0,&h->command_after)||!pci_handoff_command(p,2,&h->command_after))goto fail;
 h->stage=FW_NIC_RESET;
 if(!fw_nic_reset(io,&h->reset_ctrl))goto fail;
 if(!pci_handoff_command(p,0,&h->command_after))goto fail;
 h->stage=FW_NIC_BAR;
 if(pci_bar0_probe(p,wr,1,&a)!=1||!fw_nic_window(a.base,a.size))goto fail;
 h->bdf=pci_bdf(n);h->device=n.device;h->base=a.base;h->size=a.size;
 h->stage=FW_NIC_MAP;return 1;
fail:
 (void)pci_handoff_command(p,0,&h->command_after);return 0;
}
/* No firmware RAM (including boot-services or runtime memory) may overlap
 * the full 2 MiB pages whose cache attributes are changed. Reserved and MMIO
 * ranges are accepted only for a known assigned BAR in the PCI hole. */
static inline int fw_nic_map_range(const struct fw_nic_handoff *h,const void *map,unsigned long long bytes,unsigned long long stride){
 if(!fw_nic_window(h->base,h->size)||!map||((__UINTPTR_TYPE__)map&7)||stride<40||(stride&7)||!bytes||bytes>262144||bytes%stride)return 0;
 unsigned long long lo=h->base&~0x1fffffULL,hi=(h->base+h->size+0x1fffffULL)&~0x1fffffULL;
 for(unsigned long long i=0;i<bytes;i+=stride){
  const unsigned char *d=(const unsigned char*)map+i;
  unsigned type=*(const unsigned*)d;
  unsigned long long base=*(const unsigned long long*)(d+8),pages=*(const unsigned long long*)(d+24);
  if(pages>(~0ULL-base)/4096)return 0;
  if(pages&&lo<base+pages*4096&&base<hi&&type!=0&&type!=11)return 0;
 }
 return 1;
}
static inline int fw_nic_verify(struct pci_control *p,const struct fw_nic_handoff *h){
 struct pci_nic n=p->nic;
 return h->stage==FW_NIC_READY&&h->bdf==pci_bdf(n)&&h->device==n.device&&h->base==n.bar&&
 fw_nic_window(h->base,h->size)&&pci_handoff_identity(p)&&
 (p->read(p->ctx,n.bus,n.dev,n.fn,4)&7)==0;
}
#endif
