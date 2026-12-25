#include "native_smmu.h"
#include "rpmh.h"
#include "smem.h"
#include "smem_setup.h"
#define S BM_NATIVE_SMMU_BASE
static int rd(void *ctx,bm_native_read r,uint64_t a,uint32_t *v,struct bm_native_diag *d){
 if(r(ctx,a,v))return 1;
 d->reason=BM_NS_READ;d->address=a;return 0;
}
int bm_native_cr_ok(uint32_t v){
 return bm_cr_native_ok(v);
}
int bm_native_cr_same(uint32_t a,uint32_t b){
 return bm_cr_native_same(a,b);
}
int bm_native_select_report(void *ctx,bm_native_read r,struct bm_native_plan *p,struct bm_native_diag *d){
 if(!r||!p||!d)return 0;
 *d=(struct bm_native_diag){0};*p=(struct bm_native_plan){0};
 struct bm_native_plan q={0};struct bm_smmu_geometry g;
 if(!rd(ctx,r,S+0x20,&d->id0,d)||!rd(ctx,r,S+0x24,&d->id1,d)||
    !rd(ctx,r,S+0x28,&d->id2,d)||!rd(ctx,r,S,&d->cr,d))return 0;
 q.id0=d->id0;q.id1=d->id1;q.id2=d->id2;q.cr=d->cr;
 if(q.id0!=0x4c017e75||q.id1!=0x6000004a||q.id2!=0x5222){d->reason=BM_NS_ID;return 0;}
 if(!bm_native_cr_ok(q.cr)){d->reason=BM_NS_CR;return 0;}
 if(!bm_smmu_geometry(q.id0,q.id1,q.id2,q.cr,&g)||g.reg_shift!=12){d->reason=BM_NS_GEOMETRY;return 0;}
 unsigned char used[256]={0},asid[256]={0};
 unsigned slot=g.groups,bank=g.banks,tag=0;
 for(unsigned j=0;j<g.groups;j++){
  uint32_t m,c;d->index=j;
  if(!rd(ctx,r,S+0x800+4*j,&m,d)||!rd(ctx,r,S+0xc00+4*j,&c,d))return 0;
  if(!(m>>31)){d->free_slots++;if(slot==g.groups)slot=j;continue;}
  d->valid_streams++;
  /* Never replace an existing matching stream (even a fault/bypass route). */
  if(!(((m&0x7fffu)^0xc01u)&~(((m>>16)&0x7fffu)|0x20u))){
   d->reason=BM_NS_TARGET;d->address=S+0x800+4*j;d->value=m;return 0;
  }
  unsigned type=(c>>16)&3u;
  if(type==3||(type==0&&(c&255)>=g.banks)){d->reason=BM_NS_S2CR;d->address=S+0xc00+4*j;d->value=c;return 0;}
  if(type==0)used[c&255]=1;
 }
 if(slot==g.groups){d->reason=BM_NS_SLOT;return 0;}
 for(unsigned j=0;j<g.banks;j++){
  uint64_t cb=S+g.cb_offset+4096ull*j;uint32_t ctrl,fsr;
  d->index=j;
  if(!rd(ctx,r,cb,&ctrl,d))return 0;
  /* SCTLR.M is the translation-enable bit, not the entire register.
   * Referenced or enabled banks are never selected. Track their ASIDs. */
  if(used[j]||(ctrl&1u)){
   uint32_t t0,t1,cid;d->active_banks++;
   if(!rd(ctx,r,cb+0x24,&t0,d)||!rd(ctx,r,cb+0x2c,&t1,d)||!rd(ctx,r,cb+0x34,&cid,d))return 0;
   asid[t0>>24]=1;asid[(t0>>16)&255]=1;asid[t1>>24]=1;asid[(t1>>16)&255]=1;asid[cid&255]=1;
   continue;
  }
  d->disabled_banks++;
  if(j<((q.id1>>16)&255u)||j+1>=g.banks)continue;
  if(!rd(ctx,r,cb+0x58,&fsr,d))return 0;
  if(!bm_smmu_fsr_ok(fsr,1))continue; /* Format is not a fault; never clear prior faults. */
  d->free_banks++;
  if(bank==g.banks){bank=j;q.initial_sctlr=ctrl;}
 }
 /* Stale ASIDs in unreferenced disabled banks are not active translations.
  * Attach invalidates the selected ASID before making its mapping valid. */
 if(bank==g.banks){d->reason=BM_NS_BANK;return 0;}
 for(unsigned j=1;j<256;j++)if(!asid[j]){tag=j;break;}
 if(!tag){d->reason=BM_NS_ASID;return 0;}
 q.grant=(struct bm_smmu_grant){slot,bank,tag};q.cb=S+g.cb_offset+4096ull*bank;q.profile=BM_NATIVE_PROFILE;
 *p=q;d->reason=BM_NS_OK;d->index=bank;d->value=q.initial_sctlr;return 1;
}
int bm_native_select(void *ctx,bm_native_read r,struct bm_native_plan *p){
 struct bm_native_diag d;return bm_native_select_report(ctx,r,p,&d);
}
int bm_native_same(const struct bm_native_plan *a,const struct bm_native_plan *b){
 return a&&b&&a->profile==BM_NATIVE_PROFILE&&a->profile==b->profile&&a->id0==b->id0&&a->id1==b->id1&&
 a->id2==b->id2&&bm_native_cr_same(a->cr,b->cr)&&a->initial_sctlr==b->initial_sctlr&&
 a->grant.slot==b->grant.slot&&a->grant.bank==b->grant.bank&&a->grant.asid==b->grant.asid&&a->cb==b->cb;
}

