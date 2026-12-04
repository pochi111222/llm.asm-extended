/* Up to three xAPIC APs; sequential trampoline handoff. */
extern unsigned char ap_blob_start[],ap_blob_end[],ap_mail_cr3[],ap_mail_stack[],ap_mail_entry[];
static unsigned startup_slot;
static struct { unsigned state,id; U stack_top; } aps[3];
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
typedef struct __attribute__((aligned(64))) {
 unsigned request, done, op;
 U a,b,n,result,k,r0,r1;
} Mailbox;
static Mailbox mailboxes[3];
/* Only BSP changes want_awake; AP acknowledges at a job boundary. */
static unsigned want_awake[3]={1,1,1}, is_awake[3];
extern void ap_wake_irq(void), ap_spurious_irq(void);
static void ap_irq_gate(unsigned vector,void (*fn)(void)){
 U a=(U)fn;idt[vector]=(GATE){(unsigned short)a,8,0,0x8e,(unsigned short)(a>>16),(unsigned)(a>>32),0};
}
static void ap_irq_init(void){
 unsigned max=(lapic[0x30/4]>>16)&255;
 /* Mask local sources before enabling interrupts only during HLT. */
 for(unsigned i=0;i<6 && i<=max;i++)lapic[(0x320+i*16)/4]|=0x10000;
 if(max>=6)lapic[0x2f0/4]|=0x10000;
 lapic[0x80/4]=0;lapic[0xf0/4]=0x1ff;
}

