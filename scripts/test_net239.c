#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/hal/hal_mmu.h"
#include "../04-uefi-loader/net/e1000_device.h"
static pm_addr ram[4][512];
static void *access_page(pm_addr p){return p>=4096&&p<=16384?ram[p/4096-1]:0;}
static void flush(pm_addr p){(void)p;}
struct mock {unsigned r[0x6000/4];int stuck;};
static unsigned rd(void *p,unsigned r){return ((struct mock*)p)->r[r/4];}
static void wr(void *p,unsigned r,unsigned v){((struct mock*)p)->r[r/4]=v;}
static void delay(void *p,unsigned us){struct mock *m=p;(void)us;if(!m->stuck)m->r[0]&=~(1U<<26);}
int main(void){static struct pm_state s;pm_init(&s);struct mmu m={4096,&s,access_page,flush};
 ram[0][0]=8192|3;ram[1][3]=12288|3;unsigned i=(0xfe000000ULL>>21)&511;
 ram[2][i]=0xfe000000ULL|155;assert(mmu_identity_device(&m,0xfe000000,0x20000));
 assert(!mmu_identity_device(&m,0xfe000000,0x201000));ram[2][i]^=8;assert(!mmu_identity_device(&m,0xfe000000,4096));ram[2][i]^=8;
 ram[2][i]^=4096;assert(!mmu_identity_device(&m,0xfe000000,4096));ram[2][i]^=4096;
 ram[2][i]^=0x200000;assert(!mmu_identity_device(&m,0xfe000000,4096));ram[2][i]^=0x200000;
 assert(pm_add(&s,0xfe001000,0xfe002000));assert(!mmu_identity_device(&m,0xfe000000,8192));assert(mmu_identity_device(&m,0xfe000000,4096));
 struct mock a={0};struct e1000_device d={.io={&a,rd,wr,delay},.ready=1};a.stuck=1;assert(!e1000_stop_reset(&d)&&!d.ready);assert(e1000_send(&d,"x",1)==-1);a.stuck=0;assert(e1000_stop_reset(&d)&&!d.ready);assert(a.r[0x100/4]==0&&a.r[0x400/4]==0);
 puts("PASS: identity MMIO flags, alias avoidance, RAM overlap, NIC reset stop/timeout");}
