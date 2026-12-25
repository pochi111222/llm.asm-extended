#ifndef BM_ARM_REAL_MODEL_H
#define BM_ARM_REAL_MODEL_H
#include "../arm64-kernel/bootinfo.h"
#include "../arm64-kernel/elf.h"
#include "../workspace_plan.h"
#include "../gemma_tokenizer.h"
#define AK_MODEL_LIMIT (2ULL*1024*1024*1024)
#define AK_CONTEXT 512u
typedef void (*ak_msg_fn)(const char *);
typedef void (*ak_field_fn)(const char *,uint64_t);
struct efi_bs;
int ak_load_model(struct efi_bs *,struct ak_bootinfo *,
    int (*)(struct efi_bs *,uint64_t,uint64_t *),ak_msg_fn,ak_field_fn);
int ak_model_infer(const struct ak_bootinfo *,ak_msg_fn,ak_field_fn,void (*)(char));
static inline uint64_t ak_fnv64(const unsigned char *p,uint64_t n,uint64_t h){
 for(uint64_t i=0;i<n;i++)h=(h^p[i])*1099511628211ULL;
 return h;
}
#define AK_FNV_START 14695981039346656037ULL
static inline int ak_model_header(const unsigned char *b,uint64_t n,struct workspace_plan *plan){
 if(!b||!plan||n<128||n>AK_MODEL_LIMIT||ak_rd(b,4)!=0x4c4d5341||
    ak_rd(b+4,4)!=3||ak_rd(b+104,8)!=n||ak_rd(b+64,8)!=128||
    ak_rd(b+28,4)!=256||ak_rd(b+112,4)!=2)return 0;
 unsigned d=(unsigned)ak_rd(b+8,4),h=(unsigned)ak_rd(b+12,4),l=(unsigned)ak_rd(b+16,4);
 unsigned q=(unsigned)ak_rd(b+20,4),k=(unsigned)ak_rd(b+24,4),v=(unsigned)ak_rd(b+32,4);
 if(v!=262144||q!=4||k!=1)return 0;
 return ws_gemma(d,h,l,q,k,v,AK_CONTEXT,plan);
}
static inline uint64_t ak_tok_len(const unsigned char *b,uint64_t n){
 if(!b||n<136)return 0;
 uint64_t start=ak_rd(b+64,8),end=ak_rd(b+72,8);
 if(start!=128||end<=start+8||end>n)return 0;
 uint64_t len=ak_rd(b+start,8);
 return len&&len<=64*1024*1024&&len<=end-start-8?len:0;
}
static inline uint64_t ak_tok_bytes(uint64_t len){
 if(!len||len>64*1024*1024)return 0;
 return len+262145ULL*(sizeof(GTToken)+sizeof(uint32_t))+(1ULL<<20)*(sizeof(uint32_t)+sizeof(GTMerge))+5*63;
}
static inline uint64_t ak_rounded(uint64_t bytes){return (bytes+AK_PAGE-1)&~(AK_PAGE-1);}
#endif
