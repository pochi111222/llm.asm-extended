#ifndef IDENTITY_PLAN_H
#define IDENTITY_PLAN_H
/* Bounded 4-level x86 identity map: 2 MiB leaves, one PD per GiB.
 * The cap is an address ceiling, not a request to allocate that much RAM. */
#define ID_GIB 0x40000000ULL
#define ID_MIN (4*ID_GIB)
#define ID_CAP (128*ID_GIB)
#define ID_LEGACY (16*ID_GIB)
static inline unsigned long long id_cpu_cap(unsigned bits){
 if(bits<32||bits>52)return 0;
 unsigned long long n=1ULL<<bits;return n<ID_CAP?n:ID_CAP;
}
static inline int id_limit_valid(unsigned long long n){return n>=ID_MIN&&n<=ID_CAP&&!(n&(ID_GIB-1));}
static inline unsigned id_pages(unsigned long long n){return id_limit_valid(n)?(unsigned)(2+n/ID_GIB):0;}
static inline int id_span(unsigned long long limit,unsigned long long a,unsigned long long n){return n&&a<limit&&n<=limit-a;}
static inline unsigned long long id_u64(const unsigned char *p){unsigned long long v=0;for(unsigned i=0;i<8;i++)v|=(unsigned long long)p[i]<<(8*i);return v;}
/* Only RAM/firmware table types drive size; MMIO/reserved ranges do not.
 * Conventional RAM above the cap is deliberately unmanaged. */
static inline int id_plan(const void *map,unsigned long long bytes,unsigned long long stride,unsigned long long cap,unsigned long long *out){
 if(!out||!map||((__UINTPTR_TYPE__)map&7)||!id_limit_valid(cap)||stride<40||(stride&7)||!bytes||bytes>262144||bytes%stride)return 0;
 unsigned long long end=ID_MIN;
 for(unsigned long long i=0;i<bytes;i+=stride){
  const unsigned char *d=(const unsigned char*)map+i;
  unsigned type=(unsigned)d[0]|((unsigned)d[1]<<8)|((unsigned)d[2]<<16)|((unsigned)d[3]<<24);
  unsigned long long a=id_u64(d+8),n=id_u64(d+24);
  if((a&4095)||n>(~0ULL-a)/4096)return 0;
  if(!n||!((type>=1&&type<=7)||type==9||type==10)||a>=cap)continue;
  unsigned long long b=a+n*4096;if(b>cap)b=cap;if(b>end)end=b;
 }
 *out=(end+ID_GIB-1)&~(ID_GIB-1);return 1;
}
static inline int id_build(volatile unsigned long long *t,unsigned long long base,unsigned long long limit,unsigned pages){
 if(!t||!base||(base&4095)||!id_pages(limit)||pages!=id_pages(limit)||!id_span(ID_MIN,base,(unsigned long long)pages*4096))return 0;
 for(unsigned i=0;i<pages*512;i++)t[i]=0;
 t[0]=(base+4096)|3;
 for(unsigned i=0;i<pages-2;i++){
  t[512+i]=(base+(2ULL+i)*4096)|3;
  for(unsigned j=0;j<512;j++)t[(2+i)*512+j]=((i*512ULL+j)*0x200000ULL)|0x83|((i==3&&j>=496)?24:0);
 }
 return 1;
}
#endif
