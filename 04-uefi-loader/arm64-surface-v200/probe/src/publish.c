#include "publish.h"
/* Software-walk the exact active identity mapping, including block offsets.
 * Require EL1-only, AF, PXN, UXN, normal WB for source and NC for destination.
 * Do not infer device ownership from these page attributes. */
static int pages(const struct ak_mmu *m,uint64_t a,uint64_t n,uint64_t mair,int wr){
 if(!n||(a|n)&4095||a>=m->limit||n>m->limit-a)return 0;
 for(uint64_t i=0;i<n;i+=4096){
  uint64_t va=a+i,p=ak_lookup(m,va);
  uint64_t mask=(p&3)==1?UINT64_C(0x0000ffffffe00000):AK_ADDR_MASK;
  if(!(p&1)||(p&mask)!=(va&mask)||!(p&(1ULL<<10))||
     (p&(1ULL<<6))||!(p&(1ULL<<53))||!(p&(1ULL<<54))||
     !!(p&(1ULL<<7))==wr||((mair>>(8*((p>>2)&7)))&255)!=(wr?0x44:0xff)||
     ((p>>8)&3)==1)return 0;
 }
 return 1;
}
int bm_publish_plan(const struct bm_publish_ctx *c,uint64_t src,uint64_t dst,uint64_t n,
                    uint64_t ttbr,uint64_t mair,unsigned *bit){
 if(!c||!bit||!c->h||!c->state||!c->gates||c->failed||
    bm_boot_missing(*c->gates)||c->h->magic!=BM_MAGIC||
    (ttbr&AK_ADDR_MASK)!=c->h->mmu.base||
    (c->h->oldroot&AK_ADDR_MASK)==c->h->mmu.base||
    c->state->boot.failed||c->state->boot.done||
    c->state->fw!=&c->h->firmware||!bm_fw_valid(c->state->fw))return BM_DENIED;
 const struct bm_firmware *f=c->state->fw;unsigned b;
 /* next advances only after the corresponding PAS init/mem_setup completed.
  * Physical PAS ownership remains an independently required gate. */
 if(c->state->boot.next==BM_BOOT_DTB_STAGE&&dst==BM_FW_DTB_DEST&&
    src==f->owned_base+BM_FW_DTB_OFF&&n==f->dtb.span)b=1;
 else if(c->state->boot.next==BM_BOOT_IMAGE_STAGE&&dst==BM_FW_CDSP_DEST&&
    src==f->owned_base&&n==f->cdsp.span)b=2;
 else return BM_DENIED;
 /* DTB must have been transferred first; no duplicate or retry. */
 if((b==1&&c->attempted)||(b==2&&c->attempted!=1))return BM_DENIED;
 if(!pages(&c->h->mmu,src,n,mair,0)||!pages(&c->h->mmu,dst,n,mair,1))return BM_DENIED;
 *bit=b;return BM_OK;
}
#ifndef BM_PUBLISH_HOST_TEST
#define REG(x) ({uint64_t r;__asm__ volatile("mrs %0, " #x:"=r"(r));r;})
int bm_kernel_publish(void *opaque,uint64_t src,uint64_t dst,uint64_t n){
 struct bm_publish_ctx *c=opaque;unsigned bit=0;
 if(!c||!c->state||!c->state->backend||
    c->state->backend->ctx!=c||c->state->backend->publish!=bm_kernel_publish||
    REG(CurrentEL)!=4||!bm_guard_ready())return BM_DENIED;
 int r=bm_publish_plan(c,src,dst,n,REG(ttbr0_el1),REG(mair_el1),&bit);
 if(r)return r;
 c->attempted|=bit;
 /* Page-sized guarded transfers keep interrupt masking bounded. The target
  * must be ordinary noncacheable RAM, not MMIO. A synchronous fault or
  * mismatch quarantines the context permanently, no blind retry/rollback.
  * A non-returning hardware bus access remains unrecoverable. */
 unsigned char check[4096];
 for(uint64_t i=0;i<n;i+=sizeof check){
  if(bm_copy_guard((void *)(uintptr_t)(dst+i),(const void *)(uintptr_t)(src+i),
                   sizeof check,&c->fault))goto io_fail;
  __asm__ volatile("dsb sy":::"memory");
  if(bm_copy_guard(check,(const void *)(uintptr_t)(dst+i),sizeof check,&c->fault))goto io_fail;
  const unsigned char *from=(const void *)(uintptr_t)(src+i);
  for(unsigned j=0;j<sizeof check;j++)if(check[j]!=from[j]){c->failed=1;return BM_DRIFT;}
 }
 __asm__ volatile("dsb sy":::"memory");return BM_OK;
 io_fail:c->failed=1;return BM_IO;
}
#endif
