#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../04-uefi-loader/net/e1000_device.h"
static _Alignas(4096) unsigned char dma[E1000_DMA_BYTES];
struct mock {unsigned r[0x6000/4];int stuck;};
static unsigned rd(void *p,unsigned r){return ((struct mock*)p)->r[r/4];}
static void wr(void *p,unsigned r,unsigned v){((struct mock*)p)->r[r/4]=v;}
static void delay(void *p,unsigned us){struct mock *m=p;(void)us;if(!m->stuck)m->r[0]&=~(1U<<26);}
int main(void){struct mock m={0};struct e1000_device d;struct net_nic n;struct e1000_io io={&m,rd,wr,delay};m.r[0x5400/4]=0x33221102;m.r[0x5404/4]=0x80005544;
 assert(!e1000_start(&d,io,dma,0xfffff000,&n));m.stuck=1;assert(!e1000_start(&d,io,dma,0x100000,&n));m.stuck=0;assert(e1000_start(&d,io,dma,0x100000,&n));assert(n.mac[0]==2&&n.mac[5]==0x55&&m.r[0x2818/4]==31);
 unsigned char frame[60],out[60];memset(frame,42,60);for(unsigned i=0;i<31;i++)assert(n.send(n.ctx,frame,60)==1);assert(!n.send(n.ctx,frame,60));m.r[0x3810/4]=1;assert(n.send(n.ctx,frame,60)==1&&m.r[0x3818/4]==0);m.r[0x3810/4]=2;d.tx[0].status=1;assert(n.send(n.ctx,frame,60)==1&&m.r[0x3818/4]==1&&!memcmp(d.tb,frame,60));
 unsigned len;assert(!n.receive(n.ctx,out,60,&len));memcpy(d.rb,frame,60);d.rx[0].length=60;d.rx[0].status=3;assert(n.receive(n.ctx,out,60,&len)==1&&len==60&&!memcmp(out,frame,60));d.rx[1].status=1;assert(n.receive(n.ctx,out,60,&len)==-1);d.rx[2].status=3;d.rx[2].length=60;assert(n.receive(n.ctx,out,60,&len)==-1);d.rx[3].status=3;d.rx[3].length=60;assert(n.receive(n.ctx,out,10,&len)==-1);puts("PASS: e1000 mock reset timeout, MAC, DMA bounds, TX wrap/busy, RX copy/drop");}
