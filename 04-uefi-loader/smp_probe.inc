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
static void ap_main(void){
 __atomic_store_n(&ap_state,3,__ATOMIC_RELEASE);
 DTR gd={sizeof(gdt)-1,(U)gdt},id={sizeof(idt)-1,(U)idt};install_tables(&gd,&id);
 unsigned a,b,c,d;cpuid(1,0,&a,&b,&c,&d);ap_id=b>>24;
 U rsp;__asm__ volatile("mov %%rsp,%0":"=r"(rsp));
 int ok=ap_id==ap_expected&&rsp<ap_stack_top&&rsp>=ap_stack_top-65536&&cpu_init();
 __atomic_store_n(&ap_state,ok?1:2,__ATOMIC_RELEASE);for(;;)idle();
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
