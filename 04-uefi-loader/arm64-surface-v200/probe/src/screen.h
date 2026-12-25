#ifndef BM603_SCREEN_H
#define BM603_SCREEN_H
#include <stdint.h>
struct screen {
 uint64_t base,bytes;
 uint32_t width,height,stride,format;
 uint32_t red,green,blue,reserved;
};
static inline int screen_valid(const struct screen *s) {
 if(!s->base || (s->base&3) || s->width<640 || s->height<400 ||
    s->width>8192 || s->height>8192 || s->stride<s->width || s->stride>16384 ||
    s->bytes>128ULL*1024*1024 || s->base>UINT64_MAX-s->bytes ||
    ((uint64_t)(s->height-1)*s->stride+s->width)*4>s->bytes) return 0;
 if(s->format==0 || s->format==1)return 1;
 return s->format==2 && s->green==0xff00 &&
    ((s->red==0xff&&s->blue==0xff0000)||(s->red==0xff0000&&s->blue==0xff)) &&
    (s->reserved==0||s->reserved==0xff000000);
}
static inline uint32_t pixel(const struct screen *s,unsigned rgb) {
 return s->format==0||(s->format==2&&s->red==0xff) ?
    ((rgb&0xff0000)>>16)|(rgb&0xff00)|((rgb&255)<<16) : rgb;
}
static inline void rect(const struct screen *s,unsigned x,unsigned y,unsigned w,unsigned h,unsigned rgb) {
 if(x>=s->width||y>=s->height)return;
 if(w>s->width-x)w=s->width-x;
 if(h>s->height-y)h=s->height-y;
 uint32_t c=pixel(s,rgb);
 volatile uint32_t *fb=(volatile uint32_t *)(uintptr_t)s->base;
 for(unsigned j=0;j<h;j++)
  for(unsigned i=0;i<w;i++)fb[(uint64_t)(y+j)*s->stride+x+i]=c;
}
/* Original tiny 5x7 bitmap alphabet. */
static const unsigned char glyphs[36][7]={
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
 {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
 {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
 {7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
 {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
 {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
 {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
 {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
 {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
 {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
 {14,17,17,15,1,1,14}
};
static inline void line(const struct screen *s,unsigned x,unsigned y,const char *p,unsigned color) {
 unsigned z=s->width>=1280?4:3;
 for(;*p&&x<s->width;x+=6*z,p++){
  unsigned c=(unsigned char)*p;
  unsigned k=c>='A'&&c<='Z'?c-'A':c>='0'&&c<='9'?26+c-'0':36;
  if(k>=36)continue;
  for(unsigned j=0;j<7;j++)for(unsigned i=0;i<5;i++)
   if(glyphs[k][j]&(16u>>i))rect(s,x+i*z,y+j*z,z,z,color);
 }
}
#endif
