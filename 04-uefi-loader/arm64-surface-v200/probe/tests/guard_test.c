#include "../src/probe.h"
#define REG(x) ({uint64_t r;__asm__ volatile("mrs %0, " #x:"=r"(r));r;})
static void put(char c){while(*(volatile unsigned *)0x09000018&32){} *(volatile unsigned *)0x09000000=(unsigned char)c;}
static void say(const char *s){while(*s)put(*s++);}
static __attribute__((noreturn)) void exit_test(int ok){
 uint64_t a[2]={0x20026,ok?0:1};
 register uint64_t x0 asm("x0")=0x20;
 register uint64_t x1 asm("x1")=(uintptr_t)a;
 asm volatile("hlt #0xf000"::"r"(x0),"r"(x1):"memory");
 for(;;)asm volatile("wfe");
}
static void fail(const char *s){say(s);exit_test(0);}
void main(void){
 say("C MAIN\n");
 if(REG(CurrentEL)!=4)fail("FAIL EL\n");
 if(!bm_guard_ready())fail("FAIL VECTOR ALIGN\n");
 say("D VECTOR ALIGN\n");
 uint64_t vbar=REG(vbar_el1),daif=REG(daif);
 char in[4]={'B','M','6','7'},out[4]={0};struct fault f={0};
 say("E COPY BEGIN\n");
 if(bm_copy_guard(out,in,4,&f)||REG(vbar_el1)!=vbar||REG(daif)!=daif)fail("FAIL copy or restore\n");
 for(unsigned i=0;i<4;i++)if(in[i]!=out[i])fail("FAIL copy bytes\n");
 say("F COPY PASS\n");
 uint32_t word=0x674abcde,got=0;
 if(bm_read32_guard(&got,&word,&f)||word!=got||REG(vbar_el1)!=vbar||REG(daif)!=daif)fail("FAIL 32-bit load\n");
 say("PASS READ32\n");
 uint64_t r[8]={0};
 say("G UDF BEGIN\n");
 if(bm_smc_guard(r,&f)!=1||f.esr>>26!=0||!f.pc||REG(vbar_el1)!=vbar||REG(daif)!=daif)fail("FAIL exception or restore\n");
 say("H UDF PASS\n");
 say("PASS GUARD COPY AND SIMULATED UNDEFINED FAULT\n");exit_test(1);
}
