#include "platform_observe.h"
static int reg(void *ctx,bm_obs_read rd,bm_obs_field field,uint64_t a,const char *name,uint32_t *v){
 return rd(ctx,a,v)&&field(ctx,name,*v);
}
int bm_observe_smmu(void *ctx,bm_obs_read rd,bm_obs_field field){
 if(!rd||!field)return 0;
 uint32_t id0,id1,id2,cr;
 if(!reg(ctx,rd,field,BM_APPS_SMMU+0x20,"SMMU_ID0",&id0)||
    !reg(ctx,rd,field,BM_APPS_SMMU+0x24,"SMMU_ID1",&id1)||
    !reg(ctx,rd,field,BM_APPS_SMMU+0x28,"SMMU_ID2",&id2)||
    !reg(ctx,rd,field,BM_APPS_SMMU,"SMMU_SCR0",&cr))return 0;
 unsigned groups=id0&255u,ex=(cr>>3)&1u,sidbits=(id0>>9)&15u;
 unsigned cb=id1&255u;
 if(!field(ctx,"SMMU_GROUPS",groups)||!field(ctx,"SMMU_CB_COUNT",cb)||
    !field(ctx,"SMMU_EXID_ENABLED",ex)||!field(ctx,"SMMU_SID_BITS",ex?16:sidbits))return 0;
 /* X1E80100 reference compute-cb@1: SID 0x0c01, mask 0x20.
  * Unsupported/ambiguous formats are not interpreted. */
 if(!(id0&(1u<<27))||!groups||!cb||(ex&&!(id0&(1u<<8)))||
    (!ex&&(sidbits<12||sidbits>15))){field(ctx,"SMMU_STREAM_FORMAT_SUPPORTED",0);return 0;}
 if(!field(ctx,"SMMU_STREAM_FORMAT_SUPPORTED",1))return 0;
 uint32_t smr[255],s2cr[255];
 for(unsigned j=0;j<groups;j++)
  if(!rd(ctx,BM_APPS_SMMU+0x800+4*j,smr+j)||!rd(ctx,BM_APPS_SMMU+0xc00+4*j,s2cr+j))return 0;
 /* A stable register capture is observational only; no locking, claims,
  * interpretation of global enable as a lease, or programming. */
 uint32_t v;
 for(unsigned j=0;j<groups;j++){
  if(!rd(ctx,BM_APPS_SMMU+0x800+4*j,&v))return 0;
  if(v!=smr[j]){field(ctx,"SMMU_DRIFT_SLOT",j);return 0;}
  if(!rd(ctx,BM_APPS_SMMU+0xc00+4*j,&v))return 0;
  if(v!=s2cr[j]){field(ctx,"SMMU_DRIFT_SLOT",j);return 0;}
 }
 if(!rd(ctx,BM_APPS_SMMU,&v))return 0;
 if(v!=cr){field(ctx,"SMMU_CONTROL_DRIFT",1);return 0;}
 unsigned matches=0,active=0;
 const uint32_t sidmask=ex?0xffffu:((1u<<sidbits)-1);
 for(unsigned j=0;j<groups;j++){
  unsigned valid=ex?((s2cr[j]>>10)&1u):(smr[j]>>31);
  if(!valid)continue;
  active++;
  uint32_t id=smr[j]&sidmask,mask=(smr[j]>>16)&sidmask;
  if(((id^0x0c01u)&~(mask|0x20u)&sidmask)==0){
   matches++;
   if(!field(ctx,"SMMU_MATCH_SLOT",j)||!field(ctx,"SMMU_MATCH_SMR",smr[j])||
      !field(ctx,"SMMU_MATCH_S2CR",s2cr[j])||!field(ctx,"SMMU_MATCH_CB",s2cr[j]&255u)||
      !field(ctx,"SMMU_MATCH_TYPE",(s2cr[j]>>16)&3u))return 0;
  }
 }
 return field(ctx,"SMMU_VALID_STREAMS",active)&&field(ctx,"SMMU_TARGET_OVERLAPS",matches)&&
        field(ctx,"SMMU_OBSERVATION_ONLY",1);
}
int bm_observe_gicd(void *ctx,bm_obs_read rd,bm_obs_field field){
 if(!rd||!field)return 0;
 uint32_t typer,ctl,v;
 if(!reg(ctx,rd,field,BM_GICD+4,"GICD_TYPER",&typer)||
    !reg(ctx,rd,field,BM_GICD,"GICD_CTLR",&ctl))return 0;
 unsigned lines=32*((typer&31u)+1u);
 if(!field(ctx,"GICD_LINES",lines))return 0;
 const unsigned irq[2]={261,610}; /* IPCC SPI229 and CDSP watchdog SPI578. */
 for(unsigned i=0;i<2;i++){
  unsigned k=irq[i];
  if(!field(ctx,"GICD_INTID",k))return 0;
  if(k>=lines){if(!field(ctx,"GICD_INTID_PRESENT",0))return 0;continue;}
  if(!field(ctx,"GICD_INTID_PRESENT",1)||
     !rd(ctx,BM_GICD+0x80+4*(k/32),&v)||!field(ctx,"GICD_GROUP_BIT",(v>>(k%32))&1u)||
     !rd(ctx,BM_GICD+0x100+4*(k/32),&v)||!field(ctx,"GICD_ENABLE_BIT",(v>>(k%32))&1u))return 0;
 }
 return field(ctx,"GICD_OBSERVATION_ONLY",1);
}
