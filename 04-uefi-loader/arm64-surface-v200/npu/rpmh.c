#include "rpmh.h"
static uint32_t rd32(const unsigned char *s){
 return (uint32_t)s[0]|(uint32_t)s[1]<<8|(uint32_t)s[2]<<16|(uint32_t)s[3]<<24;
}
static uint64_t rd64(const unsigned char *s){return rd32(s)|(uint64_t)rd32(s+4)<<32;}
int bm_vote_plan(const void *db,size_t n,struct bm_vote out[4]){
 static const char *names[]={"cx.lvl","mxc.lvl","nsp.lvl","xo.lvl"};
 static const uint32_t addrs[]={0x30000,0x300a0,0x30090,0x300e0};
 struct bm_vote v[4];
 if(!out)return 0;
 for(unsigned i=0;i<4;i++){
  struct bm_cmd_resource r;uint16_t lv[16];unsigned count=0;
  if(bm_cmd_lookup(db,n,names[i],&r)||r.slave!=3||r.version!=0x1000||r.address!=addrs[i]||r.aux_length!=32)return 0;
  if(i==3){v[i]=(struct bm_vote){r.address,3,0};continue;}
  if(bm_cmd_levels(db,n,&r,lv,&count)||count<2||lv[0]!=0||lv[count-1]!=416)return 0;
  v[i]=(struct bm_vote){r.address,count-1,lv[count-1]};
 }
 for(unsigned i=0;i<4;i++)out[i]=v[i];
 return 1;
}
/* Each requested page must lie in exactly one reserved/MMIO descriptor.
 * Read-only admission is not device ownership. */
int bm_device_map(const void *map,size_t n,size_t stride,uint32_t ver,uint64_t base,uint64_t span){
 const unsigned char *p=map;
 if(!p||ver!=1||stride<40||!n||n%stride||n/stride>16384||
    (base&4095)||(span&4095)||!span||span>0x10000||base>UINT64_MAX-span)return 0;
 for(size_t i=0;i<n;i+=stride){
  uint64_t a=rd64(p+i+8),pg=rd64(p+i+24);
  if((a&4095)||!pg||pg>(UINT64_MAX-a)/4096)return 0;
 }
 for(uint64_t a=base;a<base+span;a+=4096){
  unsigned found=0;
  for(size_t i=0;i<n;i+=stride){
   uint64_t b=rd64(p+i+8),end=b+rd64(p+i+24)*4096;
   if(b<=a&&a<end){
    uint32_t t=rd32(p+i);
    if(++found!=1||(t!=0&&t!=11))return 0;
   }
  }
  if(found!=1)return 0;
 }
 return 1;
}
int bm_layout(uint32_t id,struct bm_rsc_layout *l){
 unsigned major=(id>>16)&255,minor=(id>>8)&255;
 if(!l)return 0;
 if(major==3){*l=(struct bm_rsc_layout){0x24,0x28,0x2c,0x34,0x38,0x3c,0x40,0x44,24};return 1;}
 if(major==2&&minor==7){*l=(struct bm_rsc_layout){0x14,0x18,0x1c,0x30,0x34,0x38,0x3c,0x40,20};return 1;}
 return 0;
}
static int get(bm_read_reg read,bm_report report,const char *key,uint64_t a,uint32_t *v){
 return read(a,v)&&report(key,*v);
}
/* -1 read/log failure, 0 unsupported, 1 captured. All seven configured
 * TCS slots are observed; no assumption that an idle slot grants ownership. */
int bm_rsc_read(bm_read_reg read,bm_report report){
 uint32_t id=0,cfg=0,solver=0,v=0,irq_before=0,irq_after=0;
 struct bm_rsc_layout l;
 if(!get(read,report,"RSC_ID",RSC_BASE,&id))return -1;
 if(!bm_layout(id,&l))return 0;
 if(!get(read,report,"RSC_SOLVER",RSC_BASE+4,&solver)||
    !get(read,report,"RSC_CONFIG",RSC_BASE+12,&cfg))return -1;
 unsigned nt=(cfg>>12)&63,nc=(cfg>>27)&31;
 if(!report("RSC_TCS_COUNT",nt)||!report("RSC_CMDS_PER_TCS",nc))return -1;
 if(nt<7||nt>32||nc<4||nc>16)return 0;
 uint64_t t=RSC_BASE+0xd00;
 if(!get(read,report,"RSC_IRQ_ENABLE",t,&v)||!get(read,report,"RSC_IRQ_BEFORE",t+4,&irq_before))return -1;
 for(unsigned i=0;i<7;i++){
  uint64_t b=t+672u*i;
  if(!report("RSC_SLOT",i)||!get(read,report,"RSC_CTL",b+l.ctrl,&v)||
     !get(read,report,"RSC_STATUS",b+l.status,&v)||
     !get(read,report,"RSC_CMD_ENABLE",b+l.enable,&v))return -1;
 }
 if(!get(read,report,"RSC_IRQ_AFTER",t+4,&irq_after))return -1;
 return report("RSC_IRQ_STABLE",irq_before==irq_after)?1:-1;
}
int bm_qmp_read(bm_read_reg read,bm_report report){
 uint32_t v;
 if(!get(read,report,"QMP_MAGIC",QMP_BASE,&v))return -1;
 if(v!=0x4d41494c)return 0;
 if(!get(read,report,"QMP_VERSION",QMP_BASE+4,&v))return -1;
 if(v!=1)return 0;
 for(unsigned off=8;off<=0x38;off+=4)
  if(!report("QMP_DESCRIPTOR_OFFSET",off)||!get(read,report,"QMP_DESCRIPTOR_VALUE",QMP_BASE+off,&v))return -1;
 return 1;
}
/* Pre-EBS UEFI GetMemoryMap can omit MMIO. An absent descriptor is
 * not a permission grant: admit ONLY these pinned DTS regions, require
 * a verified existing identity Device translation for every page in main,
 * and reject any ordinary RAM or overlapping descriptors. */
