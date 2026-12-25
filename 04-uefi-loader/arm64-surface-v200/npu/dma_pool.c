#include "dma_pool.h"
#include "admission.h"
#define LIMIT (UINT64_C(1)<<40)
#define FLAGS (UINT64_C(1)|(UINT64_C(1)<<6)|(UINT64_C(3)<<8)|(UINT64_C(1)<<10)|(UINT64_C(1)<<11)|(UINT64_C(3)<<53))
static int fields(const struct bm_dma_pool *p){
 return p&&p->cache<=BM_POOL_NC&&p->pd_exec<=1&&(!p->pd_exec||p->cache==BM_POOL_NC)&&p->prepared==1&&p->bytes==BM_POOL_BYTES&&p->iova==BM_POOL_IOVA&&
  p->root_pa&&p->data_pa&&!(p->root_pa&4095)&&!(p->data_pa&(BM_POOL_BLOCK-1))&&
  p->root_pa<=LIMIT-BM_POOL_TABLES&&p->data_pa<=LIMIT-BM_POOL_BYTES&&
  !(p->root_pa<p->data_pa+BM_POOL_BYTES&&p->data_pa<p->root_pa+BM_POOL_TABLES)&&
  bm_npu_alloc_disjoint(p->root_pa,2)&&bm_npu_alloc_disjoint(p->data_pa,BM_POOL_BYTES/4096)&&
  p->bus==((UINT64_C(1)<<32)|p->iova);
}
static uint64_t entry(const struct bm_dma_pool *p,unsigned level,unsigned idx){
 if(!level)return idx==(p->iova>>30)?(p->root_pa+4096)|3:0;
 unsigned first=(p->iova>>21)&511;
 if(idx<first||idx-first>=BM_POOL_BYTES/BM_POOL_BLOCK)return 0;
 uint64_t flags=p->cache==BM_POOL_NC?((FLAGS&~(UINT64_C(3)<<8))|(UINT64_C(2)<<8)|(UINT64_C(1)<<2)):FLAGS;
 /* Only the dedicated PD heap (8..16 MiB) and growth (80..96 MiB) can contain remote executable code. */
 if(p->pd_exec&&((idx-first>=4&&idx-first<8)||(idx-first>=40&&idx-first<48)))flags&=~(UINT64_C(3)<<53);
 return (p->data_pa+(uint64_t)(idx-first)*BM_POOL_BLOCK)|flags;
}
int bm_pool_valid(const void *v,size_t n,const struct bm_dma_pool *p){
 if(!v||((uintptr_t)v&4095)||n!=BM_POOL_TABLES||!fields(p))return 0;
 const uint64_t *t=v;
 for(unsigned i=0;i<1024;i++)if(t[i]!=entry(p,i/512,i%512))return 0;
 return 1;
}
static int prepare(void *v,size_t n,uint64_t table,uint64_t data,
 const struct bm_smmu_geometry *g,struct bm_dma_pool *out,unsigned cache,unsigned pd_exec){
 if(!v||!out||!g||g->ias<32||g->oas!=40||!g->banks||!g->groups||n!=BM_POOL_TABLES||
  ((uintptr_t)v&4095)||(uintptr_t)v>UINTPTR_MAX-n||(uintptr_t)out>UINTPTR_MAX-sizeof *out||
  ((uintptr_t)out<(uintptr_t)v+n&&(uintptr_t)v<(uintptr_t)out+sizeof *out))return 0;
 struct bm_dma_pool q={table,data,(UINT64_C(1)<<32)|BM_POOL_IOVA,BM_POOL_BYTES,BM_POOL_IOVA,1,cache,pd_exec};
 if(!fields(&q))return 0;
 uint64_t *t=v;for(unsigned i=0;i<1024;i++)t[i]=entry(&q,i/512,i%512);
 if(!bm_pool_valid(v,n,&q))return 0;
 *out=q;return 1;
}
int bm_pool_prepare(void *v,size_t n,uint64_t t,uint64_t d,const struct bm_smmu_geometry *g,struct bm_dma_pool *out){
 return prepare(v,n,t,d,g,out,BM_POOL_WB,0);
}
int bm_pool_prepare_nc(void *v,size_t n,uint64_t t,uint64_t d,const struct bm_smmu_geometry *g,struct bm_dma_pool *out){
 return prepare(v,n,t,d,g,out,BM_POOL_NC,0);
}
int bm_pool_prepare_nc_pd_exec(void *v,size_t n,uint64_t t,uint64_t d,const struct bm_smmu_geometry *g,struct bm_dma_pool *out){
 return prepare(v,n,t,d,g,out,BM_POOL_NC,1);
}
int bm_pool_slice(const struct bm_dma_pool *p,enum bm_pool_slice id,uint64_t requested,uint64_t *pa,uint64_t *bus){
 if(!fields(p)||!pa||!bus||pa==bus||!requested||(requested&4095))return 0;
 uint64_t off,cap;
 switch(id){
 case BM_POOL_PACKET: off=0;cap=4u*1024u*1024u;break;
 case BM_POOL_LISTENER: off=4u*1024u*1024u;cap=1u*1024u*1024u;break;
 case BM_POOL_LISTENER_DATA: off=5u*1024u*1024u;cap=3u*1024u*1024u;break;
 case BM_POOL_PD: off=8u*1024u*1024u;cap=8u*1024u*1024u;break;
 case BM_POOL_GROW: if(!p->pd_exec)return 0;off=80u*1024u*1024u;cap=BM_POOL_GROW_BYTES;break;
 case BM_POOL_SERVICE: off=16u*1024u*1024u;cap=64u*1024u*1024u;break;
 default:return 0;
 }
 if(requested>cap)return 0;
 *pa=p->data_pa+off;*bus=p->bus+off;return 1;
}
