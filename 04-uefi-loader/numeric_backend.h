#ifndef NUMERIC_BACKEND_H
#define NUMERIC_BACKEND_H
/* ASMBIN rows: K signed bytes followed by one little-endian scale per 32 weights.
 * Reference projection uses FP32 activations and dequantized FP32 weights.
 * Explicit rounded multiply/add avoids contraction across targets. */
#include <stdint.h>
enum { NUM_FAST=0, NUM_COMPAT=1 };
static inline float num_f32(uint32_t bits){union {uint32_t u; float f;} v={bits};return v.f;}
static inline float num_half(unsigned h){
 uint32_t s=(uint32_t)(h&0x8000)<<16, e=(h>>10)&31, m=h&1023;
 if(!e){if(!m)return num_f32(s);e=113;while(!(m&1024)){m<<=1;e--;}return num_f32(s|(e<<23)|((m&1023)<<13));}
 if(e==31)return num_f32(s|0x7f800000|(m<<13));
 return num_f32(s|((e+112)<<23)|(m<<13));
}
static inline float num_scale(const unsigned char *p,unsigned fp16){
 uint32_t u=(uint32_t)p[0]|((uint32_t)p[1]<<8);
 return fp16?num_half(u):num_f32(u|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24));
}
static inline int num_compat_range(const void *weights,const float *x,float *out,uint64_t k,uint64_t first,uint64_t last,unsigned fp16){
 if(!weights||!x||!out||!k||k%32||first>last||fp16>1||k>UINT64_MAX-k/8)return 0;
 uint64_t stride=k+k/32*(fp16?2:4);
 if(last>UINT64_MAX/stride||last>UINT64_MAX/sizeof(float))return 0;
 const unsigned char *row=(const unsigned char*)weights+first*stride;
 for(uint64_t r=first;r<last;r++,row+=stride){
  float sum=0;
  for(uint64_t b=0;b<k/32;b++){
   float scale=num_scale(row+k+b*(fp16?2:4),fp16);
   for(unsigned j=0;j<32;j++){
    unsigned w=row[b*32+j];int q=w<128?(int)w:(int)w-256;
    volatile float deq=(float)q*scale;
    volatile float product=deq*x[b*32+j];
    sum=sum+product;
   }
  }
  out[r]=sum;
 }
 return 1;
}
#endif
