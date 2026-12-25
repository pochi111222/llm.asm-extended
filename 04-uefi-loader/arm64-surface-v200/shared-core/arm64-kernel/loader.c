#include "../arm64/uefi.h"
#include "../hal/aarch64/platform.h"
#include "bootinfo.h"
#include "elf.h"
#include "mmu.h"
#include "embedded_kernel.h"
#if BM_ARM_REAL_MODEL
#include "../arm64-model/model.h"
#endif
static struct efi_out *con;
static const char *volatile banner="asm-llm OS Extended v2.0 ARM64 independent kernel";
static struct ak_bootinfo *bi;
static struct ak_mmu mmu;
static uint64_t reserved[12],length[12];
static unsigned nres;
extern __attribute__((noreturn)) void ak_switch(uint64_t,uint64_t,uint64_t,struct ak_bootinfo *);
extern char ak_switch_end;
static void put(char c){Char16 s[2]={(Char16)(unsigned char)c,0};con->print(con,s);}
static void msg(const char *s){for(;*s;s++){if(*s=='\n')put('\r');put(*s);}}
static void field(const char *s,uint64_t x){msg(s);msg("0x");for(int i=60;i>=0;i-=4)put("0123456789ABCDEF"[(x>>i)&15]);msg("\n");}
static void uart(char c){
 volatile uint32_t *u=(volatile uint32_t *)(uintptr_t)AK_UART;
 for(unsigned i=0;i<1000000;i++)if(!(u[6]&32)){u[0]=(unsigned char)c;return;}
}
static __attribute__((noreturn)) void fatal_post(void){
 const char *s="[FAIL] ARM64 independent ExitBootServices\r\n";
 for(;*s;s++)uart(*s);
 for(;;)arm_idle();
}
static int alloc(struct efi_bs *bs,uint64_t pages,uint64_t *a){
 if(!pages||nres>=12||bs->alloc(0,2,pages,a))return 0;
 reserved[nres]=*a;length[nres++]=pages;
 unsigned char *p=(unsigned char *)(uintptr_t)*a;
 for(uint64_t i=0;i<pages*AK_PAGE;i++)p[i]=0;
 return 1;
}
static void cleanup(struct efi_bs *bs){while(nres){--nres;bs->free(reserved[nres],length[nres]);}}
static EStatus readmap(struct efi_bs *bs){
 bi->map_bytes=AK_MAP_CAP;uint32_t v=0;
 EStatus rc=bs->map(&bi->map_bytes,(void *)(uintptr_t)bi->map_base,&bi->map_key,&bi->desc_bytes,&v);
 bi->desc_version=v;
 if(rc)return rc;
 if(bi->desc_bytes<40||bi->desc_bytes%8||!bi->map_bytes||bi->map_bytes>AK_MAP_CAP||bi->map_bytes%bi->desc_bytes)return EFI_DEVICE_ERROR;
 return 0;
}
static int high_page(struct efi_bs *bs){
 if(readmap(bs))return 0;
 int found=0;
 for(uint64_t i=0;i<bi->map_bytes;i+=bi->desc_bytes){
  const unsigned char *p=(const unsigned char *)(uintptr_t)(bi->map_base+i);
  if(ak_rd(p,4)!=7)continue;
  uint64_t a=ak_rd(p+8,8),pages=ak_rd(p+24,8);
  if(a%AK_PAGE||pages>(UINT64_MAX-a)/AK_PAGE)return 0;
  uint64_t end=a+pages*AK_PAGE;
  if(a<0x100000000ULL)a=0x100000000ULL;
  if(a>=end||a>=mmu.limit||nres>=12)continue;
  found=1;
  if(!bs->alloc(2,2,1,&a)){
   reserved[nres]=a;length[nres++]=1;bi->high_scratch=a;return 1;
  }
 }
 return !found;
}
static void clean(uint64_t a,uint64_t n){
 uint64_t ctr;__asm__ volatile("mrs %0, CTR_EL0":"=r"(ctr));
 uint64_t line=4ULL<<((ctr>>16)&15);
 for(uint64_t p=a&~(line-1);p<a+n;p+=line)__asm__ volatile("dc cvac, %0"::"r"(p):"memory");
 __asm__ volatile("dsb ish":::"memory");
}
EStatus efi_main(Handle image,struct efi_st *st){
 if(!st||!st->out||!st->bs)return EFI_INVALID_PARAMETER;
 con=st->out;struct efi_bs *bs=st->bs;msg(banner);msg("\nQEMU VIRT ONLY - DO NOT USE ON PHYSICAL HARDWARE\n");
 uint64_t tcr,mair,oldroot,sctlr;
 if((arm_current_el()>>2)!=1){msg("[FAIL] ARM64 loader requires EL1\n");return EFI_DEVICE_ERROR;}
 __asm__ volatile("mrs %0, TCR_EL1":"=r"(tcr));__asm__ volatile("mrs %0, MAIR_EL1":"=r"(mair));
 __asm__ volatile("mrs %0, TTBR0_EL1":"=r"(oldroot));__asm__ volatile("mrs %0, SCTLR_EL1":"=r"(sctlr));
 field("Firmware TCR_EL1: ",tcr);field("Firmware MAIR_EL1: ",mair);field("Firmware TTBR0_EL1: ",oldroot);
 if(!(sctlr&1)){msg("[FAIL] ARM64 firmware MMU not enabled\n");return EFI_DEVICE_ERROR;}
 uint64_t handoff;
 struct ak_elf e;
 if(!ak_elf_parse(ak_embedded_kernel,sizeof ak_embedded_kernel,&e)){msg("[FAIL] ARM64 embedded ELF invalid\n");return EFI_DEVICE_ERROR;}
 if(!alloc(bs,1,&handoff))goto fail;
 bi=(struct ak_bootinfo *)(uintptr_t)handoff;
 bi->magic=AK_MAGIC;bi->version=AK_BOOT_VERSION;bi->size=sizeof *bi;bi->tcr=tcr;bi->mair=mair;bi->oldroot=oldroot;
 bi->image_bytes=e.span;bi->stack_bytes=AK_STACK_BYTES;bi->table_pages=AK_MMU_PAGES;
 if(!alloc(bs,e.span/AK_PAGE,&bi->image_base)||
    !alloc(bs,AK_STACK_BYTES/AK_PAGE,&bi->stack_base)||
    !alloc(bs,AK_MAP_CAP/AK_PAGE,&bi->map_base)||
    !alloc(bs,1,&bi->scratch)||!alloc(bs,AK_MMU_PAGES,&bi->root))goto fail;
 if((oldroot&AK_ADDR_MASK)==bi->root||!ak_mmu_init(&mmu,bi->root,AK_MMU_PAGES,tcr,mair))goto fail;
#if BM_ARM_REAL_MODEL
 if(bs->watchdog){EStatus w=bs->watchdog(0,0,0,0);if(w&&w!=EFI_ERR(3))goto fail;}
 if(!ak_load_model(bs,bi,alloc,msg,field))goto fail;
#endif
 if(!high_page(bs))goto fail;
 for(unsigned i=0;i<e.count;i++){
  const struct ak_seg *s=&e.seg[i];
  unsigned char *dst=(unsigned char *)(uintptr_t)(bi->image_base+s->va);
  for(uint64_t j=0;j<s->filesz;j++)dst[j]=ak_embedded_kernel[s->offset+j];
  unsigned perm=AK_READ|((s->flags&2)?AK_WRITE:0)|((s->flags&1)?AK_EXEC:0);
  if(!ak_map(&mmu,bi->image_base+s->va,s->pages*AK_PAGE,perm))goto fail;
 }
 bi->entry=bi->image_base+e.entry;
 uint64_t sw=(uint64_t)(uintptr_t)ak_switch&~(AK_PAGE-1);
 uint64_t end=((uint64_t)(uintptr_t)&ak_switch_end+AK_PAGE-1)&~(AK_PAGE-1);
 if(end<=sw||!ak_map(&mmu,sw,end-sw,AK_READ|AK_EXEC)||
    !ak_map(&mmu,bi->stack_base,AK_STACK_BYTES,AK_READ|AK_WRITE)||
    !ak_map(&mmu,handoff,AK_PAGE,AK_READ)||
    !ak_map(&mmu,bi->map_base,AK_MAP_CAP,AK_READ)||
    !ak_map(&mmu,bi->root,AK_MMU_PAGES*AK_PAGE,AK_READ|AK_WRITE)||
    !ak_map(&mmu,bi->scratch,AK_PAGE,AK_READ|AK_WRITE)||
    (bi->high_scratch&&!ak_map(&mmu,bi->high_scratch,AK_PAGE,AK_READ|AK_WRITE))||
    !ak_map(&mmu,AK_UART,AK_PAGE,AK_READ|AK_WRITE|AK_DEVICE))goto fail;
#if BM_ARM_REAL_MODEL
 if(!ak_map(&mmu,bi->model_base,bi->model_pages*AK_PAGE,AK_READ)||
    !ak_map(&mmu,bi->runtime_base,bi->runtime_bytes,AK_READ|AK_WRITE)||
    !ak_map(&mmu,bi->tokenizer_base,bi->tokenizer_bytes,AK_READ|AK_WRITE))goto fail;
#endif
 bi->table_used=mmu.used;
 field("Independent ELF base: ",bi->image_base);field("Independent ELF entry: ",bi->entry);
 field("New TTBR0 root: ",bi->root);field("Table pages used: ",bi->table_used);field("High scratch: ",bi->high_scratch);
 msg("[PASS] ARM64 ELF loaded / private identity map prepared\n");
 clean(bi->image_base,bi->image_bytes);clean(bi->root,bi->table_pages*AK_PAGE);
 __asm__ volatile("ic iallu; dsb ish; isb":::"memory");
 msg("ARM64 independent kernel ExitBootServices\n");
 for(unsigned i=0;i<4;i++){
  EStatus rc=readmap(bs);if(rc)break;
  clean(bi->map_base,bi->map_bytes);clean(handoff,AK_PAGE);
  rc=bs->exit_boot(image,bi->map_key);
  if(!rc)ak_switch(bi->root,bi->stack_base+AK_STACK_BYTES,bi->entry,bi);
  if(rc!=EFI_INVALID_PARAMETER)break;
 }
 fatal_post();
 fail:msg("[FAIL] ARM64 ELF allocation / page-table preparation\n");cleanup(bs);return EFI_DEVICE_ERROR;
}