static int fits(uint64_t a,size_t n,uint64_t b,uint64_t z){return n&&n<=z&&a>=b&&a-b<=z-n;}
int bm_native_access(const struct bm_native_plan *q,uint64_t a,size_t n,int wr){
 if(!q||q->profile!=BM_NATIVE_PROFILE)return 0;
 if(fits(a,n,BM_SMEM_BASE,BM_SMEM_SIZE))return 1; /* platform_hw narrows actual SMEM writes */
 if(n!=4&&n!=8)return 0;
 if(a&(n-1))return 0;
 if(a==BM_SMEM_LOCK&&n==4)return 1;
 if(fits(a,n,RSC_BASE,RSC_SPAN)){
  if(!wr)return 1;
  uint64_t b=RSC_BASE+0xd00+2*672;
  if(n!=4)return 0;
  if(a==RSC_BASE+0xd00||a==RSC_BASE+0xd08||a==b+0x24||a==b+0x2c)return 1;
  for(unsigned j=0;j<5;j++)if(a==b+0x34+24*j||a==b+0x38+24*j||a==b+0x3c+24*j)return 1;
  return 0;
 }
 if(fits(a,n,QMP_BASE,QMP_SPAN)){
  if(!wr)return 1;
  return n==4&&(a==QMP_BASE+0x2c||fits(a,n,QMP_BASE+0x128,68));
 }
 if(fits(a,n,0x00408000,4096)){
  if(!wr)return 1;
  return n==4&&(a==0x00408008||a==0x0040800c||a==0x00408014||a==0x0040801c);
 }
 if(!fits(a,n,S,BM_NATIVE_SMMU_SIZE))return 0;
 if(!wr)return 1;
 if(n==4&&(a==S+0x800+4*q->grant.slot||a==S+0xc00+4*q->grant.slot||
    a==S+0x1000+4*q->grant.bank||a==S+0x1800+4*q->grant.bank))return 1;
 if(!fits(a,n,q->cb,4096))return 0;
 uint64_t off=a-q->cb;
 return n==8?(off==0x20||off==0x28):
  (off==0||off==0x10||off==0x30||off==0x38||off==0x3c||off==0x610||off==0x7f0);
}
