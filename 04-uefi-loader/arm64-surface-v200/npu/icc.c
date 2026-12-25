#include "icc.h"
#include "admission.h"
const char bm_icc_ids[BM_ICC_COUNT][4]={"CO0","SH1","SH0","ACV","MC0"};
/* Width of the narrowest relevant path member per BCM; ACV is an enable
 * bit, not a bandwidth vote. All non-mask scales are 1000. */
static const uint8_t bus[BM_ICC_COUNT]={32,32,16,4,4};
static uint32_t u32(const unsigned char *p){
 return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static int valid(const struct bm_icc_resource *r,unsigned i){
 /* ACV is enable_mask BIT(3), not a bandwidth calculation.
  * BM831 measured its unit=1,width=0. Other BCMs still require width. */
 return i<BM_ICC_COUNT && (r->addr>>16)==5 && r->unit &&
        (i==3||r->width) && !(r->addr&3);
}
int bm_icc_metadata(const void *data,size_t n,struct bm_icc_resource out[BM_ICC_COUNT]){
 if(!data||!out||n!=BM_ICC_DB_SIZE)return 0;
 const unsigned char *db=data;
 struct bm_icc_resource local[BM_ICC_COUNT];
 for(unsigned i=0;i<BM_ICC_COUNT;i++){
  struct bm_cmd_resource r;
  if(bm_cmd_lookup(data,n,bm_icc_ids[i],&r)||r.slave!=5||r.aux_length!=8||r.aux_offset>n-8)return 0;
  const unsigned char *p=db+r.aux_offset;
  if(p[7])return 0;
  local[i]=(struct bm_icc_resource){r.address,u32(p),(uint16_t)(p[4]|(uint16_t)p[5]<<8),r.version,p[6]};
  if(!valid(&local[i],i))return 0;
  for(unsigned j=0;j<i;j++)if(local[i].addr==local[j].addr)return 0;
 }
 for(unsigned i=0;i<BM_ICC_COUNT;i++)out[i]=local[i];
 return 1;
}
static uint64_t scaled(uint64_t value,uint32_t denom){
 if(value && value<denom)return 1;
 return value/denom;
}
int bm_icc_peak(const struct bm_icc_resource r[BM_ICC_COUNT],uint32_t peak,
                struct bm_icc_demand out[BM_ICC_COUNT]){
 if(!r||!out||!peak)return 0; /* No release / lowering semantics. */
 struct bm_icc_demand v[BM_ICC_COUNT];
 for(unsigned i=0;i<BM_ICC_COUNT;i++){
  if(!valid(r+i,i))return 0;
  for(unsigned j=0;j<i;j++)if(r[i].addr==r[j].addr)return 0;
  uint64_t y=i==3?8:scaled(scaled((uint64_t)peak*r[i].width,bus[i])*1000,r[i].unit);
  if(y>0x3fff)y=0x3fff;
  v[i]=(struct bm_icc_demand){0,(uint16_t)y};
 }
 for(unsigned i=0;i<BM_ICC_COUNT;i++)out[i]=v[i];
 return 1;
}
/* Decode a stable, caller-owned DB snapshot. No hardware access. */
int bm_icc_decode_snapshot(void *ctx,bm_icc_field report,
                    const unsigned char *a,size_t n,struct bm_icc_snapshot *out){
 if(!out||!report||!a||n!=BM_ICC_DB_SIZE)return 0;
 uint64_t hash=UINT64_C(14695981039346656037);
 for(size_t i=0;i<n;i++)hash=(hash^a[i])*UINT64_C(1099511628211);
 struct bm_icc_resource r[BM_ICC_COUNT];
 struct bm_icc_demand v[BM_ICC_COUNT];
 if(!bm_icc_metadata(a,BM_ICC_DB_SIZE,r)||!bm_icc_peak(r,UINT32_MAX,v))return 0;
 if(!report(ctx,"ICC_DB_FNV",hash))return 0;
 for(unsigned i=0;i<BM_ICC_COUNT;i++){
  if(!report(ctx,bm_icc_ids[i],r[i].addr)||
     !report(ctx,"ICC_UNIT",r[i].unit)||!report(ctx,"ICC_WIDTH",r[i].width)||
     !report(ctx,"ICC_VCD",r[i].vcd)||!report(ctx,"ICC_VERSION",r[i].version)||
     !report(ctx,"ICC_ISOLATED_PEAK",v[i].y))return 0;
 }
 if(!report(ctx,"ICC_METADATA_ONLY",1))return 0;
 *out=(struct bm_icc_snapshot){0};
 out->db_hash=hash;
 for(unsigned i=0;i<BM_ICC_COUNT;i++){out->resources[i]=r[i];out->demand[i]=v[i];}
 return 1;
}
int bm_icc_capture_snapshot(void *ctx,bm_icc_read rd,bm_icc_field report,
                   int admitted,unsigned char *a,unsigned char *b,
                   struct bm_icc_snapshot *out){
 if(!out)return 0;
 if(!admitted||!rd||!report||!a||!b)return 0;
 uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
 if((x>y?x-y:y-x)<BM_ICC_DB_SIZE)return 0;
 if(!rd(ctx,0,a,BM_ICC_DB_SIZE)||!rd(ctx,0,b,BM_ICC_DB_SIZE))return 0;
 for(size_t i=0;i<BM_ICC_DB_SIZE;i++)if(a[i]!=b[i])return 0;
 return bm_icc_decode_snapshot(ctx,report,a,BM_ICC_DB_SIZE,out);
}
int bm_icc_capture(void *ctx,bm_icc_read rd,bm_icc_field report,
                   int admitted,unsigned char *a,unsigned char *b){
 struct bm_icc_snapshot tmp;
 return bm_icc_capture_snapshot(ctx,rd,report,admitted,a,b,&tmp);
}
int bm_icc_snapshot_valid(const struct bm_icc_snapshot *s){
 struct bm_icc_demand expected[BM_ICC_COUNT];
 if(!s||!bm_icc_peak(s->resources,UINT32_MAX,expected))return 0;
 for(unsigned i=0;i<BM_ICC_COUNT;i++)
  if(s->demand[i].x!=expected[i].x||s->demand[i].y!=expected[i].y)return 0;
 return 1;
}


/* Exact selected metadata independently observed on BM831 and BM903.
 * The capture already requires byte-for-byte stable live DB reads.
 * Full DB FNV remains diagnostic provenance, not cross-boot identity. */
int bm_icc_native_profile_valid(const struct bm_icc_snapshot *s){
 static const struct bm_icc_resource expected[BM_ICC_COUNT]={
  {0x50044,0x3b8260,0x40,0x1000,9},
  {0x50008,0x802c80,0x80,0x1000,1},
  {0x50004,0x802c80,0x80,0x1000,1},
  {0x50068,1,0,0x1000,12},
  {0x50000,0x802c80,0x20,0x1000,0}};
 if(!bm_icc_snapshot_valid(s))return 0;
 for(unsigned i=0;i<BM_ICC_COUNT;i++){
  const struct bm_icc_resource *a=s->resources+i,*b=expected+i;
  if(a->addr!=b->addr||a->unit!=b->unit||a->width!=b->width||
     a->version!=b->version||a->vcd!=b->vcd)return 0;
 }
 return 1;
}

/* Calculate candidate ACTIVE commands from an explicitly verified, complete
 * same-voter baseline. No default baseline, no slot selection or MMIO.
 * Nonmask demand is isolated peak; preserve prior x and max prior/our y.
 * ACV is a bitmask: OR, not numeric max. This does not grant ownership. */
static int commands(const struct bm_icc_snapshot *s,uint32_t peak,
                    const struct bm_icc_floor floor[BM_ICC_COUNT],
                    struct bm_icc_command out[BM_ICC_COUNT]){
 if(!s||!floor||!out||!bm_icc_snapshot_valid(s))return 0;
 struct bm_icc_demand demand[BM_ICC_COUNT];
 if(!bm_icc_peak(s->resources,peak,demand))return 0;
 struct bm_icc_command tmp[BM_ICC_COUNT];
 for(unsigned i=0;i<BM_ICC_COUNT;i++){
  const struct bm_icc_resource *r=s->resources+i;
  if(floor[i].addr!=r->addr||floor[i].x>0x3fff||floor[i].y>0x3fff)return 0;
  uint32_t y=i==3?(floor[i].y|demand[i].y):
     (floor[i].y>demand[i].y?floor[i].y:demand[i].y);
  if(!y)return 0;
  struct bm_icc_command c={.addr=r->addr,.data=(1u<<29)|((uint32_t)floor[i].x<<14)|y,
                           .vcd=r->vcd};
  unsigned j=i;
  while(j&&tmp[j-1].vcd>c.vcd){tmp[j]=tmp[j-1];j--;}
  tmp[j]=c;
 }
 /* Stable VCD order, commit only last member of each VCD. Never split VCD
  * across a payload; five commands fit the measured 16-command TCS. */
 for(unsigned i=0;i<BM_ICC_COUNT;i++){
  if(i+1==BM_ICC_COUNT||tmp[i].vcd!=tmp[i+1].vcd){
   tmp[i].data|=1u<<30;tmp[i].wait=1;
  }
  out[i]=tmp[i];
 }
 return 1;
}

int bm_icc_commands(const struct bm_icc_snapshot *s,uint32_t peak,
                    const struct bm_icc_floor floor[BM_ICC_COUNT],int verified,
                    struct bm_icc_command out[BM_ICC_COUNT]){
 return verified&&commands(s,peak,floor,out);
}
int bm_icc_boot_commands(const struct bm_icc_snapshot *s,struct bm_icc_command out[BM_ICC_COUNT]){
 if(!out||!bm_icc_native_profile_valid(s))return 0;
 struct bm_icc_floor own[BM_ICC_COUNT];
 for(unsigned j=0;j<BM_ICC_COUNT;j++)own[j]=(struct bm_icc_floor){s->resources[j].addr,0,0};
 /* The zero here is the new OS's empty software ledger, NOT hardware state. */
 return commands(s,UINT32_MAX,own,out);
}
