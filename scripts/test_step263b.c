#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/identity_plan.h"
#include "../04-uefi-loader/model_memory.h"
#include "../04-uefi-loader/hal/hal_mmu.h"
struct desc {unsigned type,pad;pm_addr phys,virt,pages,attr;};
static _Alignas(4096) unsigned long long tables[130*512];
static unsigned long long leaf(pm_addr a){return tables[(2+a/ID_GIB)*512+(a/0x200000)%512];}
static void plan(void){
 const unsigned sizes[]={4,8,16,32,64,128};
 for(unsigned i=0;i<sizeof sizes/sizeof sizes[0];i++){
  unsigned long long limit=0,ram=sizes[i]*ID_GIB;
  /* Simulate 2 GiB low RAM and a 2 GiB PCI hole. */
  struct desc d[]={{7,0,0x100000,0,(2*ID_GIB-0x100000)/4096,0},{7,0,ID_MIN,0,(ram-2*ID_GIB)/4096,0},{11,0,0x8000000000ULL,0,512,0}};
  assert(id_plan(d,sizeof d,sizeof d[0],ID_CAP,&limit));
  unsigned long long expect=ram+2*ID_GIB;if(expect>ID_CAP)expect=ID_CAP;
  assert(limit==expect&&id_pages(limit)==2+limit/ID_GIB);
  unsigned pages=id_pages(limit);for(unsigned j=0;j<130*512;j++)tables[j]=~0ULL;
  assert(id_build(tables,0x100000,limit,pages));
  assert(tables[0]==0x101003&&tables[1]==0&&tables[512]==0x102003&&tables[512+limit/ID_GIB]==0);
  assert(leaf(0)==0x83&&leaf(0xfe000000)==0xfe00009bULL);
  assert(leaf(0x81000000)==0x81000083ULL);
  assert(leaf(limit-0x200000)==((limit-0x200000)|0x83));
  if(pages<130)assert(tables[pages*512]==~0ULL);
  assert(!id_build(tables,0xfffff000,limit,pages));assert(!id_build(tables,0x100000,limit,pages-1));
  assert(id_span(limit,limit-4096,4096)&&!id_span(limit,limit-4096,4097));
  printf("PASS: %u GiB simulated RAM => %llu GiB identity, %u table pages\n",sizes[i],limit/ID_GIB,pages);
 }
 struct desc bad={7,0,0xfffffffffffff000ULL,0,2,0};unsigned long long n=99;
 assert(!id_plan(&bad,sizeof bad,sizeof bad,ID_CAP,&n)&&n==99);
 bad.phys=ID_MIN+1;assert(!id_plan(&bad,sizeof bad,sizeof bad,ID_CAP,&n));
 bad.phys=ID_MIN;bad.pages=1;assert(!id_plan(&bad,sizeof bad-1,sizeof bad,ID_CAP,&n));
 assert(id_cpu_cap(32)==ID_MIN&&id_cpu_cap(36)==64*ID_GIB&&id_cpu_cap(40)==ID_CAP&&!id_cpu_cap(31)&&!id_cpu_cap(53));
 struct desc model={7,0,32*ID_GIB,0,2*ID_GIB/4096,0};struct model_memory_plan p;
 assert(model_memory_plan_bounded(&model,sizeof model,sizeof model,ID_GIB,ID_CAP,&p)&&p.address==32*ID_GIB);
 assert(model_memory_plan_bounded(&model,sizeof model,sizeof model,ID_GIB,ID_LEGACY,&p)&&!p.address);
 assert(!model_memory_plan_bounded(&model,sizeof model,sizeof model,MODEL_MAX_BYTES+1,ID_CAP,&p));
 puts("PASS: CPU physical width, malformed maps, placement above 16 GiB, unchanged model file limit");
}
static unsigned char ram[64*4096] __attribute__((aligned(4096)));
static void *access(pm_addr p){return p<sizeof ram?ram+p:0;}
static void flush(pm_addr p){assert(p>=MMU_BASE&&p<MMIO_END);}
static void alias(void){static struct pm_state s;pm_init(&s);assert(pm_add(&s,8192,sizeof ram));
 struct mmu m={4096,&s,access,flush};pm_addr p=32*ID_GIB,q=0;
 assert(x86_identity_set_limit(64*ID_GIB));assert(x86_identity_access(p)==(void*)p);
 assert(!x86_identity_access(64*ID_GIB));assert(!mmu_map_device(&m,MMIO_BASE,p));
 assert(!x86_identity_set_limit(ID_CAP+ID_GIB));assert(!mmu_map_device(&m,MMIO_BASE,p));
 assert(mmu_map_device(&m,MMIO_BASE,64*ID_GIB));assert(mmu_unmap(&m,MMIO_BASE,&q)&&q==64*ID_GIB);
 assert(x86_identity_set_limit(6*ID_GIB));assert(!x86_identity_access(6*ID_GIB));
 assert(mmu_map_device(&m,MMIO_BASE,p));assert(mmu_unmap(&m,MMIO_BASE,&q)&&q==p);
 assert(pm_free_bytes(&s)==sizeof ram-8192);
 puts("PASS: runtime identity limit, device alias rejection, mapping release");
}
static void *identity_tables(pm_addr p){return p>=0x100000&&p-0x100000<sizeof tables?(unsigned char*)tables+(p-0x100000):0;}
static void uc(void){static struct pm_state s;pm_init(&s);
 assert(x86_identity_set_limit(66*ID_GIB));assert(id_build(tables,0x100000,66*ID_GIB,id_pages(66*ID_GIB)));
 struct mmu m={0x100000,&s,identity_tables,flush};
 pm_addr q=0x81080000ULL;
 assert(!mmu_identity_device(&m,q,0x20000));
 tables[(2+q/ID_GIB)*512+(q/0x200000)%512]|=24;
 assert(mmu_identity_device(&m,q,0x20000));
 assert(mmu_identity_device(&m,0xfe000000,0x20000));
 assert(!mmu_identity_device(&m,66*ID_GIB,4096));
 assert(pm_add(&s,q,q+4096));assert(!mmu_identity_device(&m,q,0x20000));
 puts("PASS: QEMU and legacy UC leaves, RAM overlap rejection, upper bound");
}
static void high_allocator(void){static struct pm_state s;pm_init(&s);pm_addr a=0;struct pm_stats st;
 assert(pm_add(&s,64*ID_GIB,64*ID_GIB+ID_GIB));
 assert(pm_alloc(&s,512,0x200000,&a)&&a==64*ID_GIB);
 pm_get_stats(&s,&st);assert(st.high_bytes==ID_GIB-0x200000&&st.low_bytes==0);
 assert(pm_release(&s,a,512)&&pm_free_bytes(&s)==ID_GIB);
 puts("PASS: physical extent allocation and release above 64 GiB");
}
int main(void){plan();alias();uc();high_allocator();return 0;}
