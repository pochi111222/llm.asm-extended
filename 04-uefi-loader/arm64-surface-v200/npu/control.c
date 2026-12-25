#include "control.h"
#define UP 0x0000ffffu
#define DOWN 0xffff0000u
#define POLLS 200000u
static int valid(const struct bm_io *i){return i&&i->rd&&i->wr&&i->now&&i->budget;}
static int read(const struct bm_io *i,uint64_t a,uint32_t *v){return i->rd(i->ctx,a,v)?BM_OK:BM_IO;}
static int write(const struct bm_io *i,uint64_t a,uint32_t v){return i->wr(i->ctx,a,v)?BM_OK:BM_IO;}
static int expect(const struct bm_io *i,uint64_t a,uint32_t want){
 uint32_t v;if(read(i,a,&v))return BM_IO;return v==want?BM_OK:BM_DRIFT;
}
static int wait(const struct bm_io *i,uint64_t a,uint32_t mask,uint32_t value){
 uint64_t start=i->now(i->ctx);
 for(unsigned n=0;n<POLLS;n++){
  uint32_t v;int r=read(i,a,&v);if(r)return r;
  if((v&mask)==value)return BM_OK;
  uint64_t now=i->now(i->ctx);
  if(now<start||now-start>=i->budget)return BM_TIMEOUT;
 }
 return BM_TIMEOUT;
}
/* This narrow implementation is for the exact geometry already observed on
 * BM691/BM701, existing UP link, remote UP channel, local initially DOWN. */
static int qmp_fixed(const struct bm_io *i){
 static const uint32_t pairs[][2]={{0,0x4d41494c},{4,1},{0xc,UP},{0x10,UP},{0x14,UP},{0x18,UP},
  {0x1c,0x68},{0x20,0xc0},{0x24,UP},{0x28,UP},{0x34,0x2d8},{0x38,0x128}};
 for(unsigned j=0;j<sizeof pairs/sizeof pairs[0];j++){
  int r=expect(i,BM_QMP_BASE+pairs[j][0],pairs[j][1]);if(r)return r;
 }
 return BM_OK;
}
static int qfail(struct bm_qmp *q,int r){q->quarantined=1;return r;}
static int qmp_channel(struct bm_qmp *q,const struct bm_io *i,uint32_t state){
 int r=write(i,BM_QMP_BASE+0x2c,state);
 if(!r)r=expect(i,BM_QMP_BASE+0x2c,state);
 if(!r)r=write(i,BM_IPCC_SEND,0); /* AOP client 0, QMP signal 0 */
 if(!r)r=wait(i,BM_QMP_BASE+0x30,UINT32_MAX,state);
 if(!r)r=qmp_fixed(i);
 if(!r)r=expect(i,BM_QMP_BASE+0x128,0);
 return r?qfail(q,r):BM_OK;
}
int bm_qmp_open(struct bm_qmp *q,const struct bm_io *i,int ownership){
 if(!q||!valid(i)||!ownership)return BM_DENIED;
 if(q->quarantined)return BM_QUARANTINED;
 if(q->opened||q->loaded)return BM_DENIED;
 int r=qmp_fixed(i);if(!r)r=expect(i,BM_QMP_BASE+0x2c,DOWN);
 if(!r)r=expect(i,BM_QMP_BASE+0x30,DOWN);
 if(!r)r=expect(i,BM_QMP_BASE+0x128,0);
 if(r)return r; /* no writes on preflight rejection */
 r=qmp_channel(q,i,UP);if(!r)q->opened=1;return r;
}
int bm_qmp_load(struct bm_qmp *q,const struct bm_io *i,int icc_ready){
 static const unsigned char message[64]="{class: image, res: load_state, name: cdsp, val: on}";
 if(!q||!valid(i)||!icc_ready||!q->opened||q->loaded)return BM_DENIED;
 if(q->quarantined)return BM_QUARANTINED;
 int r=qmp_fixed(i);if(!r)r=expect(i,BM_QMP_BASE+0x2c,UP);
 if(!r)r=expect(i,BM_QMP_BASE+0x30,UP);
 if(!r)r=expect(i,BM_QMP_BASE+0x128,0);
 if(r)return qfail(q,r);
 /* Write all 64 padded bytes, length last, readback, then kick. */
 for(unsigned j=0;j<16;j++){
  unsigned k=4*j;
  uint32_t v=(uint32_t)message[k]|(uint32_t)message[k+1]<<8|(uint32_t)message[k+2]<<16|(uint32_t)message[k+3]<<24;
  r=write(i,BM_QMP_BASE+0x12c+4*j,v);
  if(r)return qfail(q,r);
 }
 r=write(i,BM_QMP_BASE+0x128,64);
 if(!r)r=expect(i,BM_QMP_BASE+0x128,64);
 if(!r)r=write(i,BM_IPCC_SEND,0);
 if(!r)r=wait(i,BM_QMP_BASE+0x128,UINT32_MAX,0);
 if(!r)r=qmp_fixed(i);
 if(r)return qfail(q,r);
 q->loaded=1;return BM_OK;
}
int bm_qmp_completed(const struct bm_qmp *q,const struct bm_io *i){
 if(!q||!valid(i)||!q->opened||!q->loaded||q->quarantined)return BM_DENIED;
 int r=qmp_fixed(i);if(!r)r=expect(i,BM_QMP_BASE+0x2c,UP);
 if(!r)r=expect(i,BM_QMP_BASE+0x30,UP);
 if(!r)r=expect(i,BM_QMP_BASE+0x128,0);
 return r;
}
int bm_qmp_close(struct bm_qmp *q,const struct bm_io *i){
 /* Do not close a link with live load-state vote. Future shutdown requires
  * explicit off/ack and proof DSP halted, not a guessed rollback. */
 if(!q||!valid(i)||!q->opened||q->loaded)return BM_DENIED;
 if(q->quarantined)return BM_QUARANTINED;
 int r=qmp_fixed(i);if(!r)r=expect(i,BM_QMP_BASE+0x2c,UP);
 if(!r)r=expect(i,BM_QMP_BASE+0x30,UP);
 if(!r)r=expect(i,BM_QMP_BASE+0x128,0);
 if(r)return qfail(q,r);
 r=qmp_channel(q,i,DOWN);if(!r)q->opened=0;return r;
}
static int rfail(struct bm_rsc *s,int r){s->quarantined=1;return r;}
/* RSC v3.0, ACTIVE slot 2 only. Four measured ARC targets only, explicit
 * previous vote floors are required from a proven owner (not TCS history).
 * Never touch slot 0/1, sleep/wake slots, or issue a lower vote. */
