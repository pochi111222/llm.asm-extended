#include "fastrpc_wire.h"
static void put(unsigned char *b,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)b[i]=(unsigned char)(v>>(8*i));}
static uint64_t get(const unsigned char *b,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)b[i]<<(8*i);return v;}
int bm_rpc_encode(const struct bm_rpc_call *r,unsigned char out[BM_RPC_REQUEST]){
 if(!r||!out||!(r->context&0xff0)||r->context>0xfff||
    !r->bytes||!r->bus||((r->bus|r->bytes)&4095)||r->bytes>UINT64_MAX-r->bus)return 0;
 /* Explicit LE fields avoid C padding and unaligned accesses. */
 put(out,r->client,4);put(out+4,r->thread,4);put(out+8,r->context,8);
 put(out+16,r->handle,4);put(out+20,r->scalars,4);
 put(out+24,r->bus,8);put(out+32,r->bytes,8);return 1;
}
int bm_rpc_response(const void *buf,size_t n,uint64_t expected,int32_t *retval){
 const unsigned char *b=buf;
 if(!b||!retval||n!=BM_RPC_RESPONSE||!(expected&0xff0)||expected>0xfff||get(b,8)!=expected)return 0;
 uint32_t v=(uint32_t)get(b+8,4);
 *retval=v<=INT32_MAX?(int32_t)v:(int32_t)((int64_t)v-INT64_C(4294967296));return 1;
}

/* Qualcomm downstream smq_invoke_rspv2: context, retval, flags,
 * early wake hint, version. Flags 1/2 are NOT final completion. */
int bm_rpc_response_v2(const void *buf,size_t n,uint64_t expected,int32_t *retval,uint32_t *flags,uint32_t *version){
 const unsigned char *b=buf;int32_t value;
 if(!b||!retval||!flags||!version||n!=BM_RPC_RESPONSE_V2||
    !bm_rpc_response(b,BM_RPC_RESPONSE,expected,&value))return 0;
 uint32_t f=(uint32_t)get(b+12,4),v=(uint32_t)get(b+20,4);
 if(v!=2||f>3)return 0;
 *retval=value;*flags=f;*version=v;return 1;
}

static int page(const struct bm_rpc_dma *d){
 return d&&d->cpu&&d->bus&&d->bytes==BM_RPC_CAPACITY&&
  !(((uintptr_t)d->cpu|d->bus)&4095)&&
  (uintptr_t)d->cpu<=UINTPTR_MAX-BM_RPC_CAPACITY&&d->bus<=UINT64_MAX-BM_RPC_CAPACITY&&
  d->valid&&d->to_device&&d->from_device&&d->valid(d->ctx,d->cpu,d->bus,d->bytes);
}
int bm_rpc_capability_prepare(const struct bm_rpc_dma *d,uint32_t thread,uint64_t context,struct bm_rpc_call *call){
 if(!page(d)||!call||!thread||!(context&0xff0)||context>0xfff)return 0;
 /* Only ROOT PD, exact capability query; do not invent process setup. */
 if(context&15)return 0;
 uintptr_t a=(uintptr_t)d->cpu,c=(uintptr_t)call,e=(uintptr_t)d;
 if(e>UINTPTR_MAX-sizeof *d||(e<a+4096&&a<e+sizeof *d))return 0;
 if(c>UINTPTR_MAX-sizeof *call||(c<a+4096&&a<c+sizeof *call))return 0;
 unsigned char *b=d->cpu;
 for(unsigned j=0;j<4096;j++)b[j]=0;
 /* Two 16-byte remote_arg entries, two 8-byte invoke buffers,
  * two 16-byte page entries, fd/CRC reserved arrays. */
 put(b,a+512,8);put(b+8,4,8);put(b+16,a+640,8);put(b+24,255u*4,8);
 put(b+32,1,4);put(b+36,0,4);put(b+40,1,4);put(b+44,1,4);
 put(b+48,d->bus,8);put(b+56,4096,8);put(b+64,d->bus,8);put(b+72,4096,8);
 put(b+512,255,4);
 *call=(struct bm_rpc_call){.client=0,.thread=thread,.handle=2,.scalars=0x00010100,
  .context=context,.bus=d->bus,.bytes=4096};
 return 1;
}
int bm_rpc_capability_result(const struct bm_rpc_dma *d,uint32_t out[BM_RPC_CAP_WORDS]){
 if(!page(d)||!out)return 0;
 uintptr_t a=(uintptr_t)d->cpu,o=(uintptr_t)out;
 if(o>UINTPTR_MAX-1024||(o<a+4096&&a<o+1024))return 0;
 const unsigned char *b=d->cpu;
 if(get(b+512,4)!=255)return 0;
 out[0]=0;
 for(unsigned j=1;j<256;j++)out[j]=(uint32_t)get(b+640+4*(j-1),4);
 return 1;
}
