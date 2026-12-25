#include <stdint.h>
extern void bm_smc_raw(uint64_t *);
/* Only query operations. Preserve Qualcomm A6 continuation state. */
static int query(uint64_t fn,uint64_t arg,uint64_t *result,void (*field)(const char *,uint64_t)) {
 uint64_t r[8]={fn,1,arg,0,0,0,0,0};
 for(unsigned i=0;i<16;i++) {
  bm_smc_raw(r);
  if(r[0]!=1) {field("SCM STATUS ",r[0]); *result=r[1]; return r[0]==0?0:-1;}
  r[1]=1;r[2]=arg;r[3]=0;r[4]=0;r[5]=0;r[7]=0;
 }
 return -2;
}
int bm_scm_probe(void (*field)(const char *,uint64_t)) {
 uint64_t v=0,el;
 __asm__ volatile("mrs %0, CurrentEL":"=r"(el));
 if(el!=4)return -1;
 if(query(0xc2000601,0x02000601,&v,field)||v!=1)return -2;
 if(query(0x42000601,0x02000207,&v,field)||!v)return -3;
 if(query(0x42000207,18,&v,field)||!v)return -4;
 field("CDSP PAS SUPPORTED ",v);
 if(query(0x42000207,37,&v,field)||!v)return -5;
 field("DTB PAS SUPPORTED ",v);return 0;
}
