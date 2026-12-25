#include "smem_setup.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char mem[BM_SMEM_SIZE];
static unsigned owner,held,writes,fail,kicks;
static void put(uint32_t a,unsigned n,uint32_t v){for(unsigned j=0;j<n;j++)mem[a+j]=(unsigned char)(v>>(8*j));}
static int rd(uint32_t a,void *p,size_t n){if(a>sizeof mem||n>sizeof mem-a)return 0;memcpy(p,mem+a,n);return 1;}
static int wr(void *o,uint32_t a,const void *p,size_t n){(void)o;assert(held&&owner&&a>=0x1000&&a+n<=0x21000);if(++writes==fail)return 0;memcpy(mem+a,p,n);return 1;}
static int lock(void *o){(void)o;if(held)return 0;held=1;return 1;}
static int unlock(void *o){(void)o;assert(held);held=0;return 1;}
static int live(void *o){(void)o;return owner;}
static int syncio(void *o){(void)o;assert(held);return 1;}
static int kick(void *o){(void)o;assert(!held);kicks++;return 1;}
static int quiet(const char *n,uint64_t v){(void)n;(void)v;return 1;}
static void fixture(void){
 memset(mem,0,sizeof mem);owner=1;held=writes=fail=kicks=0;
 put(92,4,12u<<16);put(192,4,1);uint32_t t=BM_SMEM_SIZE-4096;
 memcpy(mem+t,"$TOC",4);put(t+4,4,1);put(t+8,4,1);
 put(t+32,4,0x1000);put(t+36,4,0x20000);put(t+46,2,5);put(t+48,4,64);
 memcpy(mem+0x1000,"$PRT",4);put(0x1006,2,5);put(0x1008,4,0x20000);
 put(0x100c,4,32);put(0x1010,4,0x20000);
}
/* BM701/BM906 shape: descriptor then TX FIFO only. Synthetic contents,
 * same allocated sizes and free span; poison unused FIFO to prove no reset. */
static void preallocated(void){
 fixture();
 uint32_t a=0x1020;put(a,2,0xa5a5);put(a+2,2,478);put(a+4,4,32);
 a+=48;put(a,2,0xa5a5);put(a+2,2,479);put(a+4,4,16384);
 memset(mem+a+16,0xab,16384);put(0x100c,4,0x4060);
}
int main(void){
 struct bm_smem_setup_io i={0,rd,wr,lock,unlock,live,syncio,kick,0};
 struct bm_smem_setup s={0};struct bm_smem_layout l;uint32_t state;
 fixture();owner=0;assert(bm_smem_setup_local(&s,&i)==BM_DENIED&&!writes);
 owner=1;assert(bm_smem_setup_local(&s,&i)==BM_OK&&s.done&&kicks==1&&!held);
 assert(bm_smem_scan(rd,quiet,&l)==1&&l.item[0].size==340&&l.item[2].size==32&&l.item[3].size==16384&&!l.item[4].size);
 assert(bm_smp2p(mem+l.item[0].offset,340,0,5,&state)&&state==0);
 s=(struct bm_smem_setup){0};unsigned n=writes;
 assert(bm_smem_setup_local(&s,&i)==BM_DENIED&&n==writes);
 fixture();s=(struct bm_smem_setup){0};put(0x1010,4,128);
 assert(bm_smem_setup_local(&s,&i)==BM_DENIED&&!writes);
 fixture();s=(struct bm_smem_setup){0};fail=5;
 assert(bm_smem_setup_local(&s,&i)==BM_IO&&s.failed&&!held&&!kicks);
 assert(bm_smem_setup_local(&s,&i)==BM_QUARANTINED&&writes==5);
 assert(bm_smem_scan(rd,quiet,&l)==1&&!l.item[0].size);
 preallocated();s=(struct bm_smem_setup){0};
 assert(bm_smem_setup_local(&s,&i)==BM_DENIED&&!writes);
 i.reuse_glink=1;
 static unsigned char before[0x4040];
 memcpy(before,mem+0x1020,sizeof before);
 assert(bm_smem_scan(rd,quiet,&l)==1);
 uint32_t desc=l.item[2].offset,tx=l.item[3].offset;
 assert(bm_smem_setup_local(&s,&i)==BM_OK&&s.done&&kicks==1);
 assert(bm_smem_scan(rd,quiet,&l)==1&&l.uncached==0x4060+360&&l.item[0].size==340&&
        l.item[2].offset==desc&&l.item[3].offset==tx&&!l.item[4].size);
 assert(!memcmp(before,mem+0x1020,sizeof before));
 for(unsigned j=0;j<4;j++){preallocated();s=(struct bm_smem_setup){0};put(desc+4*j,4,8);
  assert(bm_smem_setup_local(&s,&i)==BM_DENIED&&!writes&&!kicks);}
 preallocated();s=(struct bm_smem_setup){0};put(0x1050+2,2,480);
 assert(bm_smem_setup_local(&s,&i)==BM_DENIED&&!writes);
 preallocated();s=(struct bm_smem_setup){0};put(0x1010,4,0x4060+352);
 assert(bm_smem_setup_local(&s,&i)==BM_DENIED&&!writes);
 puts("PASS existing idle GLINK reuse: only 360 new bytes, old buffers untouched, busy/peer/space denial");
 puts("PASS SMEM locked APSS-item publication, SMP2P master setup, preserve existing owner, insufficient-space/partial-write denial (memory fixture)");
}
