#include "mdt.c"
#include "mdt_stage.h"
/* Stage only into caller-owned RAM. No MMIO, SMC or physical address casts.
 * Single-threaded boot context. Static workspace avoids a large firmware
 * stack allocation and COFF stack probes. */
static struct plan workspace;
static int overlap(const void *a,size_t n,const void *b,size_t m){uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;return n>UINTPTR_MAX-x||m>UINTPTR_MAX-y||(x<y+m&&y<x+n);}
int bm_mdt_stage_info(const unsigned char *f,size_t n,uint64_t base,unsigned char *image,size_t cap,unsigned char *meta,size_t mc,struct bm_mdt_info *out){
 struct plan *p=&workspace;
 if(!out||!image||!meta||!f)return -10;
 if(overlap(out,sizeof(*out),f,n)||overlap(out,sizeof(*out),image,cap)||overlap(out,sizeof(*out),meta,mc))return -11;
 *out=(struct bm_mdt_info){0};
 int r=bm_mdt_plan(f,n,base,cap,p);if(r)return r;
 if(p->header>mc||p->hash_size>mc-p->header)return -12;
 if(overlap(f,n,image,cap)||overlap(f,n,meta,mc)||overlap(image,cap,meta,mc))return -13;
 for(size_t i=0;i<p->span;i++)image[i]=0;
 for(unsigned j=0;j<p->count;j++){struct segment *s=&p->seg[j];for(size_t i=0;i<s->files;i++)image[s->offset+i]=f[s->source+i];}
 for(size_t i=0;i<p->header;i++)meta[i]=f[i];
 for(size_t i=0;i<p->hash_size;i++)meta[p->header+i]=f[p->hash_offset+i];
 *out=(struct bm_mdt_info){p->span,p->header+p->hash_size,p->reloc,p->count};return 0;
}
int bm_mdt_stage(const unsigned char *f,size_t n,uint64_t base,unsigned char *image,size_t cap,unsigned char *meta,size_t mc,size_t *used){
 struct bm_mdt_info info;
 if(!used)return -10;
 if(overlap(used,sizeof(*used),f,n)||overlap(used,sizeof(*used),image,cap)||overlap(used,sizeof(*used),meta,mc))return -11;
 *used=0;
 int r=bm_mdt_stage_info(f,n,base,image,cap,meta,mc,&info);
 if(!r)*used=(size_t)info.metadata;
 return r;
}
