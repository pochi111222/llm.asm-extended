#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/pci_bar.h"
struct mock {unsigned lo,hi,ml,mh,cmd,writes,fail;};
static unsigned rd(void *v,unsigned b,unsigned d,unsigned f,unsigned r){(void)b;(void)d;(void)f;struct mock*m=v;switch(r){case 0:return 0x100e8086;case 4:return m->cmd;case 12:return 0;case 16:return m->lo==~0U?m->ml:m->lo;case 20:return m->hi==~0U?m->mh:m->hi;}return 0;}
static void wr(void*v,unsigned b,unsigned d,unsigned f,unsigned r,unsigned x){(void)b;(void)d;(void)f;struct mock*m=v;m->writes++;if(m->fail&&x!=~0U)return;if(r==16)m->lo=x;else if(r==20)m->hi=x;else assert(0);}
int main(void){struct mock m={0xfe000000,0,0xfffe0000,0,0,0,0};struct pci_control p={&m,rd,0,{0,0,0,0x100e,0xfe000000}};struct pci_aperture a={0};assert(pci_bar0_probe(&p,wr,1,&a)==1&&a.size==0x20000&&a.base==p.nic.bar&&m.lo==0xfe000000);assert(pci_mmio_window(a.base,a.size));m.cmd=4;assert(!pci_bar0_probe(&p,wr,1,&a)&&m.writes==2);m.cmd=0;assert(!pci_bar0_probe(&p,wr,0,&a)&&m.writes==2);m.lo=0xfe000004;m.ml=0xfffc0004;m.mh=~0U;assert(pci_bar0_probe(&p,wr,1,&a)==1&&a.size==0x40000&&m.hi==0&&m.lo==0xfe000004);m.ml=0xfffa0004;assert(!pci_bar0_probe(&p,wr,1,&a));m.ml=0xfffc0004;m.fail=1;assert(pci_bar0_probe(&p,wr,1,&a)==-1);puts("PASS: BAR32/64 sizing, offline guard, invalid mask, restoration failure");}
