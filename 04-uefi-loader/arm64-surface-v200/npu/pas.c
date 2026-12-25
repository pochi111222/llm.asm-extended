#include <stdint.h>
#include "../probe/src/probe.h"
/* PAS transport only. Caller must establish power, ownership, coherent
 * metadata and verified firmware placement. Never invoked automatically. */
static int64_t pas(uint32_t cmd,uint32_t info,uint32_t id,uint64_t a,uint64_t b){
 if(id!=18 && id!=37)return -100;
 uint64_t el; __asm__ volatile("mrs %0, CurrentEL":"=r"(el));
 if(el!=4)return -101;
 uint64_t r[8]={0x42000200u|cmd,info,id,a,b,0,0,0};
 for(unsigned i=0;i<16;i++){
  struct fault f={0};
  if(bm_pas_call_guard(r,&f))return -104;
  if(r[0]!=1)return r[0]?(int64_t)r[0]:(int64_t)r[1];
  r[1]=info;r[2]=id;r[3]=a;r[4]=b;r[5]=0;r[7]=0;
 }
 return -102;
}
int64_t bm_pas_init_image(uint32_t id,uint64_t metadata_pa){
 if(!metadata_pa || (metadata_pa&4095))return -103;
 return pas(1,0x82,id,metadata_pa,0);
}
int64_t bm_pas_mem_setup(uint32_t id,uint64_t pa,uint64_t size){
 if(!pa||!size||(pa&4095)||(size&4095)||size>UINT64_MAX-pa)return -103;
 return pas(2,3,id,pa,size);
}
int64_t bm_pas_auth_reset(uint32_t id){return pas(5,1,id,0,0);}
int64_t bm_pas_shutdown(uint32_t id){return pas(6,1,id,0,0);}
