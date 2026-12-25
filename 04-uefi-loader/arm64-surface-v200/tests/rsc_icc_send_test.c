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
  for(unsigned j=0;j<16;j++)if(s->r[(SLOT+0x2c)/4]&(1u<<j))s->r[(SLOT+0x40+24*j)/4]=0x10101;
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
/* Exact BM701 observed history (not an effective floor). */
static void old_history(struct sim *s){
 init(s);
 static const uint32_t a[7]={0x50000,0x50008,0x50004,0x50020,0x50010,0x5002c,0x50068};
 static const uint32_t m[7]={0x10108,0x10008,0x10108,0x10008,0x10108,0x10108,0x10108};
 static const uint32_t d[7]={0x60cae6ac,0x2113d356,0x60cae6ac,0x20a08140,0x60a08140,0x60000001,0x60000008};
 for(unsigned j=0;j<7;j++){
  s->r[(TCS+0x34+24*j)/4]=m[j];s->r[(TCS+0x38+24*j)/4]=a[j];
  s->r[(TCS+0x3c+24*j)/4]=d[j];s->r[(TCS+0x40+24*j)/4]=m[j]&0x100?0x10101:0x101;
 }
}
static unsigned char db[BM_ICC_DB_SIZE];
static const uint32_t addr[]={0x50044,0x50008,0x50004,0x50068,0x50000};
static const uint64_t aux[]={UINT64_C(0x00090040003b8260),UINT64_C(0x0001008000802c80),
 UINT64_C(0x0001008000802c80),UINT64_C(0x000c000000000001),UINT64_C(0x0000002000802c80)};
static void put(unsigned o,unsigned n,uint64_t v){for(unsigned i=0;i<n;i++)db[o+i]=(unsigned char)(v>>(8*i));}
static void db_fixture(void){
 memset(db,0,sizeof db);put(0,4,1);put(4,4,0x0c0330db);
 put(8,2,5);put(12,2,120);put(14,2,5);put(16,2,0x1000);
 for(unsigned i=0;i<BM_ICC_COUNT;i++){
  unsigned e=144+24*i;
  memcpy(db+e,bm_icc_ids[i],strlen(bm_icc_ids[i]));
  put(e+16,4,addr[i]);put(e+20,2,8);put(e+22,2,8*i);
  put(264+8*i,8,aux[i]);
 }
}
static int field(void *ctx,const char *k,uint64_t val){(void)ctx;(void)k;(void)val;return 1;}
int main(void){
 static struct sim s;struct bm_io io={&s,rd,wr,now,32};struct bm_rsc r={0};
 struct bm_icc_snapshot snap;struct bm_icc_floor floor[5]={0};struct bm_icc_command cmd[5];
 db_fixture();assert(bm_icc_decode_snapshot(0,field,db,sizeof db,&snap));
 for(unsigned j=0;j<5;j++){floor[j].addr=addr[j];floor[j].x=50;floor[j].y=100;}
 floor[3].y=16;assert(bm_icc_commands(&snap,1000000,floor,1,cmd));
 init(&s);assert(bm_rsc_icc_vote(&r,&io,&snap,1000000,floor,1,0)==BM_DENIED&&!s.writes);
 /* Fixture retains conflicting prior slot0 commands; no overwrite. */
 s.r[(TCS+0x38)/4]=cmd[0].addr;assert(bm_rsc_icc_vote(&r,&io,&snap,1000000,floor,1,1)==BM_DENIED&&!s.writes);
 s.r[(TCS+0x2c)/4]=0;
 assert(bm_rsc_icc_vote(&r,&io,&snap,1000000,floor,1,1)==BM_OK&&r.used==2);
 for(unsigned j=0;j<5;j++){assert(s.r[(SLOT+0x38+24*j)/4]==cmd[j].addr);assert(s.r[(SLOT+0x3c+24*j)/4]==cmd[j].data);}
 assert(!s.r[(SLOT+0x2c)/4]&&!s.r[(TCS+4)/4]);
 struct bm_arc v[4]={{0x30000,8,8},{0x300a0,9,9},{0x30090,8,8},{0x300e0,3,3}};
 assert(bm_rsc_vote(&r,&io,v,1,1)==BM_OK&&r.used==3);
 unsigned n=s.writes;assert(bm_rsc_icc_vote(&r,&io,&snap,1000000,floor,1,1)==BM_DENIED&&s.writes==n);
 init(&s);s.r[(TCS+0x2c)/4]=0;r=(struct bm_rsc){0};s.no_ack=1;
 assert(bm_rsc_icc_vote(&r,&io,&snap,1000000,floor,1,1)==BM_TIMEOUT&&r.quarantined);
 n=s.writes;assert(bm_rsc_vote(&r,&io,v,1,1)==BM_QUARANTINED&&s.writes==n);
 init(&s);s.r[(TCS+0x2c)/4]=0;r=(struct bm_rsc){0};
 snap.db_hash=UINT64_C(0xFEC4039939690EAF);
 struct bm_icc_snapshot bad=snap;bad.resources[0].vcd++;
 assert(bm_rsc_icc_boot_vote(&r,&io,&bad)==BM_DENIED&&!s.writes);
 assert(bm_icc_boot_commands(&snap,cmd));
 assert(bm_rsc_icc_boot_vote(&r,&io,&snap)==BM_OK);
 for(unsigned j=0;j<5;j++){assert(s.r[(SLOT+0x38+24*j)/4]==cmd[j].addr);assert(s.r[(SLOT+0x3c+24*j)/4]==cmd[j].data);}
 assert(bm_rsc_arc_boot_vote(&r,&io,v)==BM_OK&&r.used==3);
 old_history(&s);r=(struct bm_rsc){0};
 uint32_t prior[672/4];memcpy(prior,s.r+TCS/4,sizeof prior);
 assert(bm_rsc_icc_vote(&r,&io,&snap,1000000,floor,1,1)==BM_DENIED&&!s.writes);
 assert(bm_rsc_icc_boot_vote(&r,&io,&snap)==BM_OK);
 /* IRQ control at group offset 0 is restored; slot0 records unchanged. */
 assert(!memcmp(prior,s.r+TCS/4,sizeof prior));
 old_history(&s);r=(struct bm_rsc){0};s.r[(TCS+0x40)/4]=0x101;
 assert(bm_rsc_icc_boot_vote(&r,&io,&snap)==BM_DENIED&&!s.writes);
 old_history(&s);r=(struct bm_rsc){0};s.r[(TCS+0x28)/4]=0;
 assert(bm_rsc_icc_boot_vote(&r,&io,&snap)!=BM_OK&&!s.writes);
 old_history(&s);r=(struct bm_rsc){0};s.r[(TCS+4)/4]=1;
 assert(bm_rsc_icc_boot_vote(&r,&io,&snap)!=BM_OK&&!s.writes);
 puts("PASS native-only completed BM701 slot0 history left untouched, incomplete/busy/pending refused");
 puts("PASS explicit native startup request path, not inherited baseline or physical vote");
 puts("PASS measured BCM commands sent via same slot before ARC; conflict/baseline denial, ACK, no retry (register fixture only)");
}
