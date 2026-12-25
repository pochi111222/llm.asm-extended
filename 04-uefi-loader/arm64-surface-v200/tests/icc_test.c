#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "icc.h"
static unsigned char db[BM_ICC_DB_SIZE],a[BM_ICC_DB_SIZE],b[BM_ICC_DB_SIZE];
static unsigned reads,fields,drift,fail_log;
static void put(unsigned p,unsigned n,uint32_t v){for(unsigned i=0;i<n;i++)db[p+i]=(unsigned char)(v>>(8*i));}
static void fixture(void){
 memset(db,0,sizeof db);put(0,4,1);put(4,4,0x0c0330db);
 put(8,2,5);put(12,2,120);put(14,2,5);put(16,2,0x1000);
 for(unsigned i=0;i<5;i++){
  unsigned e=144+24*i,aux=264+8*i;
  memcpy(db+e,bm_icc_ids[i],strlen(bm_icc_ids[i]));
  put(e+16,4,0x50000+4*i);put(e+20,2,8);put(e+22,2,8*i);
  put(aux,4,1000);put(aux+4,2,8);db[aux+6]=(unsigned char)i;
 }
}
static int rd(void *ctx,size_t o,void *dst,size_t n){
 (void)ctx;assert(o==0&&n==sizeof db);memcpy(dst,db,n);if(++reads==2&&drift)((unsigned char *)dst)[0]^=1;return 1;
}
static int field(void *ctx,const char *key,uint64_t v){(void)ctx;(void)key;(void)v;fields++;return !fail_log;}
int main(void){
 struct bm_icc_resource r[5];struct bm_icc_demand v[5];
 fixture();assert(bm_icc_metadata(db,sizeof db,r));
 assert(r[4].addr==0x50010&&r[4].vcd==4);
 assert(bm_icc_peak(r,1000,v));
 assert(v[0].x==0&&v[0].y==250&&v[1].y==250&&v[2].y==500&&v[3].y==8&&v[4].y==2000);
 assert(bm_icc_peak(r,UINT32_MAX,v));assert(v[0].y==0x3fff&&v[3].y==8);
 assert(!bm_icc_peak(r,0,v));
 puts("PASS isolated CDSP demand arithmetic, ACV mask, saturation, no release");
 put(264,4,0);assert(!bm_icc_metadata(db,sizeof db,r));fixture();
 put(144+24+16,4,0x50000);assert(!bm_icc_metadata(db,sizeof db,r));fixture();
 put(144+20,2,7);assert(!bm_icc_metadata(db,sizeof db,r));fixture();
 puts("PASS metadata bounds, zero unit and duplicated address rejection");
 assert(!bm_icc_capture(0,rd,field,0,a,b)&&!reads);
 assert(!bm_icc_capture(0,rd,field,1,a,a)&&!reads);
 drift=1;assert(!bm_icc_capture(0,rd,field,1,a,b)&&reads==2&&!fields);
 drift=0;reads=0;assert(bm_icc_capture(0,rd,field,1,a,b)&&reads==2&&fields==32);
 fail_log=1;assert(!bm_icc_capture(0,rd,field,1,a,b));
 puts("PASS reserved admission, independent snapshots, drift and logging stop");
 puts("PHYSICAL=NOT_RUN; EFFECTIVE_VOTE=UNAVAILABLE; NPU=NOT_RUN");
}
