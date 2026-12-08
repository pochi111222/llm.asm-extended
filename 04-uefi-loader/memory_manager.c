#include "memory_manager.h"
static pm_addr pages_for(pm_addr n){return n/PM_PAGE+!!(n%PM_PAGE);}
int vm_init(struct vm_manager *v,struct mmu *m){
 if(!v||!m||!m->pm||!m->access||!m->invalidate)return 0;
 v->mmu=m;v->failed=0;pm_init(&v->virtual_ranges);
 for(unsigned i=0;i<VM_CAP;i++)v->records[i].base=0;
 return pm_add(&v->virtual_ranges,MMU_BASE,MMU_END);
}
/* On an unexpected internal inconsistency, poison the manager rather than
 * allowing a possibly still mapped physical frame to be reused. */
static int cleanup(struct vm_manager *v,struct vm_record *r,pm_addr mapped){
 while(mapped){pm_addr p;--mapped;if(!mmu_unmap(v->mmu,r->base+mapped*PM_PAGE,&p)){v->failed=1;return 0;}}
 while(r->count){struct pm_range c=r->chunks[r->count-1];
  if(!pm_release(v->mmu->pm,c.base,(c.end-c.base)/PM_PAGE)){v->failed=1;return 0;}--r->count;}
 if(!pm_release(&v->virtual_ranges,r->base,r->pages)){v->failed=1;return 0;}
 r->base=0;return 1;
}
int vm_alloc(struct vm_manager *v,pm_addr bytes,pm_addr align,pm_addr *out){
 if(!v||v->failed||!out||!bytes||!align||(align&(align-1)))return 0;
 if(align<PM_PAGE)align=PM_PAGE;
 unsigned i=0;while(i<VM_CAP&&v->records[i].base)i++;if(i==VM_CAP)return 0;
 struct vm_record *r=&v->records[i];pm_addr n=pages_for(bytes),mapped=0;
 if(!pm_alloc(&v->virtual_ranges,n,align,&r->base))return 0;
 r->pages=n;r->bytes=bytes;r->count=0;
 while(mapped<n){pm_addr count=n-mapped,p;
  if(r->count==VM_CHUNKS)goto fail;
  while(!pm_alloc(v->mmu->pm,count,PM_PAGE,&p)){if(count==1)goto fail;count/=2;}
  r->chunks[r->count++]=(struct pm_range){p,p+count*PM_PAGE};
  for(pm_addr j=0;j<count;j++){
   unsigned char *ptr=v->mmu->access(p+j*PM_PAGE);if(!ptr)goto fail;
   for(unsigned k=0;k<PM_PAGE;k++)ptr[k]=0;
   if(!mmu_map(v->mmu,r->base+mapped*PM_PAGE,p+j*PM_PAGE,1))goto fail;
   ++mapped;
  }
 }
 *out=r->base;return 1;
fail: cleanup(v,r,mapped);return 0;
}
int vm_release(struct vm_manager *v,pm_addr base,pm_addr bytes){
 if(!v||v->failed||!base||!bytes)return 0;
 for(unsigned i=0;i<VM_CAP;i++){struct vm_record *r=&v->records[i];
  if(r->base==base&&r->bytes==bytes)return cleanup(v,r,r->pages);}
 return 0;
}
