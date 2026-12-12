#include "../hal_mmu.h"
#include "../../identity_plan.h"
static pm_addr identity_limit=ID_LEGACY;
int x86_identity_set_limit(pm_addr limit){if(!id_limit_valid(limit))return 0;identity_limit=limit;return 1;}
#define MASK 0x000ffffffffff000ULL
#define P 1ULL
#define W 2ULL
#define PS 128ULL
static int valid(pm_addr v){return v>=MMU_BASE&&v<MMIO_END&&!(v&4095);}
static pm_addr *table(struct mmu *m,pm_addr p){return m->access(p&MASK);}
static int empty(pm_addr *t){for(unsigned i=0;i<512;i++)if(t[i])return 0;return 1;}
/* Roll back newly allocated intermediate tables on failure. */
static int map_flags(struct mmu *m,pm_addr v,pm_addr p,pm_addr flags){
 if(!valid(v)||!p||(p&~MASK))return 0;
 pm_addr *t=table(m,m->root), *slots[3];pm_addr pages[3];unsigned n=0;
 if(!t)return 0;
 for(int shift=39;shift>=21;shift-=9){
  pm_addr *e=&t[(v>>shift)&511];
  if(!*e){pm_addr a;if(!pm_alloc(m->pm,1,4096,&a))goto fail;
   pm_addr *next=table(m,a);if(!next){pm_release(m->pm,a,1);goto fail;}
   for(unsigned j=0;j<512;j++)next[j]=0;
   slots[n]=e;pages[n++]=a;*e=a|P|W;
  }
  if(!(*e&P)||!(*e&W)||(*e&PS))goto fail;
  t=table(m,*e);if(!t)goto fail;
 }
 pm_addr *e=&t[(v>>12)&511];if(*e)goto fail;
 *e=p|P|flags;m->invalidate(v);return 1;
fail:
 while(n){--n;*slots[n]=0;pm_release(m->pm,pages[n],1);}return 0;
}
int mmu_map(struct mmu *m,pm_addr v,pm_addr p,int writable){
 if(v>=MMU_END)return 0;
 return map_flags(m,v,p,writable?W:0);
}
/* PAT index 3 (PCD/PWT); caller must verify PAT and MTRR effective UC.
 * Reject all identity-mapped addresses to avoid conflicting aliases. */
int mmu_map_device(struct mmu *m,pm_addr v,pm_addr p){
 if(v<MMIO_BASE||p<identity_limit)return 0;
 for(unsigned i=0;i<m->pm->nf;i++)if(p>=m->pm->free[i].base&&p<m->pm->free[i].end)return 0;
 for(unsigned i=0;i<m->pm->nu;i++)if(p>=m->pm->used[i].base&&p<m->pm->used[i].end)return 0;
 return map_flags(m,v,p,W|24ULL);
}
static pm_addr *leaf(struct mmu *m,pm_addr v,pm_addr **parents){
 if(!valid(v))return 0;
 pm_addr *t=table(m,m->root);if(!t)return 0;
 for(int shift=39,i=0;shift>=21;shift-=9,i++){
  pm_addr *e=&t[(v>>shift)&511];if(!(*e&P)||(*e&PS))return 0;
  parents[i]=e;t=table(m,*e);if(!t)return 0;
 }return &t[(v>>12)&511];
}
int mmu_lookup(struct mmu *m,pm_addr v,pm_addr *p,int *w){
 pm_addr *parents[3],*e=leaf(m,v,parents);if(!e||!(*e&P)||!p)return 0;
 *p=*e&MASK;if(w)*w=!!(*e&W);return 1;
}
int mmu_unmap(struct mmu *m,pm_addr v,pm_addr *p){
 pm_addr *parents[3],*e=leaf(m,v,parents);if(!e||!(*e&P)||!p)return 0;
 *p=*e&MASK;*e=0;m->invalidate(v);
 /* Keep empty tables if allocator metadata cannot accept their release. */
 for(int i=2;i>=0;i--){pm_addr a=*parents[i]&MASK;pm_addr *t=table(m,a);
  if(!empty(t))break;
  /* No remote CPU may walk these tables. Flush before reuse. */
  pm_addr old=*parents[i];*parents[i]=0;m->invalidate(v);
  if(!pm_release(m->pm,a,1)){*parents[i]=old;break;}
 }return 1;
}
void *x86_identity_access(pm_addr p){return p<identity_limit?(void*)p:0;}
#if defined(__x86_64__) || defined(_M_X64)
void x86_invalidate_local(pm_addr v){__asm__ volatile("invlpg (%0)"::"r"(v):"memory");}
#elif defined(MMU_HOST_TEST)
/* Host unit tests supply their own invalidate callback; never pretend to invalidate. */
void x86_invalidate_local(pm_addr v){(void)v;__builtin_trap();}
#else
#error "x86 MMU backend requires x86 or explicit host-test mode"
#endif

/* No new alias. Caller must independently prove resource ownership and
 * effective UC (PAT/MTRR), and exclude other aliases. */
int mmu_identity_device(struct mmu *m,pm_addr base,pm_addr size){
 if(!m||!m->pm||!m->access||!base||!size||((base|size)&4095)||base>=identity_limit||size>identity_limit-base)return 0;
 for(unsigned i=0;i<m->pm->nf;i++)if(base<m->pm->free[i].end&&m->pm->free[i].base<base+size)return 0;
 for(unsigned i=0;i<m->pm->nu;i++)if(base<m->pm->used[i].end&&m->pm->used[i].base<base+size)return 0;
 for(pm_addr v=base;v<base+size;v+=4096){
  pm_addr *t=table(m,m->root);if(!t)return 0;
  for(int shift=39;shift>=12;shift-=9){
   pm_addr e=t[(v>>shift)&511];if((e&7)!=3)return 0;
   if(shift==12||((shift==30||shift==21)&&(e&PS))){
    pm_addr mask=(1ULL<<shift)-1;
    if((e&24)!=24||(e&(shift==12?128ULL:4096ULL))||((e&MASK&~mask)|(v&mask))!=v)return 0;
    break;
   }
   if(e&PS)return 0;
   t=table(m,e);if(!t)return 0;
  }
 }
 return 1;
}
