#ifndef GEMMA_TOKENIZER_H
#define GEMMA_TOKENIZER_H
#include <stdint.h>
#include <stddef.h>
/* Caller-owned immutable tables. Zero in hash slots means empty. */
typedef struct { uint32_t offset,len,flags; } GTToken;
typedef struct { uint32_t a,b,out,rank1; } GTMerge;
typedef struct { const unsigned char *pool; const GTToken *tokens; const uint32_t *hash; const GTMerge *merges; const uint32_t *added; uint32_t count,hcap,mcap,nadded; } GT;
int gt_encode(const GT*,const unsigned char*,size_t,uint32_t*,size_t,int);
int gt_decode(const GT*,const uint32_t*,size_t,unsigned char*,size_t,int);
int gt_model_safe(const uint32_t*,size_t);
int gt_4b_text_profile(const GT*);
int gt_text_safe(const uint32_t*,size_t,unsigned);
uint32_t gt_text_argmax(const float*,unsigned);
size_t gt_json_arena_bytes(size_t);
int gt_json_init_arena(GT*,const unsigned char*,size_t,void*,size_t);
#endif
