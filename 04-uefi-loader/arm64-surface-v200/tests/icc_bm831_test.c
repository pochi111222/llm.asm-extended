#include "icc.h"
#include "rpmh.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
/* Exact five live BCM records from BM831.LOG, stable DB FNV
 * 140ACAE359466C85. Only the selected record fields are reconstructed,
 * not a full physical DB. */
static unsigned char db[BM_ICC_DB_SIZE];
static const uint32_t addr[]={0x50044,0x50008,0x50004,0x50068,0x50000};
static const uint64_t aux[]={UINT64_C(0x00090040003b8260),UINT64_C(0x0001008000802c80),
 UINT64_C(0x0001008000802c80),UINT64_C(0x000c000000000001),UINT64_C(0x0000002000802c80)};
static void put(unsigned o,unsigned n,uint64_t v){for(unsigned i=0;i<n;i++)db[o+i]=(unsigned char)(v>>(8*i));}
static void fixture(void){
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
 struct bm_icc_snapshot s;
 fixture();
 assert(bm_icc_decode_snapshot(0,field,db,sizeof db,&s)&&bm_icc_snapshot_valid(&s));
 assert(s.resources[3].width==0&&s.resources[3].unit==1&&s.resources[3].vcd==12&&s.demand[3].y==8);
 puts("PASS five BM831 real resource records; ACV width zero accepted");
 struct bm_icc_demand y[5];
 assert(bm_icc_peak(s.resources,1000000,y));
 assert(y[0].y==512&&y[1].y==476&&y[2].y==952&&y[3].y==8&&y[4].y==952);
 puts("PASS measured isolated peak arithmetic, ACV enable mask");
 struct bm_icc_floor floor[5]={0};
 struct bm_icc_command out[5]={0};
 for(unsigned i=0;i<5;i++){floor[i].addr=addr[i];floor[i].x=50;floor[i].y=100;}
 floor[3].x=2;floor[3].y=16;floor[2].y=1200;
 assert(!bm_icc_commands(&s,1000000,floor,0,out)&&out[0].addr==0);
 assert(bm_icc_commands(&s,1000000,floor,1,out));
 assert(out[0].addr==addr[4]&&out[0].vcd==0&&out[0].wait&&out[0].data==(0x60000000u|(50u<<14)|952u));
 assert(out[1].addr==addr[1]&&out[1].vcd==1&&!out[1].wait&&out[1].data==(0x20000000u|(50u<<14)|476u));
 assert(out[2].addr==addr[2]&&out[2].vcd==1&&out[2].wait&&out[2].data==(0x60000000u|(50u<<14)|1200u));
 assert(out[3].addr==addr[0]&&out[3].vcd==9&&out[3].wait);
 assert(out[4].addr==addr[3]&&out[4].vcd==12&&out[4].wait&&out[4].data==(0x60000000u|(2u<<14)|24u));
 floor[1].addr=0;assert(!bm_icc_commands(&s,1000000,floor,1,out));
 puts("PASS VCD order and commit boundaries; floors preserved, ACV OR; missing baseline denied");
 struct bm_icc_command other[5];
 s.db_hash=UINT64_C(0x140ACAE359466C85);
 assert(bm_icc_native_profile_valid(&s)&&bm_icc_boot_commands(&s,out));
 s.db_hash=UINT64_C(0xFEC4039939690EAF);
 assert(bm_icc_native_profile_valid(&s)&&bm_icc_boot_commands(&s,other));
 for(unsigned i=0;i<5;i++)assert(out[i].addr==other[i].addr&&out[i].data==other[i].data&&out[i].vcd==other[i].vcd&&out[i].wait==other[i].wait);
 fixture();assert(bm_icc_decode_snapshot(0,field,db,sizeof db,&s));
 uint64_t before=s.db_hash;
 db[sizeof db-1]=1;
 assert(bm_icc_decode_snapshot(0,field,db,sizeof db,&s)&&s.db_hash!=before&&bm_icc_native_profile_valid(&s));
 for(unsigned i=0;i<5;i++)for(unsigned f=0;f<5;f++){
  struct bm_icc_snapshot bad=s;
  struct bm_icc_resource *r=bad.resources+i;
  switch(f){case 0:r->addr+=0x100;break;case 1:r->unit++;break;case 2:r->width++;break;case 3:r->version++;break;case 4:r->vcd++;break;}
  assert(bm_icc_peak(bad.resources,UINT32_MAX,bad.demand));
  assert(bm_icc_snapshot_valid(&bad)&&!bm_icc_native_profile_valid(&bad)&&!bm_icc_boot_commands(&bad,other));
 }
 struct bm_icc_snapshot bad=s;bad.demand[0].y--;
 assert(!bm_icc_native_profile_valid(&bad)&&!bm_icc_boot_commands(&bad,other));
 struct bm_vote arc[4]={{0x30000,8,416},{0x300a0,9,416},{0x30090,8,416},{0x300e0,3,0}};
 assert(bm_arc_native_profile_valid(arc));arc[0].data++;assert(!bm_arc_native_profile_valid(arc));arc[0].data--;arc[0].level--;assert(!bm_arc_native_profile_valid(arc));
 puts("PASS native BCM/ARC profiles, both observed hashes, 25 metadata mutations denied");
 fixture();put(264+4,2,0);assert(!bm_icc_decode_snapshot(0,field,db,sizeof db,&s));
 fixture();put(264+3*8+7,1,1);assert(!bm_icc_decode_snapshot(0,field,db,sizeof db,&s));
 puts("PASS strict non-mask width and reserved-byte rejection retained");
 puts("PHYSICAL_VOTE=NOT_RUN; VERIFIED_BASELINE=UNAVAILABLE");
}
