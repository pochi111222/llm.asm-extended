#include "platform_icc.h"
#include "probe.h"
#include "admission.h"
#define DB_BASE UINT64_C(0x81c60000)
static unsigned char first[BM_ICC_DB_SIZE],second[BM_ICC_DB_SIZE];
/* Exactly two bounded guarded copies, independent of parser success. */
static int read_db(void *dst,void *ctx,bm_icc_field report){
 struct fault f={0};
 if(!bm_copy_guard(dst,(const void *)(uintptr_t)DB_BASE,BM_ICC_DB_SIZE,&f))return 1;
 report(ctx,"DB_FAULT_ESR",f.esr);
 report(ctx,"DB_FAULT_FAR",f.far);
 report(ctx,"DB_FAULT_PC",f.pc);
 return 0;
}
struct decode_report {void *ctx;bm_icc_field report;int failed;};
static int decode_field(void *opaque,const char *key,uint64_t val){
 struct decode_report *d=opaque;
 if(d->failed||!d->report(d->ctx,key,val)){d->failed=1;return 0;}
 return 1;
}
static int metadata_report(void *ctx,bm_icc_field report,const char *name){
 struct bm_cmd_resource r={0};
 int rc=bm_cmd_lookup(first,sizeof first,name,&r);
 /* Value is 0=found, 1=not found, 2=malformed. */
 if(!report(ctx,name,rc==0?0:rc==-2?1:2))return 0;
 if(rc)return 1;
 if(!report(ctx,"BCM_ADDR",r.address)||!report(ctx,"BCM_SLAVE",r.slave)||
    !report(ctx,"BCM_VERSION",r.version)||!report(ctx,"BCM_AUX_LENGTH",r.aux_length))return 0;
 /* Diagnostic only; no relaxed eligibility, no unbounded auxiliary read. */
 if(r.aux_length>=8&&r.aux_offset<=sizeof first-8){
  uint64_t aux=0;
  for(unsigned i=0;i<8;i++)aux|=(uint64_t)first[r.aux_offset+i]<<(8*i);
  if(!report(ctx,"BCM_AUX_FIRST8_LE",aux))return 0;
 }
 return 1;
}
int bm_platform_icc_snapshot(int reserved_map,int identity_normal,
                    void *ctx,bm_icc_field report,struct bm_platform_snapshot *out){
 if(!out)return 0;
 *out=(struct bm_platform_snapshot){0};
 if(!report)return 0;
 int guard=bm_guard_ready();
 if(!report(ctx,"DB_GUARD_READY",guard)||!reserved_map||!identity_normal||!guard)return 0;
 if(!read_db(first,ctx,report)||!read_db(second,ctx,report))return 0;
 uint64_t hash=UINT64_C(14695981039346656037);
 for(size_t i=0;i<sizeof first;i++){
  if(first[i]!=second[i]){
   report(ctx,"DB_DRIFT_OFFSET",i);return 0;
  }
  hash=(hash^first[i])*UINT64_C(1099511628211);
 }
 if(!report(ctx,"DB_STABLE_FNV",hash))return 0;
 struct bm_platform_snapshot tmp={0};
 /* ARC and BCM are distinct resources. BCM failure must not suppress ARC. */
 tmp.arc_ok=bm_vote_plan(first,sizeof first,tmp.arc);
 if(!report(ctx,"ARC_PLAN_AVAILABLE",tmp.arc_ok))return 0;
 if(tmp.arc_ok)for(unsigned i=0;i<4;i++)
  if(!report(ctx,"ARC_PLAN_ADDR",tmp.arc[i].addr)||
     !report(ctx,"ARC_PLAN_DATA",tmp.arc[i].data))return 0;
 for(unsigned i=0;i<BM_ICC_COUNT;i++)
  if(!metadata_report(ctx,report,bm_icc_ids[i]))return 0;
 struct decode_report d={ctx,report,0};
 tmp.icc_ok=bm_icc_decode_snapshot(&d,decode_field,first,sizeof first,&tmp.icc);
 if(d.failed)return 0;
 if(!report(ctx,"ICC_DECODE_OK",tmp.icc_ok))return 0;
 /* Return success for stable accepted capture, even if one resource class
  * is unavailable. Each class retains its independent validity flag. */
 *out=tmp;
 return 1;
}
int bm_platform_icc(int reserved_map,int identity_normal,
                    void *ctx,bm_icc_field report){
 struct bm_platform_snapshot tmp;
 return bm_platform_icc_snapshot(reserved_map,identity_normal,ctx,report,&tmp)&&tmp.icc_ok;
}
