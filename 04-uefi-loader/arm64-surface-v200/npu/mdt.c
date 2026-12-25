#include <stdint.h>
#include <stddef.h>
#define MAX 128
struct segment { uint64_t offset, source, files, mem; };
struct plan { uint64_t span, header, hash_offset, hash_size; unsigned count, reloc; struct segment seg[MAX]; };
static uint32_t rd(const unsigned char *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static unsigned r16(const unsigned char *p){return p[0]|(unsigned)p[1]<<8;}
/* Read-only planner for self-contained ELF32 little-endian MDT/MBN. */
int bm_mdt_plan(const unsigned char *f,size_t n,uint64_t base,uint64_t capacity,struct plan *p){
 if(!p)return -1;
 p->count=0; p->span=0; p->reloc=0; p->hash_size=0;
 if(!f||n<52||rd(f)!=0x464c457f||f[4]!=1||f[5]!=1||f[6]!=1||r16(f+40)!=52||r16(f+42)!=32||!base||(base&4095)||!capacity||capacity>UINT64_MAX-base)return -1;
 uint64_t off=rd(f+28); unsigned num=r16(f+44); if(num<2||num>MAX||off<52||off>n||32ull*num>n-off)return -1;
 uint64_t low=UINT64_MAX, high=0; unsigned hashes=0;
 for(unsigned i=0;i<num;i++){
 const unsigned char *h=f+off+32*i; uint32_t type=rd(h),flags=rd(h+24); uint64_t src=rd(h+4),pa=rd(h+12),fs=rd(h+16),ms=rd(h+20);
 if(i==0){if(type==1||fs<off+32ull*num||fs>n)return -2;p->header=fs;}
 if((flags&0x07000000)==0x02000000){if(!i||++hashes!=1||!fs||src>n||fs>n-src||src<p->header)return -2;p->hash_offset=src;p->hash_size=fs;continue;}
 if(type!=1||!ms)continue;
 if(fs>ms||(fs&&(src>n||fs>n-src)))return -3;
 if(pa<low)low=pa;
 if(pa+ms>high)high=pa+ms;
 if(flags&0x08000000)p->reloc=1;
 p->seg[p->count++]=(struct segment){pa,src,fs,ms};
 }
 if(!p->count||hashes!=1)return -4;
 uint64_t origin=p->reloc?low:base;
 if(low<origin||high<origin||high-origin>capacity||high-origin>UINT64_MAX-4095)return -5;
 p->span=(high-origin+4095)&~4095ull;if(p->span>capacity)return -5;
 for(unsigned i=0;i<p->count;i++){
 struct segment *s=&p->seg[i];s->offset-=origin;
 for(unsigned j=0;j<i;j++){struct segment *t=&p->seg[j];if(s->offset<t->offset+t->mem&&t->offset<s->offset+s->mem)return -6;}
 }
 return 0;
}
