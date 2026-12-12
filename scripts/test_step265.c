#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/workspace_plan.h"
int main(void){
 const unsigned shapes[][6]={{640,2048,18,4,1,262144},{1152,6912,26,4,1,262144},{2560,10240,34,8,4,262208}};
 for(unsigned i=0;i<3;i++){
  const unsigned *s=shapes[i];
  for(unsigned c=512;c<=2048;c+=16){
   struct workspace_plan p;assert(ws_gemma(s[0],s[1],s[2],s[3],s[4],s[5],c,&p));
   assert(p.kv_bytes==(ws_u64)s[2]*c*s[4]*1024&&p.score_bytes==(ws_u64)s[3]*c*4);
   assert(p.total%64==0);
   for(unsigned j=0;j<13;j++){assert(p.offsets[j]%64==0&&p.offsets[j]>=64&&p.offsets[j]+p.sizes[j]+64<=p.total);if(j)assert(p.offsets[j]>=p.offsets[j-1]+p.sizes[j-1]+128);}
   for(unsigned h=0;h<s[3];h++)assert((ws_u64)(h+1)*c*4<=p.sizes[11]);
   ws_u64 rounded=(p.total+4095)&~4095ULL;assert(ws_fits(rounded,p.total,0)&&!ws_fits(rounded-1,p.total,0));
   if(c==512||c==1024||c==2048)printf("PASS profile=%u context=%u arena=%llu KV=%llu scores=%llu\n",i,c,p.total,p.kv_bytes*2,p.score_bytes);
  }
 }
 struct workspace_plan p={.total=123};assert(!ws_gemma(640,2048,18,4,1,262144,513,&p)&&p.total==123);
 assert(!ws_gemma(640,2048,18,32,1,262144,2048,&p));assert(!ws_gemma(~0U,2048,18,4,1,262144,2048,&p));
 assert(!ws_fits(~0ULL,~0ULL,1)&&!ws_fits(4096,1,1)&&ws_fits(8192,1,1));
 assert(ws_qwen(2048)==471272192ULL&&ws_qwen(512)==471272192ULL-1536ULL*229440ULL&&!ws_qwen(2049));
 puts("PASS invalid profile/context, page rounding, insufficient budget, overflow, Qwen unchanged layout");return 0;
}
