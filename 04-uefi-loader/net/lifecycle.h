#ifndef NET_LIFECYCLE_H
#define NET_LIFECYCLE_H
#include "dma_pool.h"
#include "pci_control.h"
/* BSP-only lifecycle. Platform must independently establish exclusive ownership,
 * BAR aperture and effective UC mapping before calling start. No automatic
 * DMA release on failure: bus-master readback is not a drain guarantee. */
struct net_lifecycle {struct net_dma dma; struct e1000_device dev; struct net_nic nic; unsigned touched,active,quarantined;};
/* Abandon an invalid mapping without touching MMIO. Retain all DMA pages. */
static inline void net_lifecycle_abandon(struct net_lifecycle *s,struct pci_control *p){
 s->active=0;s->dev.ready=0;s->nic=(struct net_nic){0};s->quarantined=1;
 (void)pci_command_set(p,0,6);
}
static inline int net_lifecycle_healthy(struct net_lifecycle *s,struct pci_control *p){
 if(!s->active||!s->dev.ready||!pci_runtime_mapping(p))return 0;
 struct pci_nic n=p->nic;
 if((p->read(p->ctx,n.bus,n.dev,n.fn,4)&7)!=6)return 0;
 return e1000_rd(&s->dev,8)!=~0U;
}
static inline int net_lifecycle_stop(struct net_lifecycle *s,struct pci_control *p){
 if(!s||!p)return 0;
 s->active=0;s->nic=(struct net_nic){0};
 int reset=!s->touched||(pci_runtime_mapping(p)&&e1000_stop_reset(&s->dev));
 int disabled=pci_command_set(p,0,6);
 s->quarantined=1; /* retain DMA even on success until platform proves drain */
 return reset&&disabled;
}
static inline int net_lifecycle_start(struct net_lifecycle *s,struct pci_control *p,struct pm_state *pm,void *(*access)(pm_addr),struct e1000_io io,int admitted){
 if(!s||!p||!admitted||s->dma.pa||s->touched||s->quarantined||!io.read||!io.write||!io.delay_us)return 0;
 if(!pci_command_set(p,2,4)||!pci_runtime_mapping(p)){s->quarantined=1;(void)pci_command_set(p,0,6);return 0;}
 if(!net_dma_acquire(pm,access,&s->dma)){if(!pci_command_set(p,0,6))s->quarantined=1;return 0;}
 /* Reset and install our own rings with bus mastering OFF. No stale
  * firmware ring may perform DMA when bus mastering is enabled. */
 s->touched=1;
 if(!e1000_start(&s->dev,io,s->dma.ptr,s->dma.pa,&s->nic)){(void)net_lifecycle_stop(s,p);return 0;}
 if(!pci_runtime_mapping(p)||!pci_command_set(p,6,0)){(void)net_lifecycle_stop(s,p);return 0;}
 s->active=1;return 1;
}
#endif
