/* Exercise the actual command with a mock NASM backend and AP lifecycle.
 * This is not a numerical kernel or hardware timing test. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../04-uefi-loader/cpu_features.h"
typedef unsigned long long U;
static struct cpu_caps boot_cpu;
static unsigned online_cores=4,inference_cores=4,awake=1,scale,quantized,serial_jobs,parallel_jobs,lock_calls,unlock_calls;
static U parallel_hz=1000000000,clock_ticks;
static int profiling=1,locked;
#include "../04-uefi-loader/numeric_backend.h"
static unsigned numeric_mode=NUM_COMPAT;
static void numeric_report(void){}
static int shared_api;
static void msg(const char *s){(void)s;}
static void put(char c){(void)c;}
static void dec(U x){(void)x;}
static void field(const char *s,U x){(void)s;(void)x;}
static U ticks(void){clock_ticks+=100000;return clock_ticks;}
static int web_try_lock(int *p){(void)p;lock_calls++;if(locked)return 0;locked=1;return 1;}
static void web_unlock(int *p){(void)p;assert(locked);unlock_calls++;locked=0;}
static void web_fault(int *p){(void)p;abort();}
static void idle(void){abort();}
static int ap_set_awake(unsigned c){assert(locked&&c&&c<=online_cores);awake=c;return 1;}
static void matmul_set_fp16(U f){assert(locked&&f<=1);scale=(unsigned)f;}
static void quantize_x_q8_0(const float *x,U k){assert(locked&&k==1024&&x[0]==-11.0f/8);quantized++;}
static void matmul_q8_0_range(const void *w,const float *x,float *out,U k,U first,U last){
 assert(locked&&quantized&&x&&k==1024&&last<=128&&first<last);
 const unsigned char *p=w;U stride=k+k/32*(scale?2:4);
 for(U i=first;i<last;i++){
  const unsigned char *r=p+i*stride;
  assert(r[0]==(unsigned char)((int)((i*7)%31)-15));
  for(U j=k;j<stride;j+=scale?2:4){assert(!r[j]);if(scale)assert(r[j+1]==0x38);else assert(!r[j+1]&&!r[j+2]&&r[j+3]==0x3f);}
  out[i]=(float)i;
 }
 serial_jobs++;
}
static int parallel_matmul(const void *w,const float *x,float *out,U m,U k,U hz){
 assert(awake==inference_cores&&awake>1&&hz==parallel_hz&&!profiling);parallel_jobs++;
 for(unsigned i=0;i<awake;i++)matmul_q8_0_range(w,x,out,k,m*i/awake,m*(i+1)/awake);
 return 1;
}
#include "../04-uefi-loader/cpu_diagnostics.inc"
int main(void){
 cpu_report();
 for(int f=0;f<2;f++){
  quantized=serial_jobs=parallel_jobs=0;
  cpu_bench(f);assert(scale==(unsigned)f&&quantized==17&&parallel_jobs==8&&serial_jobs==41);
  assert(awake==1&&inference_cores==4&&profiling==1&&!locked&&numeric_mode==NUM_COMPAT);
 }
 inference_cores=1;quantized=serial_jobs=parallel_jobs=0;cpu_bench(1);assert(quantized==9&&serial_jobs==9&&!parallel_jobs&&awake==1&&inference_cores==1&&!locked);
 locked=1;unsigned before=quantized;cpu_bench(0);assert(locked&&quantized==before&&unlock_calls==3);locked=0;
 parallel_hz=0;unsigned calls=lock_calls;cpu_bench(0);assert(lock_calls==calls);
 puts("PASS bench mock FP16/FP32 rows, 1/4 CPU dispatch, lock/busy, selected cores and profiling restored, AP park, unavailable timer");
 return 0;
}
