#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../04-uefi-loader/memory_manager.h"
static unsigned char ram[128*4096] __attribute__((aligned(4096)));
static void *access_page(pm_addr p){return p<sizeof ram?ram+p:0;}
static void flush(pm_addr p){assert(p>=MMU_BASE);}
int main(void){static struct pm_state pm;static struct vm_manager vm;
 pm_init(&pm);assert(pm_add(&pm,8192,32*4096));assert(pm_add(&pm,64*4096,100*4096));
 struct mmu m={4096,&pm,access_page,flush};assert(vm_init(&vm,&m));
 pm_addr before=pm_free_bytes(&pm),a,p,prev=0;int gap=0;
 memset(ram+8192,0xa5,30*4096);memset(ram+64*4096,0xa5,36*4096);
 assert(vm_alloc(&vm,48*4096,8192,&a));assert(!(a&8191));
 for(unsigned i=0;i<48;i++){assert(mmu_lookup(&m,a+i*4096,&p,0));if(i&&p!=prev+4096)gap=1;prev=p;for(unsigned j=0;j<4096;j++)assert(ram[p+j]==0);ram[p]=42;}
 assert(gap);assert(!vm_release(&vm,a+4096,48*4096));assert(!vm_release(&vm,a,4096));
 assert(vm_release(&vm,a,48*4096));assert(!vm_release(&vm,a,48*4096));assert(pm_free_bytes(&pm)==before);
 assert(!vm_alloc(&vm,100*4096,4096,&a));assert(!vm.failed);assert(pm_free_bytes(&pm)==before);assert(pm_free_bytes(&vm.virtual_ranges)==MMU_END-MMU_BASE);
 assert(vm_alloc(&vm,1,64,&a));assert(mmu_lookup(&m,a,&p,0)&&ram[p]==0);assert(!vm_release(&vm,a,2));assert(vm_release(&vm,a,1));assert(pm_free_bytes(&pm)==before);
 puts("PASS: fragmented backing, alignment, zeroing, invalid free, reuse, OOM rollback");return 0;}
