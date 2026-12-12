#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/model_memory.h"
#include "../04-uefi-loader/physical_memory.h"
struct desc {unsigned type,pad;pm_addr phys,virt,pages,attr;};
_Static_assert(sizeof(struct desc)==40,"descriptor layout");
static void placement(void){
 struct model_memory_plan p;
 struct desc d[]={{7,0,0x80000000,0,0x10000,0},{7,0,0x100000000ULL,0,0x100000,0},{7,0,0x240000000ULL,0,0x180000,0}};
 assert(model_memory_plan(d,sizeof d,sizeof d[0],4157245760ULL,&p));
 assert(p.address==MODEL_HIGH&&p.pages*4096==((4157245760ULL+4095)&~4095ULL)&&p.largest==0x180000000ULL&&p.total==0x280000000ULL);
 /* >4 GiB selects next extent; never truncates size to uint32. */
 assert(model_memory_plan(d,sizeof d,sizeof d[0],0x100000001ULL,&p));
 assert(p.address==0x240000000ULL&&p.pages==0x100001);
 assert(model_memory_plan(d,sizeof d,sizeof d[0],0x180000001ULL,&p)&&!p.address);
 assert(!model_memory_plan(d,sizeof d-1,sizeof d[0],128,&p));
 assert(!model_memory_plan(d,sizeof d,0,128,&p));
 assert(!model_memory_plan(d,sizeof d,41,128,&p));
 assert(!model_memory_plan(d,sizeof d,sizeof d[0],MODEL_MAX_BYTES+1,&p));
 d[2].phys=MODEL_LIMIT-4096;d[2].pages=2;
 assert(model_memory_plan(d,sizeof d,sizeof d[0],0x100000001ULL,&p)&&!p.address&&p.total==0x100001000ULL);
 d[2].phys=MODEL_HIGH+4096;d[2].pages=1;d[2].type=0;
 assert(!model_memory_plan(d,sizeof d,sizeof d[0],128,&p));
 d[2].phys=0xfffffffffffff000ULL;d[2].pages=2;
 assert(!model_memory_plan(d,sizeof d,sizeof d[0],128,&p));
 struct desc cross={7,0,MODEL_HIGH-4096,0,2,0};
 assert(model_memory_plan(&cross,sizeof cross,sizeof cross,4096,&p)&&p.address==MODEL_HIGH&&p.total==4096);
 assert(model_memory_plan(&cross,sizeof cross,sizeof cross,4097,&p)&&!p.address);
 puts("PASS: model memory plan / 4GiB file boundary / identity ceiling / reserved overlap / malformed map");
}
static void fragments(void){
 static struct pm_state s;struct pm_stats st;pm_addr a=0,n=0;
 pm_init(&s);assert(pm_add(&s,0xfffc0000ULL,0x100000000ULL));
 assert(pm_add(&s,0x100010000ULL,0x100010000ULL+63*4096));
 pm_get_stats(&s,&st);assert(st.low_bytes==64*4096&&st.high_bytes==63*4096&&st.largest_bytes==64*4096&&st.free_extents==2);
 assert(pm_alloc_up_to(&s,100,4096,&a,&n)&&n==64&&a==0xfffc0000ULL);
 pm_addr b,m;assert(pm_alloc_up_to(&s,100,4096,&b,&m)&&m==63&&b==0x100010000ULL);
 pm_addr x=123,y=456;assert(!pm_alloc_up_to(&s,1,4096,&x,&y)&&x==123&&y==456);
 assert(pm_release(&s,a,n)&&pm_release(&s,b,m));assert(pm_free_bytes(&s)==127*4096);
 assert(pm_alloc_up_to(&s,2,4096,&a,&n)&&n==2&&a==0x100010000ULL);assert(pm_release(&s,a,n));
 assert(!pm_alloc_up_to(&s,~0ULL,4096,&a,&n));assert(!pm_alloc_up_to(&s,1,3,&a,&n));
 pm_init(&s);assert(pm_add(&s,MODEL_HIGH-4096,MODEL_HIGH+4096));pm_get_stats(&s,&st);assert(st.low_bytes==4096&&st.high_bytes==4096&&st.largest_bytes==8192);
 puts("PASS: full request preference / largest fragment fallback / exact release / 4GiB accounting / OOM unchanged");
}
int main(void){placement();fragments();return 0;}
