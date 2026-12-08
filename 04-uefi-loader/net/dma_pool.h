#ifndef NET_DMA_POOL_H
#define NET_DMA_POOL_H
#include "../physical_memory.h"
#include "e1000_device.h"
/* Exclusive allocation from the live physical allocator, BSP only.
 * Caller must prove DMA has stopped before releasing. */
struct net_dma {pm_addr pa; void *ptr;};
static inline int net_dma_acquire(struct pm_state *pm,void *(*access)(pm_addr),struct net_dma *d){
 if(!pm||!access||!d||d->pa)return 0;
 pm_addr p;if(!pm_alloc_below(pm,E1000_DMA_BYTES/PM_PAGE,PM_PAGE,0x100000000ULL,&p))return 0;
 void *v=access(p);if(!v||((__UINTPTR_TYPE__)v&4095)){pm_release(pm,p,E1000_DMA_BYTES/PM_PAGE);return 0;}
 *d=(struct net_dma){p,v};return 1;
}
static inline int net_dma_release(struct pm_state *pm,struct net_dma *d,int quiesced){
 if(!pm||!d||!d->pa||!quiesced||!pm_release(pm,d->pa,E1000_DMA_BYTES/PM_PAGE))return 0;
 *d=(struct net_dma){0};return 1;
}
#endif
