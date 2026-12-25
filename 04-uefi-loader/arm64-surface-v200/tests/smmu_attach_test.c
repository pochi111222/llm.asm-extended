#include "smmu_attach.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define BASE 0x15000000ULL
static uint32_t r[0x100000/4];
static _Alignas(4096) unsigned char table[16384];
static unsigned grant,writes,limit;static uint64_t time;
static int rd(void *c,uint64_t a,uint32_t *v){(void)c;if(a<BASE||a>=BASE+sizeof r||(a&3))return 0;*v=r[(a-BASE)/4];return 1;}
static int wr(void *c,uint64_t a,uint32_t v){(void)c;if(!grant||++writes==limit)return 0;assert(a>=BASE&&a<BASE+sizeof r);r[(a-BASE)/4]=v;return 1;}
static int wr64(void *c,uint64_t a,uint64_t v){return wr(c,a,(uint32_t)v)&&wr(c,a+4,(uint32_t)(v>>32));}
static int live(void *c,const struct bm_smmu_grant *g){(void)c;return grant&&g->slot==10&&g->bank==20&&g->asid==9;}
static int syncio(void *c){(void)c;return 1;}
static uint64_t now(void *c){(void)c;return ++time;}
static void reset(void){memset(r,0,sizeof r);r[0]=0x2b0406;r[8]=0x4c017e75;r[9]=0x6000004a;r[10]=0x5222;grant=1;writes=limit=0;time=0;}
int main(void){
 struct bm_smmu_geometry geo;struct bm_dma_candidate p;
 struct bm_smmu_io io={{0,rd,wr,now,20},wr64,live,syncio};
 struct bm_smmu_grant g={10,20,9};struct bm_smmu_attach s={0};
 reset();assert(bm_smmu_geometry(r[8],r[9],r[10],r[0],&geo));
 assert(bm_dma_candidate_prepare(table,sizeof table,0x50000000,BM_DMA_IOVA,&geo,&p));
 grant=0;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_DENIED&&!writes);
 grant=1;r[0x800/4]=0x80200c01;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_DENIED&&!writes);
 reset();r[0x800/4]=0x80000001;r[0xc00/4]=20;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_DENIED&&!writes);
 reset();assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_OK&&s.installed&&s.attempted&&writes);
 assert(r[(0x800+40)/4]==0x80200c01&&r[(0xc00+40)/4]==(20u|(2u<<24))&&r[0]==0x2b0406);
 assert(r[(0x80000+20*4096+0x20)/4]==0x50000000);
 unsigned n=writes;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_DENIED&&writes==n);
 reset();s=(struct bm_smmu_attach){0};limit=4;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_IO&&s.failed);
 n=writes;assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_QUARANTINED&&writes==n);
 puts("PASS granted MMU-500 context install, stream-last; deny missing grant/overlap/bank use; failed write quarantined (register fixture only)");
 reset();s=(struct bm_smmu_attach){0};r[(0x80000+20*4096+0x7f4)/4]=1;
 assert(bm_smmu_attach(&s,&io,&g,&p,table)==BM_TIMEOUT&&s.failed&&!s.installed&&!(r[(0x800+40)/4]&0x80000000));
 puts("PASS TLB timeout prevents stream publication");
}
