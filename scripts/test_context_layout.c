#include <assert.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include "../04-uefi-loader/gemma_runtime.h"
static void *a(unsigned long long n,unsigned long long align){return aligned_alloc(align,n);}
static void w32(unsigned char*b,int off,uint32_t v){for(int i=0;i<4;i++)b[off+i]=v>>(8*i);}
static void w64(unsigned char*b,int off,uint64_t v){for(int i=0;i<8;i++)b[off+i]=v>>(8*i);}
int main(void){for(unsigned profile=0;profile<2;profile++){unsigned d=profile?1152:640,h=profile?6912:2048,n=profile?26:18;uint64_t e=192,l=e+262144ULL*(d+d/16),s=0;unsigned norms[]={d,256,256,d,d,d},rows[]={1024,256,256,d,h,h,d},cols[]={d,d,d,1024,d,d,h};for(int i=0;i<6;i++)s+=4*norms[i];for(int i=0;i<7;i++){s=(s+63)&~63ULL;s+=(uint64_t)rows[i]*(cols[i]+cols[i]/16);}s=(s+63)&~63ULL;uint64_t f=l+n*s,z=f+4*d;unsigned char*b=calloc(1,z);assert(b);unsigned v[]={0x4c4d5341,3,d,h,n,4,1,256,262144,2048};for(int i=0;i<10;i++)w32(b,4*i,v[i]);w32(b,40,0x358637bd);w32(b,44,0x49742400);w32(b,48,1);w32(b,52,106);w32(b,60,7);w32(b,112,2);w32(b,116,512);w32(b,120,0x461c4000);w32(b,124,6);w64(b,64,128);w64(b,128,2);b[136]='{';b[137]='}';w64(b,72,e);w64(b,80,l);w64(b,88,s);w64(b,96,f);w64(b,104,z);for(unsigned c=512;c<=2048;c*=2){GemmaRuntime r={0};assert(gemma_init_context(&r,b,z,a,c));assert(r.context==c&&r.kv_bytes==(uint64_t)n*c*1024);assert(r.sizes[11]==4ULL*c*4);for(int i=0;i<256;i++){r.key[i]=1;r.value[i]=2;}assert(gemma_cache_store(&r,n-1,c-1));assert(r.k[(uint64_t)n*c*256-1]==1&&r.v[(uint64_t)n*c*256-1]==2);assert(!gemma_cache_store(&r,n-1,c));printf("PASS profile=%u context=%u arena=%llu\n",profile,c,r.arena_bytes);free(r.arena);}free(b);}return 0;}
