#ifndef NET_PCI_CONTROL_H
#define NET_PCI_CONTROL_H
#include "pci_nic.h"
/* BSP only. Command writes are 16-bit: never write W1C status bits. */
typedef void (*pci_write16_fn)(void *,unsigned,unsigned,unsigned,unsigned,unsigned short);
struct pci_control {void *ctx; pci_read_fn read; pci_write16_fn write16; struct pci_nic nic;};
static inline int pci_command_set(struct pci_control *p,unsigned set,unsigned clear){
 if(!p||!p->read||!p->write16||(set|clear)&~6U||(set&clear))return 0;
 struct pci_nic n=p->nic;unsigned id=p->read(p->ctx,n.bus,n.dev,n.fn,0);
 if(id!=((n.device<<16)|0x8086U))return 0;
 unsigned old=p->read(p->ctx,n.bus,n.dev,n.fn,4)&65535U;
 unsigned want=(old|set)&~clear;
 p->write16(p->ctx,n.bus,n.dev,n.fn,4,(unsigned short)want);
 return (p->read(p->ctx,n.bus,n.dev,n.fn,4)&65535U)==want;
}
/* Check ownership before accessing a cached MMIO mapping. A changed BAR or
 * missing device must never be reset through the old address. */
static inline int pci_runtime_mapping(struct pci_control *p){
 if(!p||!p->read)return 0;
 struct pci_nic n=p->nic;
 if(p->read(p->ctx,n.bus,n.dev,n.fn,0)!=((n.device<<16)|0x8086U))return 0;
 unsigned cmd=p->read(p->ctx,n.bus,n.dev,n.fn,4),lo=p->read(p->ctx,n.bus,n.dev,n.fn,16);
 if(cmd==~0U||!(cmd&2)||lo==~0U||(lo&1)||((lo&6)!=0&&(lo&6)!=4))return 0;
 unsigned long long base=lo&~15U;
 if((lo&6)==4)base|=(unsigned long long)p->read(p->ctx,n.bus,n.dev,n.fn,20)<<32;
 return base==n.bar;
}
/* Conservative policy: only the existing UC identity-map window. Caller
 * must independently establish BAR aperture and firmware resource ownership. */
static inline int pci_mmio_window(unsigned long long base,unsigned long long size){
 return size>=0x20000ULL && !(size&(size-1)) && !(base&(size-1)) &&
 base>=0xfe000000ULL && base<0x100000000ULL && size<=0x100000000ULL-base;
}
#endif
