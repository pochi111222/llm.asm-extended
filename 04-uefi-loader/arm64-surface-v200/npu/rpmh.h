#ifndef BM_RPMH_H
#define BM_RPMH_H
#include "admission.h"
#define RSC_BASE UINT64_C(0x17520000)
#define RSC_SPAN 0x3000u
#define QMP_BASE UINT64_C(0x0c300000)
#define QMP_SPAN 0x1000u
struct bm_vote { uint32_t addr, data, level; };
/* Selected live ARC commands from BM831/BM903; no write permission. */
static inline int bm_arc_native_profile_valid(const struct bm_vote v[4]){
 static const uint32_t a[4]={0x30000,0x300a0,0x30090,0x300e0};
 static const uint32_t d[4]={8,9,8,3};
 if(!v)return 0;
 for(unsigned i=0;i<4;i++)
  if(v[i].addr!=a[i]||v[i].data!=d[i]||v[i].level!=(i==3?0u:416u))return 0;
 return 1;
}
/* Plan only: maximum level index from live ARC tables; XO on = 3. */
int bm_vote_plan(const void *, size_t, struct bm_vote [4]);
int bm_device_map(const void *,size_t,size_t,uint32_t,uint64_t,uint64_t);
int bm_device_nomap_read(const void *,size_t,size_t,uint32_t,uint64_t,uint64_t);
struct bm_rsc_layout { uint32_t ctrl,status,enable,msg,addr,data,cmd_status,resp,stride; };
int bm_layout(uint32_t id,struct bm_rsc_layout *);
typedef int (*bm_read_reg)(uint64_t,uint32_t *);
typedef int (*bm_report)(const char *,uint64_t);
int bm_rsc_read(bm_read_reg,bm_report);
int bm_rsc_history(bm_read_reg,bm_report);
int bm_qmp_mailbox(bm_read_reg,bm_report);
int bm_qmp_read(bm_read_reg,bm_report);
#endif
