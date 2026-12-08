#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../04-uefi-loader/memory_manager.h"
static unsigned char *ram;
static void *access_page(pm_addr p){return p<9*1024*1024?ram+p:0;}
static void flush(pm_addr p){assert(p>=MMU_BASE);}
int main(void){static struct pm_state pm;static struct vm_manager vm;
 ram=calloc(1,9*1024*1024);assert(ram);pm_init(&pm);
 assert(pm_add(&pm,0x100000,0x400000));assert(pm_add(&pm,0x500000,0x900000));
 struct mmu m={4096,&pm,access_page,flush};assert(vm_init(&vm,&m));
 pm_addr before=pm_free_bytes(&pm),a,p,prev=0;int gap=0;
 assert(vm_alloc(&vm,5*1024*1024,4096,&a));
 for(unsigned i=0;i<1280;i++){assert(mmu_lookup(&m,a+i*4096,&p,0));if(i&&p!=prev+4096)gap=1;prev=p;ram[p]=42;}
 assert(gap);assert(vm_release(&vm,a,5*1024*1024));assert(pm_free_bytes(&pm)==before);assert(!mmu_lookup(&m,a,&p,0));free(ram);puts("PASS: 1280 mapped pages, fragmented pool, complete release");}