int bm_device_nomap_read(const void *map,size_t n,size_t stride,uint32_t ver,uint64_t base,uint64_t span){
 const unsigned char *p=map;
 if(!p||ver!=1||stride<40||!n||n%stride||n/stride>16384||
    !((base==RSC_BASE&&span==RSC_SPAN)||(base==QMP_BASE&&span==QMP_SPAN)||(base==0x00408000&&span==4096)||(base==0x15000000&&(span==4096||span==0x100000))||(base==0x01f43000&&span==4096)||(base==0x17000000&&span==4096)))return 0;
 for(size_t i=0;i<n;i+=stride){
  uint64_t a=rd64(p+i+8),pg=rd64(p+i+24);
  if((a&4095)||!pg||pg>(UINT64_MAX-a)/4096)return 0;
 }
 for(uint64_t a=base;a<base+span;a+=4096){
  unsigned found=0;
  for(size_t i=0;i<n;i+=stride){
   uint64_t b=rd64(p+i+8),end=b+rd64(p+i+24)*4096;
   if(b<=a&&a<end){
    uint32_t t=rd32(p+i);
    if(++found!=1||(t!=0&&t!=11))return 0;
   }
  }
 }
 return 1;
}

/* Inspect programmed ACTIVE slot words, not effective hardware votes.
 * Only enabled commands, never read or clear IRQ/command state by writing.
 * Check ctl/status/enable before/after each group for drift. */
int bm_rsc_history(bm_read_reg read,bm_report report){
 uint32_t id,cfg;struct bm_rsc_layout l;
 if(!get(read,report,"RSC_ID",RSC_BASE,&id))return -1;
 if(!bm_layout(id,&l))return 0;
 if(!get(read,report,"RSC_CONFIG",RSC_BASE+12,&cfg))return -1;
 unsigned nt=(cfg>>12)&63,nc=(cfg>>27)&31;
 if(nt<7||nt>32||nc<4||nc>16)return 0;
 uint64_t t=RSC_BASE+0xd00;
 uint32_t irq;
 if(!get(read,report,"HISTORY_IRQ_BEFORE",t+4,&irq))return -1;
 if(irq)return 0;
 for(unsigned i=0;i<3;i++){
  uint64_t b=t+672u*i;
  uint32_t ctl,stat,en,ch,sh,eh;
  if(!report("HISTORY_SLOT",i)||!get(read,report,"HISTORY_CTL",b+l.ctrl,&ctl)||
     !get(read,report,"HISTORY_STATUS",b+l.status,&stat)||!get(read,report,"HISTORY_ENABLE",b+l.enable,&en))return -1;
  if(en>>nc)return 0;
  if(stat!=1){if(!report("HISTORY_NOT_IDLE",i))return -1;continue;}
  for(unsigned j=0;j<nc;j++)if(en&(1u<<j)){
   uint32_t v;
   if(!report("HISTORY_COMMAND",j)||
      !get(read,report,"HISTORY_MSG",b+l.msg+l.stride*j,&v)||
      !get(read,report,"HISTORY_ADDR",b+l.addr+l.stride*j,&v)||
      !get(read,report,"HISTORY_DATA",b+l.data+l.stride*j,&v)||
      !get(read,report,"HISTORY_CMD_STATUS",b+l.cmd_status+l.stride*j,&v))return -1;
  }
  if(!read(b+l.ctrl,&ch)||!read(b+l.status,&sh)||!read(b+l.enable,&eh))return -1;
  if(!report("HISTORY_STABLE",ctl==ch&&stat==sh&&en==eh))return -1;
  if(ctl!=ch||stat!=sh||en!=eh)return 0;
 }
 uint32_t after;
 if(!get(read,report,"HISTORY_IRQ_AFTER",t+4,&after))return -1;
 return after==irq?1:0;
}
/* Only descriptors and AP-to-AOP mailbox length word; never payload. */
int bm_qmp_mailbox(bm_read_reg read,bm_report report){
 uint32_t magic,version,sz,off,remote_sz,remote_off,len,confirm;
 if(!get(read,report,"QMP_MAGIC",QMP_BASE,&magic))return -1;
 if(magic!=0x4d41494c)return 0;
 if(!get(read,report,"QMP_VERSION",QMP_BASE+4,&version))return -1;
 if(version!=1)return 0;
 if(!get(read,report,"QMP_REMOTE_SIZE",QMP_BASE+0x1c,&remote_sz)||
    !get(read,report,"QMP_REMOTE_OFFSET",QMP_BASE+0x20,&remote_off)||
    !get(read,report,"QMP_LOCAL_SIZE",QMP_BASE+0x34,&sz)||
    !get(read,report,"QMP_LOCAL_OFFSET",QMP_BASE+0x38,&off))return -1;
 if((off&3)||(sz&3)||(remote_off&3)||(remote_sz&3)||
    off<0x3c||remote_off<0x3c||off>=0x400||remote_off>=0x400||
    sz<68||remote_sz<4||sz>0x400-off||remote_sz>0x400-remote_off||
    (off<remote_off+remote_sz&&remote_off<off+sz))return 0;
 if(!get(read,report,"QMP_LOCAL_LENGTH",QMP_BASE+off,&len)||
    !read(QMP_BASE+off,&confirm)||!report("QMP_LENGTH_STABLE",len==confirm))return -1;
 return len==confirm&&len<=sz-4?1:0;
}
