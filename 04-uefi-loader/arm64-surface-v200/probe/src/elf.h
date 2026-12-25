#ifndef BM_ARM_ELF_H
#define BM_ARM_ELF_H
#include <stdint.h>
#define AK_PAGE 4096ULL
#define AK_MAX_SEG 8
#define AK_MAX_IMAGE (16ULL*1024*1024)
struct ak_seg {uint64_t offset,va,filesz,memsz,pages;unsigned flags;};
struct ak_elf {uint64_t entry,span;unsigned count;struct ak_seg seg[AK_MAX_SEG];};
static inline uint64_t ak_rd(const unsigned char *p,unsigned n){
 uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;
}
/* Trusted build-embedded ELF, still check every range before copying.
 * ET_EXEC linked at relative VA 0x1000+, PIE code, no GOT or runtime relocations.
 * Segments have disjoint whole pages; no W+X. */
static inline int ak_elf_parse(const void *data,uint64_t n,struct ak_elf *o){
 if(!data||!o||n<64)return 0;
 const unsigned char *b=data;
 if(ak_rd(b,4)!=0x464c457f||b[4]!=2||b[5]!=1||b[6]!=1||
    ak_rd(b+16,2)!=2||ak_rd(b+18,2)!=183||ak_rd(b+20,4)!=1||
    ak_rd(b+52,2)!=64||ak_rd(b+54,2)!=56)return 0;
 uint64_t ph=ak_rd(b+32,8),num=ak_rd(b+56,2),entry=ak_rd(b+24,8);
 if(ph<64||ph>n||!num||num>16||num>(n-ph)/56)return 0;
 o->count=0;o->span=0;o->entry=entry;
 int exec=0;
 for(uint64_t i=0;i<num;i++){
  const unsigned char *p=b+ph+i*56;
  unsigned type=(unsigned)ak_rd(p,4),flag=(unsigned)ak_rd(p+4,4);
  if(type==0x6474e551){if(flag&1)return 0;continue;} /* nonexec GNU_STACK */
  if(type!=1||o->count==AK_MAX_SEG||!(flag&4)||(flag&~7u)||(flag&3)==3)return 0;
  uint64_t off=ak_rd(p+8,8),va=ak_rd(p+16,8),pa=ak_rd(p+24,8),f=ak_rd(p+32,8),m=ak_rd(p+40,8),align=ak_rd(p+48,8);
  if(va<AK_PAGE||va>=AK_MAX_IMAGE||pa!=va||(va|off)&(AK_PAGE-1)||align!=AK_PAGE||
     off>n||f>n-off||!m||f>m||m>AK_MAX_IMAGE-va)return 0;
  uint64_t end=(va+m+AK_PAGE-1)&~(AK_PAGE-1);
  if(end>AK_MAX_IMAGE)return 0;
  for(unsigned j=0;j<o->count;j++){
   const struct ak_seg *s=&o->seg[j];
   if(va<s->va+s->pages*AK_PAGE&&s->va<end)return 0;
  }
  struct ak_seg *s=&o->seg[o->count++];
  s->offset=off;s->va=va;s->filesz=f;s->memsz=m;s->pages=(end-va)/AK_PAGE;s->flags=flag;
  if(end>o->span)o->span=end;
  if((flag&1)&&entry>=va&&entry-va<f&&entry%4==0)exec=1;
 }
 return exec&&o->count>=2;
}
#endif
