#include "device_io.h"
#define REG(x) ({uint64_t r;__asm__ volatile("mrs %0, " #x:"=r"(r));r;})
static int range(uint64_t a,size_t n){
 if(!n||a>UINT64_MAX-n)return 0;
 return (a>=RSC_BASE&&a+n<=RSC_BASE+RSC_SPAN)||
  (a>=QMP_BASE&&a+n<=QMP_BASE+QMP_SPAN)||
  (a>=0x00408000&&a+n<=0x00409000)||
  (a==UINT64_C(0x01f43000)&&n==4)||
  (a>=0x15000000&&a+n<=0x15100000);
}
static int admit(struct bm_device_io *c,uint64_t a,size_t n,int wr){
 if(c){c->last_address=a;c->last_write=wr;}
 if(!c||c->failed||!c->h||!c->allowed||!range(a,n)||(a&(n-1))||
    REG(CurrentEL)!=4||!bm_guard_ready()||
    (REG(ttbr0_el1)&AK_ADDR_MASK)!=c->h->mmu.base||
    !c->allowed(c->authority,a,n,wr))return 0;
 uint64_t p=ak_lookup(&c->h->mmu,a),mair=REG(mair_el1);
 unsigned attr=(mair>>(8*((p>>2)&7)))&255u;
 uint64_t mask=(p&3)==1?UINT64_C(0x0000ffffffe00000):AK_ADDR_MASK;
 if(!(p&1)||(p&mask)!=(a&mask)||!(p&(1ULL<<10))||(p&(1ULL<<6))||
    !(p&(1ULL<<53))||!(p&(1ULL<<54))||(wr&&(p&(1ULL<<7)))||
    (attr!=0&&attr!=4&&attr!=8&&attr!=12))return 0;
 return 1;
}
int bm_device_read(void *o,uint64_t a,uint32_t *v){
 struct bm_device_io *c=o;
 if(!v||!admit(c,a,4,0))return 0;
 if(bm_read32_guard(v,(const volatile uint32_t *)(uintptr_t)a,&c->fault)){c->failed=1;return 0;}
 c->last_rd_value=*v;return 1;
}
int bm_device_write(void *o,uint64_t a,uint32_t v){
 struct bm_device_io *c=o;if((a==0x00408008&&v!=0)||!admit(c,a,4,1))return 0;
 c->last_wr_address=a;c->last_wr_value=v;
 if(bm_write32_guard(v,(volatile uint32_t *)(uintptr_t)a,&c->fault)){c->failed=1;return 0;}
 __asm__ volatile("dsb sy":::"memory");return 1;
}
int bm_device_write64(void *o,uint64_t a,uint64_t v){
 struct bm_device_io *c=o;if(!admit(c,a,8,1))return 0;
 c->last_wr_address=a;c->last_wr_value=v;
 if(bm_write64_guard(v,(volatile uint64_t *)(uintptr_t)a,&c->fault)){c->failed=1;return 0;}
 __asm__ volatile("dsb sy":::"memory");return 1;
}
int bm_device_sync(void *o){struct bm_device_io *c=o;if(!c||c->failed)return 0;__asm__ volatile("dsb sy":::"memory");return 1;}
uint64_t bm_device_ticks(void *o){(void)o;return REG(cntvct_el0);}
