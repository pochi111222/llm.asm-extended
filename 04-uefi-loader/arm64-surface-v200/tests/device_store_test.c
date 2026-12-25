#include "probe.h"
#include "mmu.h"
#define REG(x) ({uint64_t r;__asm__ volatile("mrs %0, " #x:"=r"(r));r;})
static uint64_t tables[AK_MMU_PAGES*512] __attribute__((aligned(4096)));
static void say(const char *s){while(*s){while(*(volatile unsigned*)0x09000018&32){} *(volatile unsigned*)0x09000000=(unsigned char)*s++;}}
static __attribute__((noreturn)) void finish(int ok){
 uint64_t a[2]={0x20026,ok?0:1};
 register uint64_t x0 asm("x0")=0x20;
 register uint64_t x1 asm("x1")=(uintptr_t)a;
 asm volatile("hlt #0xf000"::"r"(x0),"r"(x1):"memory");
 for(;;)asm volatile("wfe");
}
void main(void){
 struct ak_mmu m;
 const uint64_t tcr=25ULL|(1ULL<<8)|(1ULL<<10)|(3ULL<<12)|(1ULL<<23)|(2ULL<<32);
 const uint64_t mair=0xff;
 if(REG(CurrentEL)!=4||(REG(sctlr_el1)&1)||!bm_guard_ready()||
    !ak_mmu_init(&m,(uintptr_t)tables,AK_MMU_PAGES,tcr,mair)||
    !ak_map(&m,0x40000000,0x200000,AK_READ|AK_EXEC)||
    !ak_map(&m,0x40e00000,0x200000,AK_READ|AK_WRITE)||
    !ak_map(&m,0x42000000,4096,AK_READ)||
    !ak_map(&m,0x09000000,4096,AK_READ|AK_WRITE|AK_DEVICE)){
  say("FAIL GUARD TEST MAP\n");finish(0);
 }
 asm volatile("dsb sy; msr mair_el1,%0; msr tcr_el1,%1; msr ttbr0_el1,%2; isb; tlbi vmalle1; dsb sy; isb"::"r"(mair),"r"(tcr),"r"(m.base):"memory");
 uint64_t ctl=REG(sctlr_el1)|1;
 asm volatile("msr sctlr_el1,%0; isb"::"r"(ctl):"memory");
 struct fault f={0};
 uint64_t vbar=REG(vbar_el1),daif=REG(daif);
 volatile uint64_t *rw=(volatile uint64_t*)0x40f00000;
 if(bm_write64_guard(0x123456789abcdef0ULL,rw,&f)||*rw!=0x123456789abcdef0ULL||
    bm_write32_guard(0x87654321,(volatile uint32_t*)rw,&f)||(uint32_t)*rw!=0x87654321){
  say("FAIL VALID STORE\n");finish(0);
 }
 if(bm_write32_guard(1,(volatile uint32_t*)0x42000000,&f)!=1||f.esr>>26!=0x25||
    !(f.esr&(1u<<6))||f.far!=0x42000000||!f.pc||REG(vbar_el1)!=vbar||REG(daif)!=daif){
  say("FAIL 32 BIT STORE ABORT\n");finish(0);
 }
 if(bm_write64_guard(1,(volatile uint64_t*)0x42000000,&f)!=1||f.esr>>26!=0x25||
    !(f.esr&(1u<<6))||f.far!=0x42000000||!f.pc||REG(vbar_el1)!=vbar||REG(daif)!=daif){
  say("FAIL 64 BIT STORE ABORT\n");finish(0);
 }
 say("PASS 32 AND 64 BIT GUARDED STORE\n");finish(1);
}
