#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/lifecycle.h"
static struct pm_state pm;
static _Alignas(4096) unsigned char mem[E1000_DMA_BYTES];
static void *access(pm_addr p){return p==0x100000?mem:0;}
struct mock {unsigned r[0x6000/4],cmd,stuck;};
static unsigned rd(void *p,unsigned r){return ((struct mock*)p)->r[r/4];}
static void wr(void *p,unsigned r,unsigned v){((struct mock*)p)->r[r/4]=v;}
static void delay(void *p,unsigned us){struct mock *m=p;(void)us;if(!m->stuck)m->r[0]&=~(1U<<26);}
static unsigned pr(void *p,unsigned b,unsigned d,unsigned f,unsigned r){(void)b;(void)d;(void)f;return r==0?0x100e8086:r==16?0xfe000000:((struct mock*)p)->cmd;}
static void pw(void *p,unsigned b,unsigned d,unsigned f,unsigned r,unsigned short v){(void)b;(void)d;(void)f;(void)r;((struct mock*)p)->cmd=v;}
int main(void){for(unsigned fail=0;fail<2;fail++){struct mock m={0};m.stuck=fail;m.r[0x5400/4]=2;m.r[0x5404/4]=0x80000100;struct pci_control p={&m,pr,pw,{0,0,0,0x100e,0xfe000000}};struct net_lifecycle s={0};struct e1000_io io={&m,rd,wr,delay};pm_init(&pm);assert(pm_add(&pm,0x100000,0x200000));pm_addr before=pm_free_bytes(&pm);assert(!net_lifecycle_start(&s,&p,&pm,access,io,0)&&!m.cmd);assert(net_lifecycle_start(&s,&p,&pm,access,io,1)==!fail);if(!fail){assert(s.active&&m.cmd==6);assert(net_lifecycle_stop(&s,&p));}assert(!s.active&&s.quarantined&&!(m.cmd&4)&&s.dma.pa&&pm_free_bytes(&pm)==before-E1000_DMA_BYTES);assert(!net_lifecycle_start(&s,&p,&pm,access,io,1));}puts("PASS: lifecycle admission, start, stop, timeout quarantine and DMA retention");}