static float work_a[32] __attribute__((aligned(64))),work_b[32] __attribute__((aligned(64)));
static void ap_worker(Mailbox *mb){
 unsigned last=0,slot=(unsigned)(mb-mailboxes);
 for(;;){
  if(!__atomic_load_n(&want_awake[slot],__ATOMIC_ACQUIRE)){
   __atomic_store_n(&is_awake[slot],0,__ATOMIC_RELEASE);
   while(!__atomic_load_n(&want_awake[slot],__ATOMIC_ACQUIRE))
    __asm__ volatile("sti; hlt; cli" ::: "memory");
   __atomic_store_n(&is_awake[slot],1,__ATOMIC_RELEASE);
  }
  unsigned req=__atomic_load_n(&mb->request,__ATOMIC_ACQUIRE);
  if(req==last){
   /* Inactive APs back off without HLT/interrupt dependencies. */
   unsigned active=__atomic_load_n(&active_cores,__ATOMIC_ACQUIRE);
   unsigned slot=(unsigned)(mb-mailboxes);
   if(slot+1>=active){for(unsigned i=0;i<64;i++)idle();}else idle();
   continue;
  }
  U result=0;
  if(mb->op==1)result=mb->a+mb->b;
  else if(mb->op==2){union {float f;unsigned u;} v;v.f=dot_f32_avx2((const float*)mb->a,(const float*)mb->b,mb->n);result=v.u;}
  else if(mb->op==3){matmul_q8_0_range((const void*)mb->a,(const float*)mb->b,(float*)mb->n,mb->k,mb->r0,mb->r1);result=1;}
  else if(mb->op==4){gqa_attn_range(mb->a,mb->b,mb->n,mb->r0,mb->r1);result=1;}
  else if(mb->op==5)result=gemma_attention_range((GemmaRuntime*)mb->a,(unsigned)mb->b,(unsigned)mb->n,(unsigned)mb->r0,(unsigned)mb->r1);
  mb->result=result;last=req;
  __atomic_store_n(&mb->done,req,__ATOMIC_RELEASE);
 }
}
static int mailbox_call(Mailbox *mb,unsigned op,U a,U b,U n,U hz,U *result){
 unsigned req=__atomic_load_n(&mb->request,__ATOMIC_RELAXED);
 if(__atomic_load_n(&mb->done,__ATOMIC_ACQUIRE)!=req)return 0;
 mb->op=op;mb->a=a;mb->b=b;mb->n=n;
 ++req;__atomic_store_n(&mb->request,req,__ATOMIC_RELEASE);
 U start=ticks();while(__atomic_load_n(&mb->done,__ATOMIC_ACQUIRE)!=req){if(ticks()-start>=hz*10)return 0;idle();}
 *result=mb->result;return 1;
}
static int mailbox_test(void){
 if(online_cores==1){msg("[SKIP] Mailbox: no AP online\r\n");return 1;}
 U hz=timer_hz(),r;if(!hz)return 0;
 for(unsigned slot=0;slot<online_cores-1;slot++){Mailbox *mb=&mailboxes[slot];
 if(!mailbox_call(mb,1,0x100000000ULL,42,0,hz,&r)||r!=0x10000002aULL)return 0;
 field("AP integer result: ",r);msg("[PASS] AP mailbox integer job\r\n");
 for(unsigned i=0;i<32;i++){work_a[i]=2.0f;work_b[i]=3.0f;}
 if(!mailbox_call(mb,2,(U)work_a,(U)work_b,32,hz,&r)||r!=0x43400000)return 0;
 field("AP dot FP32 bits: ",r);msg("[PASS] AP mailbox NASM AVX2 dot\r\n");
 for(unsigned i=0;i<256;i++){
  work_a[0]=(float)i;work_b[0]=3.0f;
  union {float f;unsigned u;} expected;expected.f=186.0f+3.0f*(float)i;
  if(!mailbox_call(mb,1,i,0x100000000ULL,0,hz,&r)||r!=0x100000000ULL+i)return 0;
  if(!mailbox_call(mb,2,(U)work_a,(U)work_b,32,hz,&r)||r!=expected.u)return 0;
 }
 field("Mailbox completed jobs: ",__atomic_load_n(&mb->done,__ATOMIC_ACQUIRE));
 msg("[PASS] AP mailbox repeated dispatch and synchronization\r\n");}return 1;
}
static void ap_main(void){
 unsigned slot=__atomic_load_n(&startup_slot,__ATOMIC_ACQUIRE);
 if(slot>=3)for(;;)idle();
 __atomic_store_n(&aps[slot].state,3,__ATOMIC_RELEASE);
 DTR gd={sizeof(gdt)-1,(U)gdt},id={sizeof(idt)-1,(U)idt};install_tables(&gd,&id);
 unsigned a,b,c,d;cpuid(1,0,&a,&b,&c,&d);
 U rsp;__asm__ volatile("mov %%rsp,%0":"=r"(rsp));
 int ok=(b>>24)==aps[slot].id&&rsp<aps[slot].stack_top&&rsp>=aps[slot].stack_top-65536&&cpu_init();
 if(ok){ap_irq_init();__atomic_store_n(&is_awake[slot],1,__ATOMIC_RELEASE);}
 __atomic_store_n(&aps[slot].state,ok?1:2,__ATOMIC_RELEASE);
 if(ok){ap_worker(&mailboxes[slot]);}for(;;)idle();
}
static int smp_probe(BOOTINFO *bi){
 unsigned a,b,c,d;cpuid(1,0,&a,&b,&c,&d);if(!(d&(1<<9)))return 0;
 __asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(0x1b));U msr=((U)d<<32)|a;
 if(!(msr&0x800)||(msr&0x400)||(msr&0x000ffffffffff000ULL)!=0xfee00000ULL)return 0;
 lapic=(void*)0xfee00000;unsigned bsp=lapic[0x20/4]>>24;field("BSP APIC ID: ",bsp);
 unsigned char *m=madt(bi->rsdp);if(!m){msg("[FAIL] ACPI MADT lookup\r\n");return 0;}unsigned count=0,targets[3],nt=0;unsigned char seen[256]={0};
 U n=acpi32(m+4);for(U i=44;i<n;){if(n-i<2||m[i+1]<2||m[i+1]>n-i)return 0;unsigned len=m[i+1],id=256,flags=0;if(m[i]==0&&len>=8){id=m[i+3];flags=acpi32(m+i+4);}if(m[i]==9&&len>=16){id=acpi32(m+i+4);flags=acpi32(m+i+8);}if((flags&1)&&id<256&&!seen[id]){seen[id]=1;count++;field("MADT CPU APIC ID: ",id);if(id!=bsp&&nt<3)targets[nt++]=id;}i+=len;}
 field("Detected xAPIC CPUs: ",count);if(!seen[bsp])return 0;if(!nt){msg("[SKIP] No additional enabled CPU\r\n");return 1;}
 U size=(U)ap_blob_end-(U)ap_blob_start;if(bi->ap_page!=0x8000||size>4096||bi->kernel_cr3>0xffffffffULL){msg("[FAIL] AP trampoline reservation\r\n");return 0;}
 ap_irq_gate(0xf1,ap_wake_irq);ap_irq_gate(0xff,ap_spurious_irq);
 U hz=timer_hz();if(!hz)return 0;
 for(unsigned slot=0;slot<nt;slot++){unsigned target=targets[slot];void *stack=allocate(65536,4096);if(!stack)return 0;aps[slot].stack_top=(U)stack+65536;aps[slot].id=target;__atomic_store_n(&startup_slot,slot,__ATOMIC_RELEASE);
 unsigned char *dst=(void*)bi->ap_page;for(U i=0;i<size;i++)dst[i]=ap_blob_start[i];
 *(U*)(dst+(ap_mail_cr3-ap_blob_start))=bi->kernel_cr3;*(U*)(dst+(ap_mail_stack-ap_blob_start))=aps[slot].stack_top;*(U*)(dst+(ap_mail_entry-ap_blob_start))=(U)ap_main;
 __atomic_thread_fence(__ATOMIC_SEQ_CST);lapic[0xf0/4]|=0x1ff;
 field("Starting APIC ID: ",target);if(!ipi(target,0x4500))return 0;delay_ticks(hz,10000);if(!ipi(target,0x4608))return 0;delay_ticks(hz,200);
 if(!__atomic_load_n(&aps[slot].state,__ATOMIC_ACQUIRE)&&!ipi(target,0x4608))return 0;
 U start=ticks();while(ticks()-start<hz*5){unsigned state=__atomic_load_n(&aps[slot].state,__ATOMIC_ACQUIRE);if(state==1||state==2)break;idle();}
 if(__atomic_load_n(&aps[slot].state,__ATOMIC_ACQUIRE)!=1)return 0;field("Online APIC ID: ",target);msg("[PASS] AP startup and SIMD initialization\r\n");online_cores++;}
 field("Online CPUs: ",online_cores);return 1;
}

