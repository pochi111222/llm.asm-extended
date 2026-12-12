#ifndef MODEL_MEMORY_H
#define MODEL_MEMORY_H
/* Firmware model placement: contiguous, page aligned, in the existing
 * high-RAM identity mapping. Never infer RAM from an address alone. */
#define MODEL_HIGH 0x100000000ULL
#include "identity_plan.h"
#define MODEL_LIMIT ID_CAP
#define MODEL_MAX_BYTES 0x300000000ULL
struct model_memory_plan { unsigned long long address, pages, largest, total; };
static inline unsigned long long model_map_u64(const unsigned char *d){
 unsigned long long x=0;for(unsigned i=0;i<8;i++)x|=(unsigned long long)d[i]<<(8*i);return x;
}
static inline unsigned model_map_type(const unsigned char *d){
 return (unsigned)d[0]|((unsigned)d[1]<<8)|((unsigned)d[2]<<16)|((unsigned)d[3]<<24);
}
static inline int model_memory_plan_bounded(const void *map, unsigned long long bytes,
 unsigned long long stride, unsigned long long model_bytes, unsigned long long limit, struct model_memory_plan *out){
 if(!id_limit_valid(limit)||!out||!map||((__UINTPTR_TYPE__)map&7)||stride<40||(stride&7)||!bytes||bytes>262144||bytes%stride||model_bytes<128||model_bytes>MODEL_MAX_BYTES)return 0;
 struct model_memory_plan p={0};p.pages=(model_bytes+4095)/4096;
 unsigned long long need=p.pages*4096;
 for(unsigned long long i=0;i<bytes;i+=stride){
  const unsigned char *d=(const unsigned char*)map+i;
  unsigned long long a=model_map_u64(d+8),n=model_map_u64(d+24);
  if((a&4095)||n>(~0ULL-a)/4096)return 0;
  if(model_map_type(d)!=7||!n)continue;
  unsigned long long b=a+n*4096;
  if(a<MODEL_HIGH)a=MODEL_HIGH;
  if(b>limit)b=limit;
  if(a>=b)continue;
  /* Reject conventional extents overlapping any other descriptor in the candidate range. */
  for(unsigned long long j=0;j<bytes;j+=stride){
   if(j==i)continue;
   const unsigned char *e=(const unsigned char*)map+j;
   unsigned long long c=model_map_u64(e+8),np=model_map_u64(e+24);
   if((c&4095)||np>(~0ULL-c)/4096)return 0;
   unsigned long long z=c+np*4096;
   if(c< b&&a<z&&c<z)return 0;
  }
  p.total+=b-a;
  if(b-a>p.largest)p.largest=b-a;
  /* Preserve prior first-fit selection, independent of diagnostic largest. */
  if(!p.address&&b-a>=need)p.address=a;
 }
 *out=p;return 1;
}
static inline int model_memory_plan(const void *map,unsigned long long bytes,unsigned long long stride,unsigned long long model_bytes,struct model_memory_plan *out){
 return model_memory_plan_bounded(map,bytes,stride,model_bytes,MODEL_LIMIT,out);
}
#endif
