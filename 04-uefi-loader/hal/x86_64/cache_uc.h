#ifndef HAL_X86_CACHE_UC_H
#define HAL_X86_CACHE_UC_H
/* Read-only MMIO admission. Strong PAT UC (not UC-) resolves to UC for
 * every defined MTRR type (Intel SDM vol 3A, effective page-level types).
 * Disabled MTRRs imply UC. Do not change global PAT/MTRR registers.
 * Reject malformed active ranges and undefined overlaps conservatively;
 * caller must separately prove ownership, mapping and absence of aliases. */
typedef unsigned long long cache_u64;
struct cache_snapshot {cache_u64 pat,def,base[256],mask[256]; unsigned bits,count;};
enum cache_uc_result { CACHE_UC_OK=0, CACHE_UC_INPUT=1, CACHE_UC_PAT=2,
 CACHE_UC_BOUNDS=3, CACHE_UC_DEFAULT=4, CACHE_UC_VARIABLE=5, CACHE_UC_OVERLAP=6 };
static inline int cache_mtrr_type(unsigned t){return t==0||t==1||t==4||t==5||t==6;}
static inline enum cache_uc_result cache_uc_check(const struct cache_snapshot *s,unsigned pat_index,cache_u64 start,cache_u64 size){
 if(!s||s->bits<32||s->bits>52||s->count>256||pat_index>7||!size||start<0x100000)return CACHE_UC_INPUT;
 if(((s->pat>>(8*pat_index))&255)!=0)return CACHE_UC_PAT;
 cache_u64 limit=1ULL<<s->bits, addr=(limit-1)&~4095ULL;
 if(start>=limit||size>limit-start)return CACHE_UC_BOUNDS;
 if(s->def&~0xcffULL)return CACHE_UC_DEFAULT;
 if(!cache_mtrr_type(s->def&255))return CACHE_UC_DEFAULT;
 if(!(s->def&0x800))return CACHE_UC_OK; /* architecturally disabled; stale variable registers irrelevant */
 for(unsigned i=0;i<s->count;i++){
  cache_u64 m=s->mask[i],b=s->base[i]; if(!(m&0x800))continue;
  if((m&~(addr|0x800ULL))||(b&~(addr|255ULL)))return CACHE_UC_VARIABLE;
  cache_u64 span=((~m)&addr)+4096,lo=b&addr;
  if((span&(span-1))||(lo&(span-1))||lo>limit-span||!cache_mtrr_type(b&255))return CACHE_UC_VARIABLE;
 }
 /* Every effective MTRR type in the requested aperture must be defined.
  * Same type, UC dominance, and WB/WT are architectural combinations.
  * Reject other pairwise overlaps even if a third UC range could resolve them. */
 for(unsigned i=0;i<s->count;i++){
  cache_u64 m=s->mask[i],b=s->base[i];if(!(m&0x800))continue;
  cache_u64 lo=b&addr,hi=lo+((~m)&addr)+4096;
  if(start>=hi||lo>=start+size)continue;
  for(unsigned j=0;j<i;j++){
   cache_u64 n=s->mask[j],c=s->base[j];if(!(n&0x800))continue;
   cache_u64 a=c&addr,z=a+((~n)&addr)+4096;
   if(a>=hi||lo>=z||a>=start+size||start>=z)continue;
   unsigned t=b&255,u=c&255;
   if(t!=u&&t!=0&&u!=0&&!((t==4&&u==6)||(t==6&&u==4)))return CACHE_UC_OVERLAP;
  }
 }
 return CACHE_UC_OK;
}
static inline int cache_uc_range(const struct cache_snapshot *s,unsigned pat_index,cache_u64 start,cache_u64 size){
 return cache_uc_check(s,pat_index,start,size)==CACHE_UC_OK;
}
#endif
