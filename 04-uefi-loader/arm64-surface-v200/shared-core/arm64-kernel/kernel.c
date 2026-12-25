#include "bootinfo.h"
#include "mmu.h"
#include "../physical_memory.h"
#include "../hal/aarch64/platform.h"
#include "../hal/aarch64/numeric.h"
#include "../hal/aarch64/gemma_bridge.h"
#if BM_ARM_REAL_MODEL
#include "../arm64-model/model.h"
#endif
static struct pm_state pm;
extern char ak_vectors;
extern unsigned ak_break_test(void);
static void put(char c){
 volatile uint32_t *u=(volatile uint32_t *)(uintptr_t)AK_UART;
 for(unsigned i=0;i<10000000;i++)if(!(u[6]&32)){u[0]=(unsigned char)c;return;}
}
static void msg(const char *s){for(;*s;s++){if(*s=='\n')put('\r');put(*s);}}
static void field(const char *s,uint64_t x){msg(s);msg("0x");for(int i=60;i>=0;i-=4)put("0123456789ABCDEF"[(x>>i)&15]);msg("\n");}
static __attribute__((noreturn)) void halt(void){for(;;)arm_idle();}
static __attribute__((noreturn)) void fail(const char *s){msg("[FAIL] ARM64 independent ");msg(s);msg("\n");halt();}
__attribute__((noreturn)) void ak_kernel_fault(uint64_t esr,uint64_t elr,uint64_t far){
 field("[FAIL] ARM64 exception ESR: ",esr);field("ELR: ",elr);field("FAR: ",far);halt();
}
static uint64_t par(uint64_t a,int write){
 uint64_t t;
 if(write)__asm__ volatile("at s1e1w, %1; isb; mrs %0, PAR_EL1":"=r"(t):"r"(a):"memory");
 else __asm__ volatile("at s1e1r, %1; isb; mrs %0, PAR_EL1":"=r"(t):"r"(a):"memory");
 return t;
}
static int check_page(uint64_t a){
 if(a%AK_PAGE)return 0;
 uint64_t p=par(a,0);if((p&1)||(p&AK_ADDR_MASK)!=a)return 0;
 p=par(a,1);if((p&1)||(p&AK_ADDR_MASK)!=a)return 0;
 volatile uint64_t *q=(volatile uint64_t *)(uintptr_t)a;
 for(unsigned i=0;i<512;i++)q[i]=0xf00d123400000000ULL+i;
 for(unsigned i=0;i<512;i++)if(q[i]!=0xf00d123400000000ULL+i)return 0;
 for(unsigned i=0;i<512;i++)q[i]=0;
 return 1;
}
static int map_inventory(const struct ak_bootinfo *b){
 if(!b->map_bytes||b->map_bytes>AK_MAP_CAP||b->desc_bytes<40||b->desc_bytes%8||b->map_bytes%b->desc_bytes)return 0;
 pm_init(&pm);
 for(uint64_t off=0;off<b->map_bytes;off+=b->desc_bytes){
  const unsigned char *d=(const unsigned char *)(uintptr_t)(b->map_base+off);
  uint64_t a=ak_rd(d+8,8),pages=ak_rd(d+24,8);
  if(ak_rd(d,4)!=7||!pages)continue;
  if(a%4096||pages>(UINT64_MAX-a)/4096)return 0;
  uint64_t end=a+pages*4096;if(a<0x100000)a=0x100000;
  if(a<end&&!pm_add(&pm,a,end))return 0;
 }
 struct pm_stats st;pm_get_stats(&pm,&st);
 field("Conventional above 4GiB bytes: ",st.high_bytes);
 field("Conventional below 4GiB bytes: ",st.low_bytes);
 pm_addr p,old=pm_free_bytes(&pm);
 if(!pm_alloc(&pm,1,4096,&p)||!pm_release(&pm,p,1)||pm_free_bytes(&pm)!=old)return 0;
 return 1;
}
__attribute__((noreturn)) void ak_kernel_main(const struct ak_bootinfo *b){
 msg("[PASS] ARM64 independent ELF entry after ExitBootServices\n");
 if(!b||b->magic!=AK_MAGIC||b->version!=AK_BOOT_VERSION||b->size!=sizeof *b)fail("BootInfo");
 uint64_t root,tcr,mair,vbar;__asm__ volatile("mrs %0, TTBR0_EL1":"=r"(root));
 __asm__ volatile("mrs %0,TCR_EL1":"=r"(tcr));__asm__ volatile("mrs %0,MAIR_EL1":"=r"(mair));__asm__ volatile("mrs %0,VBAR_EL1":"=r"(vbar));
 field("Firmware TTBR0: ",b->oldroot);field("Active TTBR0: ",root);field("VBAR_EL1: ",vbar);
 if((root&AK_ADDR_MASK)!=b->root||(b->oldroot&AK_ADDR_MASK)==b->root||tcr!=b->tcr||mair!=b->mair||
    vbar!=(uint64_t)(uintptr_t)&ak_vectors||(vbar&2047))fail("TTBR0/VBAR readback");
 msg("[PASS] ARM64 independent TTBR0/VBAR active\n");
 struct ak_mmu view={0};view.base=b->root;view.capacity=b->table_pages;view.used=b->table_used;
 unsigned bits=64-(unsigned)(tcr&63);if(bits<32||bits>48||!view.used||view.used>view.capacity)fail("table geometry");
 view.limit=1ULL<<bits;view.start=bits>39?0:1;
 uint64_t ep=ak_lookup(&view,b->entry);
 if(!ep||!(ep&(1ULL<<7))||(ep&(1ULL<<53))||!(par(b->entry,1)&1)||
    (par(b->entry,0)&1)||!(par(0x20000000ULL,0)&1))fail("page protections");
 msg("[PASS] ARM64 RX code, unmapped VA and hardware translation\n");
 if(!ak_break_test())fail("BRK recovery");
 msg("[PASS] ARM64 independent exception vector / BRK recovery\n");
 if(!map_inventory(b)||!check_page(b->scratch))fail("owned memory");
 msg("[PASS] ARM64 independent owned-page read/write\n");
 if(b->high_scratch){
  field("High owned scratch: ",b->high_scratch);
  if(b->high_scratch<0x100000000ULL||!check_page(b->high_scratch))fail("high page");
  msg("[PASS] ARM64 independent >4GiB owned-page read/write\n");
 }
 unsigned n=arm_numeric_selftest();if(n){field("numeric failure: ",n);fail("NEON");}
 msg("[PASS] ARM64 independent NEON numeric\n");
 n=arm_gemma_math_selftest();if(n){field("math failure: ",n);fail("Gemma math");}
 n=arm_gemma_selftest();if(n){field("Gemma fixture failure: ",n);fail("Gemma synthetic");}
 field("Gemma fixture error x1e6: ",(uint64_t)(arm_gemma_fixture_error()*1000000.0f));
 msg("[PASS] ARM64 independent Gemma synthetic 2-token FAST/COMPAT forward\n");
#if BM_ARM_REAL_MODEL
 if(!(par(b->model_base,1)&1)||(par(b->model_base,0)&1)||(par(b->runtime_base,1)&1))fail("model / arena permissions");
 msg("[PASS] ARM64 model RO / arena RW hardware translation\n");
 if(!ak_model_infer(b,msg,field,put))fail("real Gemma model");
 msg("[ARM64-REAL-MODEL] PASS\n");
#endif
 msg("[ARM64-KERNEL] PASS\n");halt();
}
