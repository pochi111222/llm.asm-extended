#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/pci_control.h"
struct mock {unsigned id,cmd,writes,ignore;};
static unsigned rd(void *v,unsigned b,unsigned d,unsigned f,unsigned r){(void)b;(void)d;(void)f;struct mock *m=v;return r==0?m->id:m->cmd|0xf9000000U;}
static void wr(void *v,unsigned b,unsigned d,unsigned f,unsigned r,unsigned short x){(void)b;(void)d;(void)f;assert(r==4);struct mock *m=v;m->writes++;if(!m->ignore)m->cmd=x;}
int main(void){struct mock m={0x100e8086,0x100,0,0};struct pci_control p={&m,rd,wr,{0,0,0,0x100e,0xfe000000}};
assert(pci_command_set(&p,2,4)&&m.cmd==0x102);assert(pci_command_set(&p,4,0)&&m.cmd==0x106);assert(pci_command_set(&p,0,6)&&m.cmd==0x100);assert(!pci_command_set(&p,1,0)&&m.writes==3);m.ignore=1;assert(!pci_command_set(&p,6,0));m.id=~0U;assert(!pci_command_set(&p,6,0)&&m.writes==4);
assert(pci_mmio_window(0xfe000000,0x20000));assert(!pci_mmio_window(0xf0000000,0x20000));assert(!pci_mmio_window(0xfe010000,0x20000));assert(!pci_mmio_window(0xfe000000,0x10000));assert(!pci_mmio_window(0xfe000000,0x4000000));puts("PASS: PCI command width, readback, device identity, conservative MMIO window");}
