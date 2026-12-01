/* One targeted xAPIC AP only. No allocator or inference calls on AP. */
extern unsigned char ap_blob_start[],ap_blob_end[],ap_mail_cr3[],ap_mail_stack[],ap_mail_entry[];
static unsigned ap_state,ap_id,ap_expected;
static U ap_stack_top;
static unsigned acpi32(const unsigned char *p){return (unsigned)p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24;}
static U acpi64(const unsigned char *p){return acpi32(p)|((U)acpi32(p+4)<<32);}
static int span(U p,U n){return p && p<LIMIT && n<=LIMIT-p;}
static int sig(const unsigned char *p,const char *s,unsigned n){for(unsigned i=0;i<n;i++)if(p[i]!=(unsigned char)s[i])return 0;return 1;}
static int sum_ok(const unsigned char *p,U n){unsigned char s=0;for(U i=0;i<n;i++)s+=p[i];return !s;}
static unsigned char *table(U p){if(!span(p,36))return 0;unsigned char *t=(void*)p;U n=acpi32(t+4);return n>=36&&n<=1048576&&span(p,n)&&sum_ok(t,n)?t:0;}
static unsigned char *madt(U p){
 if(!span(p,20))return 0;unsigned char *r=(void*)p;if(!sig(r,"RSD PTR ",8)||!sum_ok(r,20))return 0;
 U root=acpi32(r+16);unsigned step=4;
 if(r[15]>=2&&span(p,36)){U n=acpi32(r+20);if(n>=36&&n<=4096&&span(p,n)&&sum_ok(r,n)&&acpi64(r+24)){root=acpi64(r+24);step=8;}}
 unsigned char *t=table(root);if(!t||!sig(t,step==8?"XSDT":"RSDT",4))return 0;
 U n=acpi32(t+4);for(U i=36;i+step<=n;i+=step){unsigned char *a=table(step==8?acpi64(t+i):acpi32(t+i));if(a&&sig(a,"APIC",4)&&acpi32(a+4)>=44)return a;}return 0;
}
static volatile unsigned *lapic;
static int ipi_wait(void){for(unsigned i=0;i<10000000;i++){if(!(lapic[0x300/4]&0x1000))return 1;idle();}return 0;}
static int ipi(unsigned id,unsigned cmd){if(!ipi_wait())return 0;lapic[0x310/4]=id<<24;lapic[0x300/4]=cmd;return ipi_wait();}
static void delay_ticks(U hz,U us){U start=ticks(),delta=hz*us/1000000;while(ticks()-start<delta)idle();}
/* Single producer (BSP), single consumer (AP). Release/acquire publishes
 * arguments and results; no shared allocator or UART use by worker. */