/* Quantize once on BSP; both cores read the shared quantized vector.
 * Each core writes disjoint output rows. No inference dispatch change. */
static unsigned char mm_w[17][136] __attribute__((aligned(64)));
static float mm_x[128] __attribute__((aligned(64))),mm_ref[17],mm_out[17];
static int ap_available(void){return online_cores>1;}
/* Partition into disjoint contiguous ranges; publish all jobs before BSP work. */
static int dispatch_ranges(unsigned op,U a,U b,U n,U k,U total,U hz){
 unsigned cores=inference_cores;if(cores>total)cores=(unsigned)total;
 if(!hz||cores<2||cores>online_cores)return 0;
 publish_cores();
 unsigned req[3];
 for(unsigned i=0;i<cores-1;i++){
  Mailbox *mb=&mailboxes[i];req[i]=__atomic_load_n(&mb->request,__ATOMIC_RELAXED);
  if(__atomic_load_n(&mb->done,__ATOMIC_ACQUIRE)!=req[i])return 0;
 }
 U start=ticks();
 for(unsigned i=0;i<cores-1;i++){
  Mailbox *mb=&mailboxes[i];mb->op=op;mb->a=a;mb->b=b;mb->n=n;mb->k=k;
  mb->r0=total*(i+1)/cores;mb->r1=total*(i+2)/cores;
  ++req[i];__atomic_store_n(&mb->request,req[i],__ATOMIC_RELEASE);
 }
 int bsp_ok=1;
 U published=profiling?ticks():0;
 if(op==3)matmul_q8_0_range((const void*)a,(const float*)b,(float*)n,k,0,total/cores);
 else if(op==4)gqa_attn_range(a,b,n,0,total/cores);
 else if(op==5)bsp_ok=gemma_attention_range((GemmaRuntime*)a,(unsigned)b,(unsigned)n,0,(unsigned)(total/cores));
 U computed=profiling?ticks():0;
 for(unsigned i=0;i<cores-1;i++){
  Mailbox *mb=&mailboxes[i];while(__atomic_load_n(&mb->done,__ATOMIC_ACQUIRE)!=req[i]){if(ticks()-start>=hz*10)return 0;idle();}
  if(mb->result!=1)bsp_ok=0;
 }
 if(profiling){U end=ticks();Profile *p=&profiles[op!=3];p->jobs++;p->publish+=published-start;p->compute+=computed-published;p->wait+=end-computed;p->total+=end-start;}
 return bsp_ok;
}
static int parallel_matmul(const void *w,const float *x,float *out,U m,U k,U hz){return dispatch_ranges(3,(U)w,(U)x,(U)out,k,m,hz);}
static int parallel_test(void){
 if(!ap_available()){msg("[SKIP] Parallel matmul: no AP online\r\n");return 1;}
 U hz=timer_hz();if(!hz)return 0;
 for(inference_cores=2;inference_cores<=online_cores;inference_cores++){
 for(unsigned trial=0;trial<32;trial++){
  U m=2+trial%16;
  for(unsigned j=0;j<128;j++)mm_x[j]=(float)((int)((j+trial)%23)-11)/8.0f;
  for(unsigned i=0;i<17;i++){for(unsigned j=0;j<128;j++)mm_w[i][j]=(unsigned char)((int)((i*7+j*3+trial)%31)-15);for(unsigned j=128;j<136;j+=2){mm_w[i][j]=0;mm_w[i][j+1]=0x38;}mm_out[i]=123456.0f;}
  quantize_x_q8_0(mm_x,128);matmul_q8_0_range(mm_w,mm_x,mm_ref,128,0,m);
  if(!parallel_matmul(mm_w,mm_x,mm_out,m,128,hz))return 0;
  for(U i=0;i<m;i++){union{float f;unsigned u;} a,b;a.f=mm_ref[i];b.f=mm_out[i];if(a.u!=b.u||(a.u&0x7f800000)==0x7f800000)return 0;}
  for(U i=m;i<17;i++)if(mm_out[i]!=123456.0f)return 0;
 }
 field("Parallel matmul trials: ",32);field("Test cores: ",inference_cores);
 msg("[PASS] Parallel Q8_0 matmul bitwise comparison\r\n");}inference_cores=1;return 1;
}

