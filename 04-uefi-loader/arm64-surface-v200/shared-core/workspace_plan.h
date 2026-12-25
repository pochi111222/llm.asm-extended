#ifndef WORKSPACE_PLAN_H
#define WORKSPACE_PLAN_H
/* STEP265: bounded validated profiles, byte counts independent of host ISA. */
typedef unsigned long long ws_u64;
struct workspace_plan { ws_u64 sizes[13],offsets[13],kv_bytes,score_bytes,total; };
static inline int ws_context(unsigned c){return c>=512 && c<=2048 && !(c%16);}
static inline int ws_gemma(unsigned d,unsigned h,unsigned n,unsigned q,unsigned k,unsigned v,unsigned c,struct workspace_plan *out){
 if(!out||!ws_context(c))return 0;
 if(!((d==640&&h==2048&&n==18&&q==4&&k==1&&v==262144)||
      (d==1152&&h==6912&&n==26&&q==4&&k==1&&v==262144)||
      (d==2560&&h==10240&&n==34&&q==8&&k==4&&v==262208)))return 0;
 /* All factors bounded by admitted profiles above, including context. */
 ws_u64 kv=(ws_u64)n*c*k*256*4;
 struct workspace_plan p={.sizes={kv,kv,d*4,d*4,d*4,q*256*4,k*256*4,k*256*4,q*256*4,h*4,h*4,(ws_u64)q*c*4,v*4},.kv_bytes=kv,.score_bytes=(ws_u64)q*c*4};
 for(unsigned i=0;i<13;i++){p.total=(p.total+63)&~63ULL;p.offsets[i]=p.total+64;p.total+=p.sizes[i]+128;}
 p.total=(p.total+63)&~63ULL;*out=p;return 1;
}
static inline ws_u64 ws_qwen(unsigned c){
 if(!ws_context(c))return 0;
 /* Current admitted Qwen3 1.7B NASM layout; unchanged fixed-size vectors. */
 return 471272192ULL-(2048ULL-c)*(28ULL*1024*8+16*4);
}
/* Page-rounded lower bound, not a guarantee of page-table/allocator capacity. */
static inline int ws_fits(ws_u64 free,ws_u64 a,ws_u64 b){
 if(a>~0ULL-4095||b>~0ULL-4095)return 0;
 a=(a+4095)&~4095ULL;b=(b+4095)&~4095ULL;
 return a<=free&&b<=free-a;
}
#endif
