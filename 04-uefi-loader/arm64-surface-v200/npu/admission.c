#include "admission.h"
const struct bm_npu_range bm_npu_ranges[BM_NPU_RANGES]={
 {0x8b900000ULL,0x02000000ULL},{0x8d900000ULL,0x00080000ULL},
 {0xffe00000ULL,0x00200000ULL},{0x81c60000ULL,0x00020000ULL}
};
static uint16_t u16(const unsigned char *p){return (uint16_t)(p[0]|(uint16_t)p[1]<<8);}
static uint32_t u32(const unsigned char *p){return (uint32_t)u16(p)|((uint32_t)u16(p+2)<<16);}
static uint64_t u64(const unsigned char *p){return (uint64_t)u32(p)|((uint64_t)u32(p+4)<<32);}
int bm_npu_alloc_disjoint(uint64_t base,uint64_t pages){
 if(!pages||(base&4095)||pages>(UINT64_MAX-base)/4096)return 0;
 uint64_t end=base+pages*4096;
 for(unsigned i=0;i<BM_NPU_RANGES;i++)
  if(base<bm_npu_ranges[i].base+bm_npu_ranges[i].size&&bm_npu_ranges[i].base<end)return 0;
 return 1;
}
struct interval {uint64_t lo,hi;uint32_t type;};
/* The memory map itself is a caller-owned buffer, not a physical address. */
void bm_npu_map(const void *map,size_t n,size_t stride,uint32_t version,char out[BM_NPU_RANGES]){
 const unsigned char *b=map;
 if(!out)return;
 for(unsigned k=0;k<BM_NPU_RANGES;k++)out[k]='X';
 if(!b||version!=1||stride<40||!n||n%stride||n/stride>16384)return;
 for(size_t i=0;i<n;i+=stride){
  uint64_t a=u64(b+i+8),p=u64(b+i+24);
  if((a&4095)||!p||p>(UINT64_MAX-a)/4096)return;
 }
 for(unsigned k=0;k<BM_NPU_RANGES;k++){
  uint64_t lo=bm_npu_ranges[k].base,hi=lo+bm_npu_ranges[k].size;
  struct interval parts[128];unsigned used=0;int bad=0;
  for(size_t i=0;i<n;i+=stride){
   uint64_t a=u64(b+i+8),e=a+u64(b+i+24)*4096;
   if(a>=hi||e<=lo)continue;
   if(used==128){bad=1;break;}
   struct interval x={a>lo?a:lo,e<hi?e:hi,u32(b+i)};
   unsigned j=used++;
   while(j&&parts[j-1].lo>x.lo){parts[j]=parts[j-1];j--;}
   parts[j]=x;
  }
  if(bad)continue;
  uint64_t cursor=lo;int gap=0,other=0;
  for(unsigned j=0;j<used;j++){
   if(parts[j].lo<cursor){bad=1;break;}
   if(parts[j].lo>cursor)gap=1;
   cursor=parts[j].hi;
   if(parts[j].type!=0)other=1;
  }
  if(!bad)out[k]=(gap||cursor!=hi)?'M':other?'O':'R';
 }
}
/* Command DB v6.18 layout: 144-byte fixed header, 8 resource headers,
 * 24-byte entries. Addresses are data values, not host pointers. */
#define DB_HEADER 144u
#define DB_CAP 131072u
static int fits(size_t p,size_t len,size_t n){return p<=n&&len<=n-p;}
int bm_cmd_lookup(const void *blob,size_t n,const char *id,struct bm_cmd_resource *out){
 const unsigned char *b=blob;unsigned char key[8]={0};unsigned len=0;
 if(!b||!id||!out||n<DB_HEADER||n>DB_CAP||u32(b+4)!=0x0c0330dbu)return -1;
 while(len<8&&id[len]){key[len]=(unsigned char)id[len];len++;}
 if(!len||(len==8&&id[8]))return -1;
 unsigned found=0;struct bm_cmd_resource result={0};
 for(unsigned s=0;s<8;s++){
  const unsigned char *h=b+8+16*s;uint16_t sid=u16(h),cnt=u16(h+6);
  if(!sid)break;
  size_t start=DB_HEADER+u16(h+2),data=DB_HEADER+u16(h+4);
  if(!fits(start,(size_t)cnt*24,n)||!fits(data,0,n))return -1;
  for(unsigned j=0;j<cnt;j++){
   const unsigned char *e=b+start+24*j;
   size_t off=data+u16(e+22),sz=u16(e+20);
   if(!fits(off,sz,n))return -1;
   unsigned same=1;for(unsigned t=0;t<8;t++)if(key[t]!=e[t])same=0;
   if(!same)continue;
   uint32_t addr=u32(e+16);
   if(found++||!addr||sid!=((addr>>16)&7))return -1;
   result=(struct bm_cmd_resource){addr,sid,u16(h+8),(uint16_t)sz,off};
  }
 }
 if(!found)return -2;
 *out=result;return 0;
}
int bm_cmd_levels(const void *blob,size_t n,const struct bm_cmd_resource *r,uint16_t out[16],unsigned *count){
 const unsigned char *b=blob;
 if(!b||!r||!out||!count||r->slave!=3||!r->aux_length||(r->aux_length&1)||r->aux_length>32||!fits(r->aux_offset,r->aux_length,n))return -1;
 unsigned used=0;int padding=0;uint16_t prev=0;
 for(unsigned i=0;i<(unsigned)r->aux_length/2;i++){
  uint16_t v=u16(b+r->aux_offset+2*i);
  if(i&&v==0){padding=1;continue;}
  if(padding||v<prev)return -1;
  out[used++]=v;prev=v;
 }
 if(!used||!prev)return -1;
 *count=used;return 0;
}
