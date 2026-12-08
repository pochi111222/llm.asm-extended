#ifndef E1000_DEVICE_H
#define E1000_DEVICE_H
#include "e1000_ring.h"
/* BSP polling only. Platform must supply coherent, exclusively owned DMA,
 * uncached MMIO, PCI memory/bus-master enable and a real delay callback.
 * Do not release DMA until device is reset/quiesced by platform. */
#define E1000_DMA_BYTES (2U*4096U+2U*E1000_RING_COUNT*E1000_BUFFER_BYTES)
struct e1000_io {void *ctx; unsigned (*read)(void *,unsigned); void (*write)(void *,unsigned,unsigned); void (*delay_us)(void *,unsigned);};
struct e1000_device {struct e1000_io io; volatile struct e1000_rx *rx; volatile struct e1000_tx *tx; unsigned char *rb,*tb; unsigned ri,ti,ready,drop;};
static inline void e1000_copy(void *dst,const void *src,unsigned n){unsigned char *d=dst;const unsigned char *s=src;while(n--)*d++=*s++;}
static inline void e1000_wr(struct e1000_device *d,unsigned r,unsigned v){d->io.write(d->io.ctx,r,v);}
static inline unsigned e1000_rd(struct e1000_device *d,unsigned r){return d->io.read(d->io.ctx,r);}
static inline int e1000_send(void *ctx,const void *buf,unsigned n){
 struct e1000_device *d=ctx;if(!d->ready||!buf||n<14||n>NET_FRAME_MAX)return -1;
 volatile struct e1000_tx *t=d->tx+d->ti;if((d->ti+1)%E1000_RING_COUNT==e1000_rd(d,0x3810)||!(t->status&1))return 0;
 __atomic_thread_fence(__ATOMIC_ACQUIRE);e1000_copy(d->tb+d->ti*E1000_BUFFER_BYTES,buf,n);
 t->length=(unsigned short)n;t->cmd=11;t->status=0;__atomic_thread_fence(__ATOMIC_RELEASE);
 d->ti=(d->ti+1)%E1000_RING_COUNT;e1000_wr(d,0x3818,d->ti);return 1;
}
static inline int e1000_receive(void *ctx,void *buf,unsigned cap,unsigned *n){
 struct e1000_device *d=ctx;if(!d->ready||!buf||!n)return -1;*n=0;
 volatile struct e1000_rx *r=d->rx+d->ri;if(!(r->status&1))return 0;
 __atomic_thread_fence(__ATOMIC_ACQUIRE);unsigned status=r->status,len=r->length;
 int ok=!d->drop&&(status&2)&&!r->errors&&len>=14&&len<=NET_FRAME_MAX&&len<=cap;
 d->drop=!(status&2);if(ok){e1000_copy(buf,d->rb+d->ri*E1000_BUFFER_BYTES,len);*n=len;}
 r->status=0;__atomic_thread_fence(__ATOMIC_RELEASE);e1000_wr(d,0x2818,d->ri);d->ri=(d->ri+1)%E1000_RING_COUNT;return ok?1:-1;
}
static inline int e1000_start(struct e1000_device *d,struct e1000_io io,void *mem,unsigned long long pa,struct net_nic *nic){
 if(!d||!nic||!mem||!io.read||!io.write||!io.delay_us||((__UINTPTR_TYPE__)mem&4095)||!pa||(pa&4095)||pa>0x100000000ULL-E1000_DMA_BYTES)return 0;
 *d=(struct e1000_device){.io=io};*nic=(struct net_nic){0};
 unsigned ctrl=e1000_rd(d,0);if(ctrl==~0U||e1000_rd(d,8)==~0U)return 0;
 e1000_wr(d,0xd8,~0U);e1000_wr(d,0x100,0);e1000_wr(d,0x400,0);(void)e1000_rd(d,8);e1000_wr(d,0,ctrl|(1U<<26));
 unsigned i;for(i=0;i<1000;i++){io.delay_us(io.ctx,100);ctrl=e1000_rd(d,0);if(ctrl==~0U)return 0;if(!(ctrl&(1U<<26)))break;}if(i==1000)return 0;
 io.delay_us(io.ctx,10000);
 e1000_wr(d,0xd8,~0U);(void)e1000_rd(d,0xc0);
 if((e1000_rd(d,0x100)&2)||(e1000_rd(d,0x400)&2))return 0;
 unsigned lo=e1000_rd(d,0x5400),hi=e1000_rd(d,0x5404);if(lo==~0U||hi==~0U||!(hi>>31)|| (lo&1)||(!(lo)&&!(hi&65535)))return 0;
 for(i=0;i<6;i++)nic->mac[i]=(unsigned char)(i<4?lo>>(8*i):hi>>(8*(i-4)));
 unsigned char *p=mem;for(i=0;i<E1000_DMA_BYTES;i++)p[i]=0;
 d->rx=(void*)p;d->tx=(void*)(p+4096);d->rb=p+8192;d->tb=d->rb+E1000_RING_COUNT*E1000_BUFFER_BYTES;
 if(!e1000_ring_init((void*)d->rx,(void*)d->tx,pa+8192,pa+8192+E1000_RING_COUNT*E1000_BUFFER_BYTES))return 0;
 for(i=0;i<128;i++)e1000_wr(d,0x5200+4*i,0);
 e1000_wr(d,0x2800,(unsigned)pa);e1000_wr(d,0x2804,0);e1000_wr(d,0x2808,512);e1000_wr(d,0x2810,0);e1000_wr(d,0x2818,31);
 e1000_wr(d,0x3800,(unsigned)pa+4096);e1000_wr(d,0x3804,0);e1000_wr(d,0x3808,512);e1000_wr(d,0x3810,0);e1000_wr(d,0x3818,0);
 e1000_wr(d,0,e1000_rd(d,0)|(1U<<6));e1000_wr(d,0x410,0x0060200a);
 __atomic_thread_fence(__ATOMIC_RELEASE);e1000_wr(d,0x400,0x0004010a);e1000_wr(d,0x100,0x04008002);
 if(e1000_rd(d,8)==~0U||e1000_rd(d,0x2800)!=(unsigned)pa||e1000_rd(d,0x2804)!=0||
    e1000_rd(d,0x2808)!=512||e1000_rd(d,0x3800)!=(unsigned)pa+4096||
    e1000_rd(d,0x3804)!=0||e1000_rd(d,0x3808)!=512||
    !(e1000_rd(d,0x100)&2)||!(e1000_rd(d,0x400)&2))return 0;
 d->ready=1;nic->ctx=d;nic->send=e1000_send;nic->receive=e1000_receive;return 1;
}
/* Stop software submission, mask interrupts, disable engines, request reset.
 * Success means reset bit cleared, NOT proof that all DMA is drained.
 * Platform must disable bus mastering and establish quiescence separately. */
static inline int e1000_stop_reset(struct e1000_device *d){
 if(!d||!d->io.read||!d->io.write||!d->io.delay_us)return 0;
 d->ready=0;
 if(e1000_rd(d,8)==~0U||e1000_rd(d,0)==~0U)return 0;
 e1000_wr(d,0xd8,~0U);e1000_wr(d,0x100,0);e1000_wr(d,0x400,0);
 if(e1000_rd(d,8)==~0U)return 0;
 unsigned initial=e1000_rd(d,0);if(initial==~0U)return 0;
 e1000_wr(d,0,initial|(1U<<26));
 for(unsigned i=0;i<1000;i++){
  d->io.delay_us(d->io.ctx,100);
  unsigned ctrl=e1000_rd(d,0);
  if(ctrl!=~0U&&!(ctrl&(1U<<26))){e1000_wr(d,0xd8,~0U);(void)e1000_rd(d,0xc0);return 1;}
 }
 return 0;
}
#endif
