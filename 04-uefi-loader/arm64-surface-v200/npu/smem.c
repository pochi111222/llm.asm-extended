#include "smem.h"
static uint16_t u16(const unsigned char *b){return (uint16_t)(b[0]|(uint16_t)b[1]<<8);}
static uint32_t u32(const unsigned char *b){return u16(b)|(uint32_t)u16(b+2)<<16;}
static int equal(const unsigned char *a,const unsigned char *b,size_t n){for(size_t i=0;i<n;i++)if(a[i]!=b[i])return 0;return 1;}
static int pair(unsigned a,unsigned b,unsigned global){return global?(a==0xfffe&&b==0xfffe):((a==0&&b==5)||(a==5&&b==0));}
static const unsigned ids[]={94,432,478,479,480};
/* Only individually bounded metadata reads, twice to detect changes.
 * Static workspace avoids large Windows ARM64 stack probes. Single-threaded,
 * non-reentrant; only the diagnostic main invokes these functions. */
static int stable(bm_smem_read read,uint32_t off,unsigned char *dst,size_t n){
 static unsigned char check[4096];
 if(n>sizeof check||off>BM_SMEM_SIZE||n>BM_SMEM_SIZE-off)return 0;
 if(!read(off,dst,n)||!read(off,check,n))return -1;
 return equal(dst,check,n);
}
static int record(struct bm_smem_layout *r,const unsigned char *e,uint32_t off,uint32_t len,unsigned global){
 if(global){if(u16(e+2)==601){if(r->crash.size||!len)return 0;r->crash=(struct bm_item){off,len};}return 1;}
 for(unsigned i=0;i<5;i++)if(u16(e+2)==ids[i]){
  if(r->item[i].size||!len)return 0;
  r->item[i]=(struct bm_item){off,len};
 }
 return 1;
}
static int scan(bm_smem_read read,bm_smem_field field,struct bm_smem_layout *out,unsigned global){
 static unsigned char h[208],toc[4096],p[32],e[16];
 struct bm_smem_layout r={0};
 int rc=stable(read,0,h,sizeof h);
 if(rc!=1)return rc;
 if(!field("SMEM_SBL_VERSION",u32(h+92))||!field("SMEM_INITIALIZED",u32(h+192)))return -1;
 unsigned ver=u32(h+92)>>16;
 if((global?ver!=12:(ver!=11&&ver!=12))||u32(h+192)!=1||u32(h+204)!=0)return 0;
 rc=stable(read,BM_SMEM_SIZE-4096,toc,sizeof toc);
 if(rc!=1)return rc;
 if(u32(toc)!=0x434f5424||u32(toc+4)!=1)return 0;
 unsigned n=u32(toc+8); unsigned bad=0;
 if(!n||n>(4096-32)/48)return 0;
 if(!field("SMEM_PT_COUNT",n))return -1;
 for(unsigned i=0;i<n;i++){
  const unsigned char *t=toc+32+48*i;
  uint32_t off=u32(t),size=u32(t+4);
  if(!field("SMEM_PT_INDEX",i)||!field("SMEM_PT_OFFSET",off)||!field("SMEM_PT_SIZE",size)||
     !field("SMEM_PT_HOST0",u16(t+12))||!field("SMEM_PT_HOST1",u16(t+14))||
     !field("SMEM_PT_FLAGS",u32(t+8))||!field("SMEM_PT_CACHELINE",u32(t+16)))return -1;
  if(!off||!size)continue;
  if(!pair(u16(t+12),u16(t+14),global))continue;
  if(r.size||off<4096||size<32||off>BM_SMEM_SIZE-4096||size>BM_SMEM_SIZE-4096-off){bad=1;continue;}
  r.offset=off;r.size=size;r.cacheline=u32(t+16);
 }
 if(bad){return field("SMEM_REJECT",1)?0:-1;}
 if(!r.size){return field("SMEM_CDSP_PARTITION_ABSENT",1)?0:-1;}
 if(!field("SMEM_CANDIDATE_OFFSET",r.offset)||!field("SMEM_CANDIDATE_SIZE",r.size))return -1;
 /* Reject overlapping extents including any other valid partition. */
 for(unsigned i=0;i<n;i++){
  const unsigned char *t=toc+32+48*i;
  uint32_t off=u32(t),sz=u32(t+4);
  if(!off||!sz||pair(u16(t+12),u16(t+14),global))continue;
  /* Observed real TOC self-entry: ffff/ffff exactly last page.
   * It is reserved metadata, not a private partition. No other exemption. */
  if(u16(t+12)==0xffff&&u16(t+14)==0xffff&&
     off==BM_SMEM_SIZE-4096&&sz==4096)continue;
  if(off>BM_SMEM_SIZE-4096||sz>BM_SMEM_SIZE-4096-off){if(!field("SMEM_REJECT_INDEX",i))return -1;return field("SMEM_REJECT",2)?0:-1;}
  if(off<r.offset+r.size&&r.offset<off+sz){if(!field("SMEM_REJECT_INDEX",i))return -1;return field("SMEM_REJECT",3)?0:-1;}
 }
 rc=stable(read,r.offset,p,sizeof p);
 if(rc!=1)return rc;
 if(u32(p)!=0x54525024||!pair(u16(p+4),u16(p+6),global)||u32(p+8)!=r.size)return field("SMEM_REJECT",4)?0:-1;
 r.uncached=u32(p+12);r.cached=u32(p+16);
 if(r.uncached<32||r.uncached>r.cached||r.cached>r.size)return field("SMEM_REJECT",5)?0:-1;
 if(!field("SMEM_CDSP_OFFSET",r.offset)||!field("SMEM_CDSP_SIZE",r.size)||
    !field("SMEM_CDSP_UNCACHED",r.uncached)||!field("SMEM_CDSP_CACHED",r.cached))return -1;
 unsigned steps=0;
 for(uint32_t pos=32;pos<r.uncached;){
  if(++steps>1024||r.uncached-pos<16)return 0;
  rc=stable(read,r.offset+pos,e,sizeof e);if(rc!=1)return rc;
  uint32_t size=u32(e+4),pad=u16(e+8),hp=u16(e+10);
  if(u16(e)!=0xa5a5||!size||pad>size||hp>r.uncached-pos-16||size>r.uncached-pos-16-hp)return 0;
  uint32_t data=pos+16+hp;
  if(!record(&r,e,r.offset+data,size-pad,global))return 0;
  pos=data+size;
 }
 if(r.cached<r.size){
  unsigned cl=r.cacheline;
  if(cl<16||cl>4096||(cl&(cl-1))||r.size<cl)return 0;
  uint32_t pos=r.size-cl;
  while(pos>r.cached){
   if(++steps>1024||pos<32||pos+16>r.size)return 0;
   rc=stable(read,r.offset+pos,e,sizeof e);if(rc!=1)return rc;
   uint32_t size=u32(e+4),pad=u16(e+8);
   if(u16(e)!=0xa5a5||!size||pad>size||size>pos-r.cached)return 0;
   uint32_t data=pos-size;
   if(!record(&r,e,r.offset+data,size-pad,global))return 0;
   if(data==r.cached)break;
   if(data-r.cached<cl)return 0;
   pos=data-cl;
  }
 }
 /* Detect change of table/header during traversal. Never publish partial output. */
 static unsigned char again[4096];
 rc=stable(read,BM_SMEM_SIZE-4096,again,sizeof again);if(rc!=1)return rc;
 if(!equal(toc,again,sizeof toc))return 0;
 rc=stable(read,r.offset,again,32);if(rc!=1)return rc;
 if(!equal(p,again,32))return 0;
 *out=r;return 1;
}
int bm_smem_scan(bm_smem_read rd,bm_smem_field field,struct bm_smem_layout *out){
 return scan(rd,field,out,0);
}
static int ignore(const char *s,uint64_t v){(void)s;(void)v;return 1;}
int bm_smem_crash(bm_smem_read rd,struct bm_crash_reason *out){
 if(!rd||!out)return 0;
 struct bm_smem_layout l={0};struct bm_crash_reason r={0};
 int rc=scan(rd,ignore,&l,1);if(rc!=1){*out=r;return rc;}
 r.scan_ok=1;r.size=l.crash.size;
 if(r.size){
  unsigned char b[64];size_t n=r.size<sizeof b?r.size:sizeof b;
  rc=stable(rd,l.crash.offset,b,n);if(rc!=1){*out=r;return rc;}
  r.hash=2166136261u;
  for(unsigned j=0;j<n;j++)r.hash=(r.hash^b[j])*16777619u;
  for(unsigned j=0;j<n&&b[j];j++){
   unsigned ch=b[j];if(ch>='a'&&ch<='z')ch-=32;
   r.text[j]=(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')?(char)ch:' ';
  }
 }
 *out=r;return 1;
}
int bm_smp2p(const void *blob,size_t n,unsigned sender,unsigned receiver,uint32_t *state){
 const unsigned char *b=blob;
 if(!b||!state||n<20||u32(b)!=0x504d5324||b[4]!=1||u16(b+8)!=sender||u16(b+10)!=receiver)return 0;
 unsigned total=u16(b+12),valid=u16(b+14);
 if(total!=16||valid>total||n<20+20u*valid)return 0;
 const char *name=sender==0?"master-kernel":"slave-kernel";
 size_t len=0;while(name[len])len++;
 unsigned found=0;uint32_t v=0;
 for(unsigned i=0;i<valid;i++){
  const unsigned char *e=b+20+20*i;
  if(equal(e,(const unsigned char *)name,len)&&e[len]==0){
   if(found++)return 0;
   v=u32(e+16);
  }
 }
 if(!found)return 0;
 *state=v;return 1;
}
int bm_glink_ring(uint32_t size,uint32_t head,uint32_t tail,uint32_t *used,uint32_t *tx){
 if(!used||!tx||size<32||(size&7)||head>=size||tail>=size||(head&7)||(tail&7))return 0;
 uint32_t d=head>=tail?head-tail:size-(tail-head);
 if(d>size-8)return 0;
 *used=d;*tx=size-d>=16?size-d-16:0;return 1;
}
int bm_smem_report(bm_smem_read read,bm_smem_field field,const struct bm_smem_layout *r){
 for(unsigned i=0;i<5;i++){
  if(!field("SMEM_ITEM_ID",ids[i])||!field("SMEM_ITEM_SIZE",r->item[i].size))return -1;
 }
 for(unsigned i=0;i<2;i++){
  static unsigned char b[340];uint32_t val;
  if(r->item[i].size<20)continue;
  size_t n=r->item[i].size<sizeof b?r->item[i].size:sizeof b;
  int rc=stable(read,r->item[i].offset,b,n);if(rc!=1)return rc;
  int ok=bm_smp2p(b,n,i?5:0,i?0:5,&val);
  if(!field("SMP2P_ITEM",ids[i])||!field("SMP2P_VALID",ok))return -1;
  if(ok&&!field("SMP2P_STATE",val))return -1;
 }
 if(r->item[2].size==32){
  unsigned char b[32];int rc=stable(read,r->item[2].offset,b,32);if(rc!=1)return rc;
  for(unsigned i=0;i<2;i++){
   uint32_t used=0,tx=0;int ok=bm_glink_ring(r->item[3+i].size,u32(b+8*i+4),u32(b+8*i),&used,&tx);
   if(!field("GLINK_DIR",i)||!field("GLINK_RING_VALID",ok)||!field("GLINK_HEAD",u32(b+8*i+4))||!field("GLINK_TAIL",u32(b+8*i)))return -1;
   if(ok&&(!field("GLINK_USED",used)||!field("GLINK_TX_FREE",tx)))return -1;
  }
 }
 return 1;
}
