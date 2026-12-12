#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../04-uefi-loader/numeric_backend.h"
#include "../04-uefi-loader/boot_config.h"
int main(void){
 BootConfig cfg=config_defaults();assert(cfg.numeric_backend==NUM_FAST);
 char good[]="[Runtime]\nNumericBackend=COMPAT\nCores=8\n";assert(config_parse(good,&cfg)&&cfg.numeric_backend==NUM_COMPAT&&cfg.cores==8);
 char bad[]="[Runtime]\nCores=3\nNumericBackend=OTHER\n";assert(!config_parse(bad,&cfg)&&cfg.numeric_backend==NUM_COMPAT&&cfg.cores==8);
 char fast[]="[Runtime]\nNumericBackend=FAST\n";assert(config_parse(fast,&cfg)&&cfg.numeric_backend==NUM_FAST);
 for(unsigned h=0;h<65536;h++){
  unsigned e=(h>>10)&31,m=h&1023;float actual=num_half(h);
  if(e==31){assert(m?isnan(actual):isinf(actual));continue;}
  float expected=ldexpf((float)(e?1024+m:m),e?(int)e-25:-24);if(h&32768)expected=-expected;
  assert(actual==expected&&!!signbit(actual)==!!signbit(expected));
 }
 for(unsigned fp16=0;fp16<2;fp16++){
  enum { K=64, R=17 };unsigned char weights[R*(K+8)]={0};float x[K],a[R],b[R];unsigned stride=K+2*(fp16?2:4);
  for(unsigned i=0;i<K;i++)x[i]=(float)((int)(i%11)-5)/16;
  for(unsigned r=0;r<R;r++){
   unsigned char *p=weights+r*stride;
   for(unsigned j=0;j<K;j++)p[j]=(unsigned char)((int)((r+j)%19)-9);
   if(fp16){p[K+1]=0x38;p[K+3]=0x34;}else{p[K+3]=0x3f;p[K+7]=0x3e;p[K+6]=0x80;}
   a[r]=b[r]=123456;
  }
  assert(num_compat_range(weights,x,a,K,0,R,fp16));
  for(unsigned n=1;n<=32;n++){
   for(unsigned i=0;i<R;i++)b[i]=123456;
   for(unsigned i=0;i<n;i++)assert(num_compat_range(weights,x,b,K,R*i/n,R*(i+1)/n,fp16));
   assert(!memcmp(a,b,sizeof a));
  }
  for(unsigned r=0;r<R;r++){double exact=0;for(unsigned j=0;j<K;j++)exact+=((int)((r+j)%19)-9)*(j<32?0.5:0.25)*x[j];assert(a[r]==(float)exact);}
  assert(!num_compat_range(weights,x,b,63,0,R,fp16));assert(!num_compat_range(weights,x,b,K,R,0,fp16));assert(!num_compat_range(weights,x,b,K,0,UINT64_MAX,fp16));
 }
 puts("PASS FAST default / atomic config / all 65536 FP16 patterns / FP16+FP32 rows / exact reference / 1..32 row partitions / invalid bounds");return 0;
}
