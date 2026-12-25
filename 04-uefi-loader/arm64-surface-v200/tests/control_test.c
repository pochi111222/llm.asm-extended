#include "control.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct sim {uint32_t q[256],r[3072];unsigned writes,kicks,fail_at,no_ack,phase,stop_phase;uint64_t time;};
#define TCS 0xd00u
#define SLOT (TCS+2u*672u)
static uint32_t *ptr(struct sim *s,uint64_t a){
 if(a&3)return 0;
 if(a>=BM_QMP_BASE&&a-BM_QMP_BASE<0x400)return &s->q[(a-BM_QMP_BASE)/4];
 if(a>=BM_RSC_BASE&&a-BM_RSC_BASE<0x3000)return &s->r[(a-BM_RSC_BASE)/4];
 return 0;
}
static int rd(void *p,uint64_t a,uint32_t *v){struct sim *s=p;uint32_t *x=ptr(s,a);if(!x)return 0;*v=*x;return 1;}
static int wr(void *p,uint64_t a,uint32_t v){
 struct sim *s=p;
 if(++s->writes==s->fail_at)return 0;
 if(a==BM_IPCC_SEND){
  assert(v==0);s->kicks++;
  if(!s->no_ack){s->q[0x30/4]=s->q[0x2c/4];s->q[0x128/4]=0;}
  return 1;
 }
 uint32_t *x=ptr(s,a);assert(x);
 if(a==BM_RSC_BASE+TCS+8){assert(v==4);s->r[(TCS+4)/4]&=~v;return 1;}
 *x=v;
 if(a==BM_RSC_BASE+SLOT+0x24&&v==0x1010000&&!s->no_ack){
  s->r[(TCS+4)/4]|=4;
  for(unsigned j=0;j<4;j++)s->r[(SLOT+0x40+24*j)/4]=0x10101;
 }
 return 1;
}
static uint64_t now(void *p){return ++((struct sim *)p)->time;}
static void init(struct sim *s){
 memset(s,0,sizeof *s);
 s->q[0]=0x4d41494c;s->q[1]=1;
 for(unsigned j=0xc;j<=0x18;j+=4)s->q[j/4]=0xffff;
 s->q[0x1c/4]=0x68;s->q[0x20/4]=0xc0;s->q[0x24/4]=s->q[0x28/4]=0xffff;
 s->q[0x2c/4]=s->q[0x30/4]=0xffff0000;
 s->q[0x34/4]=0x2d8;s->q[0x38/4]=0x128;
 s->r[0]=0x30000;s->r[3]=0x800c8104;s->r[TCS/4]=1;
 for(unsigned j=0;j<3;j++)s->r[(TCS+672*j+0x28)/4]=1;
 s->r[(TCS+0x24)/4]=0x1010000;s->r[(TCS+0x2c)/4]=127;
 for(unsigned j=0;j<7;j++)s->r[(TCS+0x38+24*j)/4]=0x50000+4*j;
}
static int phase(void *p,enum bm_boot_phase phase){
 struct sim *s=p;assert((unsigned)phase==s->phase++);
 return (unsigned)phase==s->stop_phase?BM_IO:BM_OK;
}
int main(void){
 static struct sim s;struct bm_io i={&s,rd,wr,now,32};
 struct bm_qmp q={0};
 init(&s);assert(bm_qmp_open(&q,&i,0)==BM_DENIED&&!s.writes);
 s.q[0x128/4]=64;assert(bm_qmp_open(&q,&i,1)==BM_DRIFT&&!s.writes);
 init(&s);assert(!bm_qmp_open(&q,&i,1)&&q.opened&&s.kicks==1);
 assert(!bm_qmp_close(&q,&i)&&!q.opened&&s.kicks==2&&s.q[0x30/4]==0xffff0000);
 puts("PASS QMP actual register transaction open/close; busy and unowned rejected");
 init(&s);q=(struct bm_qmp){0};assert(!bm_qmp_open(&q,&i,1));
 assert(bm_qmp_load(&q,&i,0)==BM_DENIED&&s.writes==2);
 assert(!bm_qmp_load(&q,&i,1)&&q.loaded&&s.kicks==2);
 assert(s.q[0x12c/4]==0x616c637b&&s.q[0x128/4]==0&&bm_qmp_close(&q,&i)==BM_DENIED);
 puts("PASS QMP 64-byte payload, length-last doorbell and ack; no blind close after load");
 init(&s);q=(struct bm_qmp){0};s.no_ack=1;
 assert(bm_qmp_open(&q,&i,1)==BM_TIMEOUT&&q.quarantined);
 unsigned n=s.writes;assert(bm_qmp_open(&q,&i,1)==BM_QUARANTINED&&s.writes==n);
 init(&s);q=(struct bm_qmp){0};s.fail_at=2;
 assert(bm_qmp_open(&q,&i,1)==BM_IO&&q.quarantined&&s.writes==2);
 puts("PASS QMP timeout and I/O failure quarantine");
 struct bm_arc v[4]={{0x30000,8,8},{0x300a0,9,9},{0x30090,8,8},{0x300e0,3,3}};
 struct bm_rsc r={0};
 init(&s);assert(bm_rsc_vote(&r,&i,v,0,1)==BM_DENIED&&!s.writes);
 assert(bm_rsc_vote(&r,&i,v,1,0)==BM_DENIED&&!s.writes);
 v[0].floor=9;assert(bm_rsc_vote(&r,&i,v,1,1)==BM_DENIED&&!s.writes);v[0].floor=8;
 s.r[(TCS+0x38)/4]=0x30000;assert(bm_rsc_vote(&r,&i,v,1,1)==BM_DENIED&&!s.writes);
 init(&s);assert(!bm_rsc_vote(&r,&i,v,1,1)&&r.used&&!r.quarantined);
 assert(s.r[TCS/4]==1&&s.r[(TCS+0x24)/4]==0x1010000&&s.r[(TCS+0x2c)/4]==127);
 assert(!s.r[(SLOT+0x2c)/4]&&!s.r[(TCS+4)/4]);
 puts("PASS RSC active-slot2 actual register sequence; slot0/1 and original IRQ preserved");
 init(&s);r=(struct bm_rsc){0};s.no_ack=1;
 assert(bm_rsc_vote(&r,&i,v,1,1)==BM_TIMEOUT&&r.quarantined);
 n=s.writes;assert(bm_rsc_vote(&r,&i,v,1,1)==BM_QUARANTINED&&s.writes==n);
 puts("PASS RSC timeout quarantine no retry");
 struct bm_boot_ops o={&s,phase};struct bm_boot b={0};
 init(&s);s.stop_phase=99;
 for(unsigned k=0;k<11;k++)assert(bm_boot_next(&b,BM_G_ALL&~(1u<<k),&o)==BM_DENIED&&!s.phase);
 for(unsigned k=0;k<BM_BOOT_PHASES;k++)assert(!bm_boot_next(&b,BM_G_ALL,&o));
 assert(b.done&&s.phase==BM_BOOT_PHASES);
 for(unsigned k=0;k<BM_BOOT_PHASES;k++){
  init(&s);s.stop_phase=k;b=(struct bm_boot){0};
  for(unsigned j=0;j<k;j++)assert(!bm_boot_next(&b,BM_G_ALL,&o));
  assert(bm_boot_next(&b,BM_G_ALL,&o)==BM_IO&&b.failed&&s.phase==k+1);
  assert(bm_boot_next(&b,BM_G_ALL,&o)==BM_QUARANTINED&&s.phase==k+1);
 }
 puts("PASS full CDSP activation orchestration with every missing prerequisite/failure tested");
 puts("MOCK REGISTER BACKEND ONLY; PHYSICAL=NOT_RUN; NPU=NOT_RUN");
}