/* Shared transaction implementation: exact ARC or computed five BCM words.
 * Same granted slot, no arbitrary caller-supplied commands, all request ACKs. */
/* BM701 recorded a completed slot0 firmware transaction, with CMD_ENABLE
 * still set. A native takeover may leave this history untouched if its
 * exact known layout is idle and all issued/response indicators agree.
 * This is not proof of effective power votes or firmware ownership.
 * Non-native operation keeps the original unconditional conflict denial. */
static int retired_slot0(const struct bm_io *i,uint64_t t){
 static const uint32_t addr[7]={0x50000,0x50008,0x50004,0x50020,0x50010,0x5002c,0x50068};
 static const uint32_t msg[7]={0x10108,0x10008,0x10108,0x10008,0x10108,0x10108,0x10108};
 uint32_t data[7];
 for(unsigned pass=0;pass<2;pass++){
  if(expect(i,t+4,0)||expect(i,t+0x24,0x1010000)||expect(i,t+0x28,1)||expect(i,t+0x2c,0x7f))return 0;
  for(unsigned j=0;j<7;j++){
   uint64_t z=t+24*j;uint32_t v;
   if(expect(i,z+0x34,msg[j])||expect(i,z+0x38,addr[j])||
      expect(i,z+0x40,msg[j]&0x100?0x10101:0x101)||read(i,z+0x3c,&v))return 0;
   if(pass){if(v!=data[j])return 0;}else data[j]=v;
  }
  if(expect(i,t+0x24,0x1010000)||expect(i,t+0x28,1)||expect(i,t+0x2c,0x7f)||expect(i,t+4,0))return 0;
 }
 return 1;
}
static int vote(struct bm_rsc *s,const struct bm_io *i,const uint32_t *addr,
                const uint32_t *data,unsigned count,unsigned used,unsigned native){
 if(!s||!valid(i)||!count||count>5)return BM_DENIED;
 if(s->quarantined)return BM_QUARANTINED;
 if(s->used&used)return BM_DENIED;
 uint64_t t=BM_RSC_BASE+0xd00,b=t+2*672;
 uint32_t irq,cfg;
 int r=expect(i,BM_RSC_BASE,0x30000);
 if(!r)r=read(i,BM_RSC_BASE+12,&cfg);
 if(r)return r;
 if(((cfg>>12)&63)!=8||((cfg>>27)&31)!=16)return BM_DRIFT;
 if((r=expect(i,t+4,0))||(r=expect(i,b+0x24,0))||(r=expect(i,b+0x28,1))||
    (r=expect(i,b+0x2c,0))||(r=read(i,t,&irq)))return r;
 if(irq&4)return BM_DENIED;
 /* Recheck all three active slots for conflicting in-flight target words;
  * a foreign non-idle slot is not ours to clear. */
 for(unsigned slot=0;slot<2;slot++){
  uint64_t z=t+672*slot;uint32_t en;
  if((r=expect(i,z+0x28,1))||(r=read(i,z+0x2c,&en)))return r;
  if(en>>16)return BM_DRIFT;
  int conflict=0;
  for(unsigned j=0;j<16;j++)if(en&(1u<<j)){
   uint32_t a;if((r=read(i,z+0x38+j*24,&a)))return r;
   for(unsigned k=0;k<count;k++)if(a==addr[k])conflict=1;
  }
  if(conflict&&!(native&&slot==0&&retired_slot0(i,t)))return BM_DENIED;
 }
 /* Verify the selected slot and both external status words again before
  * publishing. Never clear a foreign TCS or its interrupt. */
 if((r=expect(i,t+4,0))||(r=expect(i,t+0x28,1))||
    (r=expect(i,t+672+0x28,1))||(r=expect(i,b+0x24,0))||
    (r=expect(i,b+0x28,1))||(r=expect(i,b+0x2c,0)))return r;
 /* Hardware changes begin here; on failure do not retry or blindly clear. */
 s->used|=used;
 for(unsigned j=0;j<count;j++){
  if((r=write(i,b+0x34+j*24,0x10108))||(r=write(i,b+0x38+j*24,addr[j]))||
     (r=write(i,b+0x3c+j*24,data[j])))return rfail(s,r);
 }
 if((r=write(i,b+0x2c,(1u<<count)-1))||(r=expect(i,b+0x2c,(1u<<count)-1))||
    (r=write(i,t,irq|4))||(r=expect(i,t,irq|4))||
    (r=write(i,b+0x24,0x10000))||(r=expect(i,b+0x24,0x10000))||
    (r=write(i,b+0x24,0x1010000))||(r=wait(i,t+4,4,4)))return rfail(s,r);
 if((r=expect(i,t+4,4)))return rfail(s,r);
 for(unsigned j=0;j<count;j++)if((r=wait(i,b+0x40+j*24,0x10100,0x10100)))return rfail(s,r);
 if((r=write(i,b+0x24,0x10000))||(r=expect(i,b+0x24,0x10000))||
    (r=write(i,b+0x24,0))||(r=expect(i,b+0x24,0))||
    (r=write(i,b+0x2c,0))||(r=expect(i,b+0x2c,0))||
    (r=write(i,t+8,4))||(r=expect(i,t+4,0))||
    (r=expect(i,t,irq|4))||(r=write(i,t,irq))||(r=expect(i,t,irq)))return rfail(s,r);
 return BM_OK;
}
int bm_rsc_vote(struct bm_rsc *s,const struct bm_io *i,const struct bm_arc v[4],int ownership,int baseline_known){
 static const uint32_t addr[4]={0x30000,0x300a0,0x30090,0x300e0};
 static const uint32_t max[4]={8,9,8,3};
 if(!s||!v||!ownership||!baseline_known)return BM_DENIED;
 for(unsigned j=0;j<4;j++)if(v[j].addr!=addr[j]||v[j].value!=max[j]||v[j].floor>v[j].value)return BM_DENIED;
 return vote(s,i,addr,max,4,1,0);
}
int bm_rsc_icc_vote(struct bm_rsc *s,const struct bm_io *i,const struct bm_icc_snapshot *snap,
                     uint32_t peak,const struct bm_icc_floor floor[BM_ICC_COUNT],int ownership,int baseline_known){
 struct bm_icc_command cmd[BM_ICC_COUNT];
 if(!s||!ownership||!baseline_known||!bm_icc_commands(snap,peak,floor,baseline_known,cmd))return BM_DENIED;
 uint32_t a[BM_ICC_COUNT],d[BM_ICC_COUNT];
 for(unsigned j=0;j<BM_ICC_COUNT;j++){a[j]=cmd[j].addr;d[j]=cmd[j].data;}
 return vote(s,i,a,d,BM_ICC_COUNT,2,0);
}
int bm_rsc_icc_boot_vote(struct bm_rsc *s,const struct bm_io *i,const struct bm_icc_snapshot *snap){
 struct bm_icc_command cmd[BM_ICC_COUNT];
 if(!bm_icc_boot_commands(snap,cmd))return BM_DENIED;
 uint32_t a[BM_ICC_COUNT],d[BM_ICC_COUNT];
 for(unsigned j=0;j<BM_ICC_COUNT;j++){a[j]=cmd[j].addr;d[j]=cmd[j].data;}
 return vote(s,i,a,d,BM_ICC_COUNT,2,1);
}
int bm_rsc_arc_boot_vote(struct bm_rsc *s,const struct bm_io *i,const struct bm_arc v[4]){
 static const uint32_t addr[4]={0x30000,0x300a0,0x30090,0x300e0},max[4]={8,9,8,3};
 if(!v)return BM_DENIED;
 for(unsigned j=0;j<4;j++)if(v[j].addr!=addr[j]||v[j].value!=max[j])return BM_DENIED;
 return vote(s,i,addr,max,4,1,1);
}
uint32_t bm_boot_missing(uint32_t evidence){return BM_G_ALL&~evidence;}
/* Phase adapters provide actual operation completion, not a generic mocked
 * success. Once any stage fails, no later state-changing call is made. */
int bm_boot_next(struct bm_boot *b,uint32_t evidence,const struct bm_boot_ops *ops){
 if(!b||!ops||!ops->phase)return BM_DENIED;
 if(b->failed)return BM_QUARANTINED;
 if(b->done)return BM_OK;
 if(bm_boot_missing(evidence)){if(b->next)b->failed=1;return BM_DENIED;}
 if(b->next>=BM_BOOT_PHASES){b->failed=1;return BM_DENIED;}
 int r=ops->phase(ops->ctx,(enum bm_boot_phase)b->next);
 if(r){b->failed=1;return r;}
 if(++b->next==BM_BOOT_PHASES)b->done=1;
 return BM_OK;
}
