#ifndef NET_PCI_BAR_H
#define NET_PCI_BAR_H
#include "pci_control.h"
typedef void (*pci_write32_fn)(void *,unsigned,unsigned,unsigned,unsigned,unsigned);
struct pci_aperture {unsigned long long base,size;};
/* Offline, exclusively owned device only. Caller must establish DMA quiescence.
 * Requires I/O, memory decode and bus master already disabled; leaves them disabled.
 * -1 means restoration failed: quarantine device, never enable it. */
static inline int pci_bar0_probe(struct pci_control *p,pci_write32_fn wr,int quiescent,struct pci_aperture *out){
 if(!p||!p->read||!wr||!out||!quiescent)return 0;
 struct pci_nic n=p->nic; void *c=p->ctx; unsigned b=n.bus,d=n.dev,f=n.fn;
 #define RD(r) p->read(c,b,d,f,r)
 #define WR(r,v) wr(c,b,d,f,r,v)
 if(RD(0)!=((n.device<<16)|0x8086U)||(RD(4)&7)||(RD(12)&0x7f0000))return 0;
 unsigned lo=RD(16),hi=0; int wide=(lo&6)==4;
 if((lo&1)||((lo&6)!=0&&!wide)||lo==~0U)return 0;
 if(wide)hi=RD(20);
 unsigned long long base=((unsigned long long)hi<<32)|(lo&~15U);
 if(!base||base!=n.bar)return 0;
 WR(16,~0U);if(wide)WR(20,~0U);
 unsigned ml=RD(16),mh=wide?RD(20):0;
 if(wide)WR(20,hi);
 WR(16,lo);
 if(RD(16)!=lo||(wide&&RD(20)!=hi))return -1;
 unsigned long long mask=((unsigned long long)mh<<32)|(ml&~15U);
 if(!wide)mask|=0xffffffff00000000ULL;
 unsigned long long size=~mask+1;
 if((ml&15)!=(lo&15)||!size||(size&(size-1))||size<0x20000ULL||(base&(size-1))||base>~0ULL-(size-1))return 0;
 *out=(struct pci_aperture){base,size};return 1;
 #undef RD
 #undef WR
}
#endif