static struct __attribute__((aligned(64))) {
 unsigned request, done, op;
 U a,b,n,result,k,r0,r1;
} mailbox;
static float work_a[32] __attribute__((aligned(64))),work_b[32] __attribute__((aligned(64)));
static void ap_worker(void){
 unsigned last=0;
 for(;;){
  unsigned req=__atomic_load_n(&mailbox.request,__ATOMIC_ACQUIRE);
  if(req==last){idle();continue;}
  U result=0;
  if(mailbox.op==1)result=mailbox.a+mailbox.b;
  else if(mailbox.op==2){union {float f;unsigned u;} v;v.f=dot_f32_avx2((const float*)mailbox.a,(const float*)mailbox.b,mailbox.n);result=v.u;}
  else if(mailbox.op==3){matmul_q8_0_range((const void*)mailbox.a,(const float*)mailbox.b,(float*)mailbox.n,mailbox.k,mailbox.r0,mailbox.r1);result=1;}
  else if(mailbox.op==4){gqa_attn_range(mailbox.a,mailbox.b,mailbox.n,mailbox.r0,mailbox.r1);result=1;}
  mailbox.result=result;last=req;
  __atomic_store_n(&mailbox.done,req,__ATOMIC_RELEASE);
 }
}
static int mailbox_call(unsigned op,U a,U b,U n,U hz,U *result){
 unsigned req=__atomic_load_n(&mailbox.request,__ATOMIC_RELAXED);
 if(__atomic_load_n(&mailbox.done,__ATOMIC_ACQUIRE)!=req)return 0;
 mailbox.op=op;mailbox.a=a;mailbox.b=b;mailbox.n=n;
 ++req;__atomic_store_n(&mailbox.request,req,__ATOMIC_RELEASE);
 U start=ticks();while(__atomic_load_n(&mailbox.done,__ATOMIC_ACQUIRE)!=req){if(ticks()-start>=hz*10)return 0;idle();}
 *result=mailbox.result;return 1;
}
static int mailbox_test(void){
 if(__atomic_load_n(&ap_state,__ATOMIC_ACQUIRE)!=1){msg("[SKIP] Mailbox: no AP online\r\n");return 1;}
 U hz=timer_hz(),r;if(!hz)return 0;
 if(!mailbox_call(1,0x100000000ULL,42,0,hz,&r)||r!=0x10000002aULL)return 0;
 field("AP integer result: ",r);msg("[PASS] AP mailbox integer job\r\n");
 for(unsigned i=0;i<32;i++){work_a[i]=2.0f;work_b[i]=3.0f;}
 if(!mailbox_call(2,(U)work_a,(U)work_b,32,hz,&r)||r!=0x43400000)return 0;
 field("AP dot FP32 bits: ",r);msg("[PASS] AP mailbox NASM AVX2 dot\r\n");
 for(unsigned i=0;i<256;i++){
  work_a[0]=(float)i;work_b[0]=3.0f;
  union {float f;unsigned u;} expected;expected.f=186.0f+3.0f*(float)i;
  if(!mailbox_call(1,i,0x100000000ULL,0,hz,&r)||r!=0x100000000ULL+i)return 0;
  if(!mailbox_call(2,(U)work_a,(U)work_b,32,hz,&r)||r!=expected.u)return 0;
 }
 field("Mailbox completed jobs: ",__atomic_load_n(&mailbox.done,__ATOMIC_ACQUIRE));
 msg("[PASS] AP mailbox repeated dispatch and synchronization\r\n");return 1;
}
static void ap_main(void){
 __atomic_store_n(&ap_state,3,__ATOMIC_RELEASE);
 DTR gd={sizeof(gdt)-1,(U)gdt},id={sizeof(idt)-1,(U)idt};install_tables(&gd,&id);
 unsigned a,b,c,d;cpuid(1,0,&a,&b,&c,&d);ap_id=b>>24;
 U rsp;__asm__ volatile("mov %%rsp,%0":"=r"(rsp));
 int ok=ap_id==ap_expected&&rsp<ap_stack_top&&rsp>=ap_stack_top-65536&&cpu_init();
 __atomic_store_n(&ap_state,ok?1:2,__ATOMIC_RELEASE);if(ok)ap_worker();for(;;)idle();
}
static int smp_probe(BOOTINFO *bi){
 unsigned a,b,c,d;cpuid(1,0,&a,&b,&c,&d);if(!(d&(1<<9)))return 0;
 __asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(0x1b));U msr=((U)d<<32)|a;
 if(!(msr&0x800)||(msr&0x400)||(msr&0x000ffffffffff000ULL)!=0xfee00000ULL)return 0;
 lapic=(void*)0xfee00000;unsigned bsp=lapic[0x20/4]>>24;field("BSP APIC ID: ",bsp);
 unsigned char *m=madt(bi->rsdp);if(!m){msg("[FAIL] ACPI MADT lookup\r\n");return 0;}unsigned count=0,target=256;unsigned char seen[256]={0};
 U n=acpi32(m+4);for(U i=44;i<n;){if(n-i<2||m[i+1]<2||m[i+1]>n-i)return 0;unsigned len=m[i+1],id=256,flags=0;if(m[i]==0&&len>=8){id=m[i+3];flags=acpi32(m+i+4);}if(m[i]==9&&len>=16){id=acpi32(m+i+4);flags=acpi32(m+i+8);}if((flags&1)&&id<256&&!seen[id]){seen[id]=1;count++;field("MADT CPU APIC ID: ",id);if(id!=bsp&&target==256)target=id;}i+=len;}
 field("Detected xAPIC CPUs: ",count);if(!seen[bsp])return 0;if(target==256){msg("[SKIP] No additional enabled CPU\r\n");return 1;}
 U size=(U)ap_blob_end-(U)ap_blob_start;if(bi->ap_page!=0x8000||size>4096||bi->kernel_cr3>0xffffffffULL){msg("[FAIL] AP trampoline reservation\r\n");return 0;}
 U hz=timer_hz();if(!hz)return 0;void *stack=allocate(65536,4096);if(!stack)return 0;ap_stack_top=(U)stack+65536;ap_expected=target;
 unsigned char *dst=(void*)bi->ap_page;for(U i=0;i<size;i++)dst[i]=ap_blob_start[i];
 *(U*)(dst+(ap_mail_cr3-ap_blob_start))=bi->kernel_cr3;*(U*)(dst+(ap_mail_stack-ap_blob_start))=ap_stack_top;*(U*)(dst+(ap_mail_entry-ap_blob_start))=(U)ap_main;
 __atomic_thread_fence(__ATOMIC_SEQ_CST);lapic[0xf0/4]|=0x1ff;
 field("Starting APIC ID: ",target);if(!ipi(target,0x4500))return 0;delay_ticks(hz,10000);if(!ipi(target,0x4608))return 0;delay_ticks(hz,200);
 if(!__atomic_load_n(&ap_state,__ATOMIC_ACQUIRE)&&!ipi(target,0x4608))return 0;
 U start=ticks();while(ticks()-start<hz*5){unsigned state=__atomic_load_n(&ap_state,__ATOMIC_ACQUIRE);if(state==1||state==2)break;idle();}
 if(__atomic_load_n(&ap_state,__ATOMIC_ACQUIRE)!=1)return 0;field("Online APIC ID: ",ap_id);msg("[PASS] AP startup and SIMD initialization\r\nOnline CPUs: 2; inference cores: 1\r\n");return 1;
}

