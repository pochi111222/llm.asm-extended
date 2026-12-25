#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "platform_icc.h"
#include "probe.h"
static unsigned char db[BM_ICC_DB_SIZE];
static unsigned reads,drift,guard,fail_copy,fail_log;
static unsigned stable,arc,bcms,drift_seen,fault_seen;
int bm_guard_ready(void){return (int)guard;}
int bm_copy_guard(void *dst,const void *src,size_t n,struct fault *f){
 assert((uintptr_t)src==0x81c60000 && n==sizeof db);
 reads++;
 if(fail_copy){f->esr=0x96000000;return 1;}
 memcpy(dst,db,n);
 if(drift&&reads==2)((unsigned char*)dst)[19]^=1;
 return 0;
}
static void put(unsigned p,unsigned n,uint32_t v){for(unsigned i=0;i<n;i++)db[p+i]=(unsigned char)(v>>(8*i));}
static void fixture(int bcm,int arc_on){
 memset(db,0,sizeof db);put(0,4,1);put(4,4,0x0c0330db);
 unsigned h=8;
 if(arc_on){
  const char *names[]={"cx.lvl","mxc.lvl","nsp.lvl","xo.lvl"};
  const uint32_t addr[]={0x30000,0x300a0,0x30090,0x300e0};
  put(h,2,3);put(h+2,2,0);put(h+4,2,96);put(h+6,2,4);put(h+8,2,0x1000);h+=16;
  for(unsigned i=0;i<4;i++){
   unsigned e=144+24*i,a=240+i*32;
   memcpy(db+e,names[i],strlen(names[i]));put(e+16,4,addr[i]);put(e+20,2,32);put(e+22,2,i*32);
   unsigned count=i==1?10:9;
   for(unsigned j=1;j<count-1;j++)put(a+j*2,2,16*j);
   put(a+(count-1)*2,2,416);
  }
 }
 if(bcm){
  put(h,2,5);put(h+2,2,224);put(h+4,2,344);put(h+6,2,5);put(h+8,2,0x1000);
  for(unsigned i=0;i<5;i++){
   unsigned e=368+i*24,a=488+i*8;
   memcpy(db+e,bm_icc_ids[i],strlen(bm_icc_ids[i]));
   put(e+16,4,0x50000+4*i);put(e+20,2,8);put(e+22,2,8*i);
   put(a,4,1000);put(a+4,2,8);db[a+6]=(unsigned char)i;
  }
 }
 reads=drift=fail_copy=fail_log=0;guard=1;
 stable=arc=bcms=drift_seen=fault_seen=0;
}
static int field(void *ctx,const char *key,uint64_t value){
 (void)ctx;
 if(!strcmp(key,"DB_STABLE_FNV"))stable++;
 if(!strcmp(key,"ARC_PLAN_AVAILABLE"))arc=(unsigned)value;
 if(!strcmp(key,"BCM_AUX_FIRST8_LE"))bcms++;
 if(!strcmp(key,"DB_DRIFT_OFFSET"))drift_seen++;
 if(!strcmp(key,"DB_FAULT_ESR"))fault_seen++;
 return !fail_log;
}
int main(void){
 struct bm_platform_snapshot s;
 fixture(0,1);
 assert(bm_platform_icc_snapshot(1,1,0,field,&s)&&reads==2&&stable==1&&arc==1&&!s.icc_ok&&s.arc_ok);
 assert(s.arc[0].data==8&&s.arc[1].data==9&&s.arc[2].data==8&&s.arc[3].data==3);
 puts("PASS ARC-only snapshot survives missing BCM");
 fixture(1,0);
 assert(bm_platform_icc_snapshot(1,1,0,field,&s)&&reads==2&&s.icc_ok&&!s.arc_ok&&bcms==5);
 puts("PASS BCM-only snapshot survives missing ARC");
 fixture(1,1);assert(bm_platform_icc_snapshot(1,1,0,field,&s)&&s.icc_ok&&s.arc_ok&&reads==2);
 db[488+7]=1;reads=0;
 assert(bm_platform_icc_snapshot(1,1,0,field,&s)&&!s.icc_ok&&s.arc_ok&&reads==2);
 puts("PASS strict BCM rejection does not erase valid ARC");
 fixture(1,1);drift=1;
 assert(!bm_platform_icc_snapshot(1,1,0,field,&s)&&reads==2&&drift_seen&&!s.icc_ok&&!s.arc_ok);
 fixture(1,1);guard=0;
 assert(!bm_platform_icc_snapshot(1,1,0,field,&s)&&!reads);
 fixture(1,1);fail_copy=1;
 assert(!bm_platform_icc_snapshot(1,1,0,field,&s)&&reads==1&&fault_seen);
 fixture(1,1);fail_log=1;
 assert(!bm_platform_icc_snapshot(1,1,0,field,&s)&&!reads);
 puts("PASS guard, drift, copy fault and log failure deny admission");
}
