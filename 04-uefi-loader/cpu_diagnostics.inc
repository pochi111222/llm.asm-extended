/* BSP-only diagnostics. No model/KV writes. Uses shared inference lock because
 * NASM quantization scratch is global; every normal matmul quantizes anew. */
static void cpu_report(void){
 static const char *names[]={"TSC","FXSR","SSE","SSE2","XSAVE","AVX","AVX2","FMA","F16C"};
 msg("[cpu] BSP x86-64 guest capabilities; hardware / OS usable\r\n");
 for(unsigned i=0;i<9;i++){msg(names[i]);msg(": ");put((boot_cpu.hardware&(1U<<i))?'1':'0');put('/');put((boot_cpu.usable&(1U<<i))?'1':'0');msg("\r\n");}
 field("[cpu] XCR0: ",boot_cpu.xcr0);field("[cpu] vector execution PASS: ",boot_cpu.executed);
 field("[cpu] TSC Hz: ",parallel_hz);msg("[cpu] online=");dec(online_cores);msg(" selected=");dec(inference_cores);msg("\r\n");numeric_report();
}
#define BENCH_ROWS 128U
#define BENCH_K 1024U
#define BENCH_REPS 8U
static unsigned char bench_w[BENCH_ROWS*(BENCH_K+BENCH_K/8)] __attribute__((aligned(64)));
static float bench_x[BENCH_K] __attribute__((aligned(64))),bench_ref[BENCH_ROWS],bench_out[BENCH_ROWS];
static int bench_equal(void){for(unsigned i=0;i<BENCH_ROWS;i++){union{float f;unsigned u;}a={bench_ref[i]},b={bench_out[i]};if(a.u!=b.u||(a.u&0x7f800000)==0x7f800000)return 0;}return 1;}
static void cpu_bench(int fp16){
 U hz=parallel_hz;if(!hz){msg("[bench] timer unavailable\r\n");return;}
 if(!web_try_lock(&shared_api)){msg("[bench] inference busy\r\n");return;}
 unsigned saved=inference_cores,saved_mode=numeric_mode;numeric_mode=NUM_FAST;int saved_profile=profiling;profiling=0;
 unsigned stride=BENCH_K+BENCH_K/32*(fp16?2:4);
 for(unsigned j=0;j<BENCH_K;j++)bench_x[j]=(float)((int)(j%23)-11)/8.0f;
 for(unsigned i=0;i<BENCH_ROWS;i++){
  unsigned char *r=bench_w+i*stride;
  for(unsigned j=0;j<BENCH_K;j++)r[j]=(unsigned char)((int)((i*7+j*3)%31)-15);
  for(unsigned j=BENCH_K;j<stride;j+=fp16?2:4){r[j]=0;if(fp16)r[j+1]=0x38;else{r[j+1]=0;r[j+2]=0;r[j+3]=0x3f;}}
 }
 /* Set the active model format (Gemma may not have embedded a token yet). */
 matmul_set_fp16((U)fp16);
 quantize_x_q8_0(bench_x,BENCH_K);matmul_q8_0_range(bench_w,bench_x,bench_ref,BENCH_K,0,BENCH_ROWS);
 msg("[bench] synthetic Q8 FAST matmul, 128x1024, 8 repeats; includes quantization and dispatch\r\n");
 for(unsigned pass=0;pass<(saved>1?2U:1U);pass++){
  unsigned cores=pass?saved:1;inference_cores=cores;
  if(!ap_set_awake(cores))goto fatal;
  U elapsed=0;
  for(unsigned j=0;j<BENCH_REPS;j++){
   /* Reset output outside measured interval; missing writes cannot pass. */
   for(unsigned i=0;i<BENCH_ROWS;i++)bench_out[i]=123456.0f;
   U begin=ticks();
   quantize_x_q8_0(bench_x,BENCH_K);
   if(cores==1)matmul_q8_0_range(bench_w,bench_x,bench_out,BENCH_K,0,BENCH_ROWS);
   else if(!parallel_matmul(bench_w,bench_x,bench_out,BENCH_ROWS,BENCH_K,hz))goto fatal;
   elapsed+=ticks()-begin;
   if(!bench_equal())goto fatal;
  }
  if(!ap_set_awake(1))goto fatal;
  msg("[bench] cores=");dec(cores);msg(" ticks=");dec(elapsed);
  if(elapsed){msg(" us=");dec((U)((double)elapsed*1000000.0/(double)hz));}else msg(" timer resolution insufficient");
  msg(bench_equal()?" bitwise=PASS\r\n":" bitwise=FAIL\r\n");
  if(!bench_equal())goto fatal;
 }
 /* Independent scalar reference on identical stored weights and FP32 input. */
 U compat_start=ticks();
 if(!num_compat_range(bench_w,bench_x,bench_out,BENCH_K,0,BENCH_ROWS,(unsigned)fp16))goto fatal;
 U compat_ticks=ticks()-compat_start;
 msg("[bench] COMPAT scalar cores=1 repeats=1 ticks=");dec(compat_ticks);msg("\r\n");
 float maxabs=0,maxref=0;unsigned unequal=0;
 for(unsigned i=0;i<BENCH_ROWS;i++){
  float d=bench_out[i]-bench_ref[i];if(d<0)d=-d;
  float a=bench_out[i];if(a<0)a=-a;
  if(d>maxabs)maxabs=d;
  if(a>maxref)maxref=a;
  if(d!=0)unequal++;
 }
 msg("[bench] FAST vs COMPAT unequal rows=");dec(unequal);
 msg(" max_abs_x1000000=");if(maxabs<1e12f)dec((U)(maxabs*1000000.0));else msg("out_of_range");
 msg(" relative_to_peak_ppm=");if(maxref && (double)maxabs/maxref<1e12)dec((U)((double)maxabs/maxref*1000000.0));else msg("undefined_or_out_of_range");msg("\r\n");
 numeric_mode=saved_mode;inference_cores=saved;profiling=saved_profile;web_unlock(&shared_api);return;
 fatal: web_fault(&shared_api);msg("[FAIL] bench or AP state; power off VM\r\n");for(;;)idle();
}
