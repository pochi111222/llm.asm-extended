#include "ipcc_poll.h"
#include <assert.h>
#include <stdio.h>
static uint32_t qmp_len,qmp_bad;
static uint64_t now(void *o){(void)o;return 1;}
static uint32_t cfg,id,last_off,last_value,write_count,fail_at,destructive_reads,ignore_cfg;
static int rd(void *o,uint64_t a,uint32_t *p){(void)o;if(a==BM_IPCC_BASE+8)*p=cfg;else if(a==BM_IPCC_BASE+0x10){*p=id;if(cfg&1){destructive_reads++;id=UINT32_MAX;}}else if(a>=BM_QMP_BASE&&a<BM_QMP_BASE+0x200){
 static const uint32_t pairs[][2]={{0,0x4d41494c},{4,1},{0xc,0xffff},{0x10,0xffff},{0x14,0xffff},{0x18,0xffff},{0x1c,0x68},{0x20,0xc0},{0x24,0xffff},{0x28,0xffff},{0x34,0x2d8},{0x38,0x128},{0x2c,0xffff},{0x30,0xffff}};
 if(a==BM_QMP_BASE+0x128){*p=qmp_len;return 1;}
 for(unsigned j=0;j<sizeof pairs/sizeof pairs[0];j++)if(a==BM_QMP_BASE+pairs[j][0]){*p=pairs[j][1]^(qmp_bad&&j==0);return 1;}
 return 0;
 }else return 0;return 1;}
static int wr(void *o,uint64_t a,uint32_t v){(void)o;last_off=(uint32_t)(a-BM_IPCC_BASE);last_value=v;write_count++;
 if(write_count==fail_at)return 0;
 if(last_off==8){assert(v==0);if(!ignore_cfg)cfg=v;}
 if(last_off==0x1c){assert(id==v);id=UINT32_MAX;}
 return 1;
}
int main(void){
 struct bm_io io={.rd=rd,.wr=wr,.now=now,.budget=10};struct bm_ipcc_poll p={0};uint32_t got=0;
 id=UINT32_MAX;assert(bm_ipcc_prepare(&p,&io,0)==BM_DENIED&&!write_count);
 cfg=1;assert(bm_ipcc_prepare(&p,&io,1)==BM_DENIED&&!write_count);cfg=0;
 id=0x30000;assert(bm_ipcc_prepare(&p,&io,1)==BM_DENIED&&!write_count);
 id=UINT32_MAX;assert(bm_ipcc_prepare(&p,&io,1)==BM_OK&&p.enabled&&write_count==2&&last_off==0x14&&last_value==BM_IPCC_GLINK);
 assert(bm_ipcc_poll_one(&p,&io,1,&got)==BM_OK&&got==UINT32_MAX&&write_count==2);
 id=BM_IPCC_GLINK;assert(bm_ipcc_poll_one(&p,&io,1,&got)==BM_OK&&got==BM_IPCC_GLINK&&last_off==0x1c&&last_value==got);
 id=BM_IPCC_READY;assert(bm_ipcc_poll_one(&p,&io,1,&got)==BM_OK&&got==BM_IPCC_READY&&p.events==2);
 id=0x30000;assert(bm_ipcc_poll_one(&p,&io,1,&got)==BM_DRIFT&&p.failed&&write_count==4);
 p=(struct bm_ipcc_poll){0};id=UINT32_MAX;fail_at=6;assert(bm_ipcc_prepare(&p,&io,1)==BM_IO&&p.failed&&!p.enabled);
 cfg=1;id=UINT32_MAX;write_count=fail_at=0;p=(struct bm_ipcc_poll){0};
 assert(bm_ipcc_native_configure(&p,&io,0)==BM_DENIED&&!write_count&&!destructive_reads);
 assert(bm_ipcc_native_configure(&p,&io,1)==BM_OK&&p.configured&&cfg==0&&write_count==1&&!destructive_reads);
 assert(bm_ipcc_prepare(&p,&io,1)==BM_OK&&write_count==3);
 cfg=1;id=0x30000;write_count=0;p=(struct bm_ipcc_poll){0};
 assert(bm_ipcc_native_configure(&p,&io,1)==BM_DRIFT&&p.failed&&id==0x30000&&write_count==1&&!destructive_reads);
 cfg=1;ignore_cfg=1;write_count=0;p=(struct bm_ipcc_poll){0};
 assert(bm_ipcc_native_configure(&p,&io,1)==BM_IO&&p.failed&&cfg==1&&write_count==1&&!destructive_reads);
 ignore_cfg=0;cfg=3;write_count=0;p=(struct bm_ipcc_poll){0};
 assert(bm_ipcc_native_configure(&p,&io,1)==BM_DENIED&&!write_count&&!destructive_reads);
 cfg=0;id=UINT32_MAX;p=(struct bm_ipcc_poll){0};
 assert(bm_ipcc_native_configure(&p,&io,1)==BM_OK&&p.configured&&!write_count);
 assert(bm_ipcc_prepare(&p,&io,1)==BM_OK&&write_count==2);
 /* BM923 exact observation: ID 0 persists; no destructive ACK. */
 id=0;assert(bm_ipcc_poll_progress(&p,&io,1,&got)==BM_OK&&got==0&&!p.failed&&p.foreign_samples==1&&write_count==2&&id==0);
 id=0x30000;assert(bm_ipcc_poll_progress(&p,&io,1,&got)==BM_OK&&p.foreign_id==id&&p.foreign_samples==2&&write_count==2);
 id=BM_IPCC_READY;assert(bm_ipcc_poll_progress(&p,&io,1,&got)==BM_OK&&p.events==1&&write_count==3);
 cfg=1;assert(bm_ipcc_poll_progress(&p,&io,1,&got)==BM_IO&&p.failed&&!destructive_reads&&write_count==3);
 cfg=0;id=UINT32_MAX;write_count=0;p=(struct bm_ipcc_poll){0};
 assert(!bm_ipcc_native_configure(&p,&io,1)&&!bm_ipcc_prepare(&p,&io,1));
 struct bm_qmp q={0};id=0;
 assert(bm_ipcc_finish_qmp(&p,&io,1,&q)==BM_DENIED&&write_count==2);
 q.opened=q.loaded=1;assert(bm_ipcc_finish_qmp(&p,&io,0,&q)==BM_DENIED&&write_count==2);qmp_len=64;
 assert(bm_ipcc_finish_qmp(&p,&io,1,&q)==BM_DRIFT&&write_count==2);
 qmp_len=0;qmp_bad=1;assert(bm_ipcc_finish_qmp(&p,&io,1,&q)==BM_DRIFT&&write_count==2);
 qmp_bad=0;id=0x30000;assert(!bm_ipcc_finish_qmp(&p,&io,1,&q)&&id==0x30000&&write_count==2);
 id=0;assert(!bm_ipcc_finish_qmp(&p,&io,1,&q)&&p.qmp_acks==1&&p.qmp_last_after==UINT32_MAX&&write_count==3);
 id=0;assert(!bm_ipcc_finish_qmp(&p,&io,1,&q)&&id==0&&write_count==3);
 puts("PASS AOP QMP exact completed exchange only, one selective ACK, foreign unchanged");
 puts("PASS BM923 foreign ID 0 preserved, independent poll allowed only in configured native path; selective ACK unchanged");
 puts("PASS native CONFIG 0/1 normalization, no destructive read, pending event preserved, readback failure/unknown bits denied");
 puts("PASS selective IPCC enable/ack, foreign/stale events and partial write fail closed; fixture only");
}