/* Each head owns its score scratch and output; Q and KV are read-only.
 * Wait for AP before transformer advances or reuses any buffer. */
static int parallel_attention(U base,U pos,U scale,U heads,U hz){return dispatch_ranges(4,base,pos,scale,0,heads,hz);}
static void ap_counts(void){for(unsigned i=0;i<online_cores-1;i++){field("APIC ID: ",aps[i].id);field("AP completed jobs: ",__atomic_load_n(&mailboxes[i].done,__ATOMIC_ACQUIRE));}}

/* No IPI per matmul: transition only at inference boundaries. */
static int ap_set_awake(unsigned cores){
 if(!cores||cores>online_cores)return 0;
 U hz=timer_hz(),start=ticks();if(!hz)return 0;
 for(unsigned i=0;i<online_cores-1;i++){
  unsigned want=i+1<cores;
  if(__atomic_load_n(&mailboxes[i].request,__ATOMIC_ACQUIRE)!=__atomic_load_n(&mailboxes[i].done,__ATOMIC_ACQUIRE))return 0;
  unsigned old=__atomic_exchange_n(&want_awake[i],want,__ATOMIC_ACQ_REL);
  if(want&&!old&&!ipi(aps[i].id,0xf1))return 0;
 }
 for(unsigned i=0;i<online_cores-1;i++)while(__atomic_load_n(&is_awake[i],__ATOMIC_ACQUIRE)!=(i+1<cores)){
  if(ticks()-start>hz*5)return 0;idle();
 }
 __atomic_store_n(&active_cores,cores,__ATOMIC_RELEASE);
 field("AP active cores (including BSP): ",cores);field("AP transition microseconds: ",(ticks()-start)*1000000/hz);return 1;
}
static int ap_idle_test(void){
 U hz=timer_hz(),r;if(!hz)return 0;
 for(unsigned trial=0;trial<3;trial++){
  if(!ap_set_awake(1))return 0;
  for(unsigned c=2;c<=online_cores;c++){
   if(!ap_set_awake(c))return 0;
   for(unsigned i=0;i<c-1;i++)if(!mailbox_call(&mailboxes[i],1,trial,i,0,hz,&r)||r!=trial+i)return 0;
  }
 }
 msg("[PASS] AP park/wake and mailbox regression\r\n");return 1;
}