/* Quantize once on BSP; both cores read the shared quantized vector.
 * Each core writes disjoint output rows. No inference dispatch change. */
static unsigned char mm_w[17][136] __attribute__((aligned(64)));
static float mm_x[128] __attribute__((aligned(64))),mm_ref[17],mm_out[17];
static int ap_available(void){return __atomic_load_n(&ap_state,__ATOMIC_ACQUIRE)==1;}
/* Caller quantizes once; do not reuse scratch until AP completion. */
static int parallel_matmul(const void *w,const float *x,float *out,U m,U k,U hz){
 U mid=m/2;if(!hz||!ap_available()||!mid)return 0;
  unsigned req=__atomic_load_n(&mailbox.request,__ATOMIC_RELAXED);
  if(__atomic_load_n(&mailbox.done,__ATOMIC_ACQUIRE)!=req)return 0;
  mailbox.op=3;mailbox.a=(U)w;mailbox.b=(U)x;mailbox.n=(U)out;mailbox.k=k;mailbox.r0=mid;mailbox.r1=m;
  ++req;__atomic_store_n(&mailbox.request,req,__ATOMIC_RELEASE);
  U start=ticks();matmul_q8_0_range(w,x,out,k,0,mid);
  while(__atomic_load_n(&mailbox.done,__ATOMIC_ACQUIRE)!=req){if(ticks()-start>=hz*10)return 0;idle();}
  if(mailbox.result!=1)return 0;
 return 1;
}
static int parallel_test(void){
 if(__atomic_load_n(&ap_state,__ATOMIC_ACQUIRE)!=1){msg("[SKIP] Parallel matmul: no AP online\r\n");return 1;}
 U hz=timer_hz();if(!hz)return 0;
 for(unsigned trial=0;trial<32;trial++){
  U m=2+trial%16;
  for(unsigned j=0;j<128;j++)mm_x[j]=(float)((int)((j+trial)%23)-11)/8.0f;
  for(unsigned i=0;i<17;i++){for(unsigned j=0;j<128;j++)mm_w[i][j]=(unsigned char)((int)((i*7+j*3+trial)%31)-15);for(unsigned j=128;j<136;j+=2){mm_w[i][j]=0;mm_w[i][j+1]=0x38;}mm_out[i]=123456.0f;}
  quantize_x_q8_0(mm_x,128);matmul_q8_0_range(mm_w,mm_x,mm_ref,128,0,m);
  if(!parallel_matmul(mm_w,mm_x,mm_out,m,128,hz))return 0;
  for(U i=0;i<m;i++){union{float f;unsigned u;} a,b;a.f=mm_ref[i];b.f=mm_out[i];if(a.u!=b.u||(a.u&0x7f800000)==0x7f800000)return 0;}
  for(U i=m;i<17;i++)if(mm_out[i]!=123456.0f)return 0;
 }
 field("Parallel matmul trials: ",32);field("Mailbox completed jobs: ",__atomic_load_n(&mailbox.done,__ATOMIC_ACQUIRE));
 msg("[PASS] Parallel Q8_0 matmul bitwise comparison\r\n");return 1;
}

/* Each head owns its score scratch and output; Q and KV are read-only.
 * Wait for AP before transformer advances or reuses any buffer. */
static int parallel_attention(U base,U pos,U scale,U heads,U hz){
 U mid=heads/2;if(!hz||!ap_available()||!mid)return 0;
 unsigned req=__atomic_load_n(&mailbox.request,__ATOMIC_RELAXED);
 if(__atomic_load_n(&mailbox.done,__ATOMIC_ACQUIRE)!=req)return 0;
 mailbox.op=4;mailbox.a=base;mailbox.b=pos;mailbox.n=scale;mailbox.r0=mid;mailbox.r1=heads;
 ++req;__atomic_store_n(&mailbox.request,req,__ATOMIC_RELEASE);
 U start=ticks();gqa_attn_range(base,pos,scale,0,mid);
 while(__atomic_load_n(&mailbox.done,__ATOMIC_ACQUIRE)!=req){if(ticks()-start>=hz*10)return 0;idle();}
 return mailbox.result==1;
}
