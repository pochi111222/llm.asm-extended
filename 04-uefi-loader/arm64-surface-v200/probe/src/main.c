#include "uefi.h"
#include "mok_guard.h"
#include "embedded_cert.h"
#include "admission.h"
#include "probe.h"
#include "rpmh.h"
#include "smem.h"
#include "handoff.h"
#include "fwmap.h"
#include "pool_maps.h"
#include "platform_maps.h"
#include "embedded_kernel.h"
#include "platform_observe.h"
#include "smem_setup.h"
#include "arm64-model/model.h"
int surface_load(Handle,struct efi_bs *,struct ak_bootinfo *,int (*)(struct efi_bs *,uint64_t,uint64_t *),ak_msg_fn,ak_field_fn);
#define CAP 65536u
#define REG(x) ({uint64_t r;__asm__ volatile("mrs %0, " #x:"=r"(r));r;})
struct guid{uint32_t a;uint16_t b,c;uint8_t d[8];};
static struct guid li_guid={0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0,0xa0,0xc9,0x69,0x72,0x3b}};
static struct guid fs_guid={0x964e5b22,0x6459,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
static struct guid fi_guid={0x09576e92,0x6d3f,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
struct file;
struct file{
 uint64_t rev; EStatus (*open)(struct file *,struct file **,Char16 *,uint64_t,uint64_t);
 EStatus (*close)(struct file *); void *del;
 EStatus (*read)(struct file *,uint64_t *,void *);
 EStatus (*write)(struct file *,uint64_t *,void *);
 void *getpos; EStatus (*setpos)(struct file *,uint64_t);
 EStatus (*info)(struct file *,void *,uint64_t *,void *);
 void *setinfo; EStatus (*flush)(struct file *);
};
struct fs{uint64_t rev;EStatus (*root)(struct fs *,struct file **);};
struct loaded_image {uint32_t rev;Handle parent;void *system;Handle device;};
_Static_assert(offsetof(struct file,flush)==80,"file flush ABI");
_Static_assert(offsetof(struct loaded_image,device)==24,"device handle ABI");
static struct efi_out *con;
static struct file *logfile;
static uint64_t logpos;
static int log_good=1;
static unsigned char mokbuf[65536];
static unsigned char mmap[1024*1024] __attribute__((aligned(8)));
static uint64_t info[512];
static Char16 logname[]={'\\','B','M','1','0','3','1','.','L','O','G',0};
static const char marker[]="BM1031 READY V1\n";
static void say(const char *s){
 if(!con||!con->print)return;
 while(*s){if(*s=='\n'){Char16 cr[2]={13,0};con->print(con,cr);}Char16 b[2]={(Char16)(unsigned char)*s++,0};con->print(con,b);}
}
static size_t slen(const char *s){size_t n=0;while(s[n])n++;return n;}
static int line_log(const char *s){
 say(s);
 if(!log_good||!logfile)return 0;
 uint64_t n=slen(s),got=n;
 if(!n||n+logpos>=CAP||logfile->setpos(logfile,logpos)||logfile->write(logfile,&got,(void *)s)||got!=n||logfile->flush(logfile)){
  log_good=0;say("LOG IO FAIL - stop\n");return 0;
 }
 logpos+=n;return 1;
}
static int field(const char *name,uint64_t v){
 char s[96];size_t n=slen(name);if(n>70)return 0;
 for(size_t i=0;i<n;i++)s[i]=name[i];
 s[n++]='=';for(int i=60;i>=0;i-=4)s[n++]="0123456789ABCDEF"[(v>>i)&15];s[n++]='\n';s[n]=0;
 return line_log(s);
}
static void model_msg(const char *s){(void)line_log(s);}
static void model_field(const char *s,uint64_t v){(void)field(s,v);}
static int icc_field(void *ctx,const char *name,uint64_t v){(void)ctx;return field(name,v);}
static unsigned char global_guid[16]={0x61,0xdf,0xe4,0x8b,0xca,0x93,0xd2,0x11,0xaa,0x0d,0x00,0xe0,0x98,0x03,0x2b,0x8c};
static unsigned char shim_guid[16]={0x50,0xab,0x5d,0x60,0x46,0xe0,0x00,0x43,0xab,0xb6,0x3d,0xd8,0x10,0xdd,0x8b,0x23};
static Char16 sb_name[]={'S','e','c','u','r','e','B','o','o','t',0};
static Char16 setup_name[]={'S','e','t','u','p','M','o','d','e',0};
static Char16 state_name[]={'M','o','k','S','B','S','t','a','t','e','R','T',0};
static Char16 list_name[]={'M','o','k','L','i','s','t','R','T',0};
static int trust(struct efi_st *st){
 struct efi_rt *rt=st->runtime;
 if(!rt||!rt->get_variable)return 0;
 unsigned char v=0;uint64_t n=1;uint32_t a=0;
 if(rt->get_variable(sb_name,global_guid,&a,&n,&v)||n!=1||v!=1)return 0;
 n=1;v=99;if(rt->get_variable(setup_name,global_guid,&a,&n,&v)||n!=1||v!=0)return 0;
 n=1;v=99;EStatus rc=rt->get_variable(state_name,shim_guid,&a,&n,&v);
 if(rc!=EFI_ERR(14)&&(rc||n!=1||v!=0))return 0;
 n=sizeof mokbuf;
 return !rt->get_variable(list_name,shim_guid,&a,&n,mokbuf)&&n&&n<=sizeof mokbuf&&bm_mok_contains(mokbuf,(size_t)n,bm_cert_der,sizeof bm_cert_der);
}
static int open_log(Handle image,struct efi_bs *bs){
 struct loaded_image *li=0;struct fs *fs=0;struct file *root=0,*f=0;
 if(bs->handle(image,&li_guid,(void **)&li)||!li||!li->device||bs->handle(li->device,&fs_guid,(void **)&fs)||!fs||!fs->root||fs->root(fs,&root)||!root||!root->open)return 0;
 if(root->open(root,&f,logname,3,0)||!f){root->close(root);return 0;}
 root->close(root);
 uint64_t n=sizeof info;
 if(!f->info||!f->read||!f->write||!f->setpos||!f->flush||f->info(f,&fi_guid,&n,info)||n<82||info[1]!=CAP||(info[9]&16)){f->close(f);return 0;}
 unsigned char b[sizeof marker-1];n=sizeof b;
 if(f->setpos(f,0)||f->read(f,&n,b)||n!=sizeof b||!bm_eq(b,(const unsigned char *)marker,sizeof b)){f->close(f);return 0;}
 logfile=f;logpos=0;return 1;
}
static int memory_report(struct efi_bs *bs,char r[4]){
 uint64_t n=sizeof mmap,key=0,ds=0;uint32_t ver=0;
 EStatus rc=bs->map(&n,mmap,&key,&ds,&ver);
 if(!field("MAP_STATUS",rc)||!field("MAP_BYTES",n)||!field("MAP_STRIDE",ds)||!field("MAP_VERSION",ver))return 0;
 if(rc||n>sizeof mmap||ds<40||!n||n%ds||ver!=1)return 0;
 bm_npu_map(mmap,(size_t)n,(size_t)ds,ver,r);
 const char *names[]={"MAP_CDSP","MAP_DTB","MAP_SMEM","MAP_CMDDB"};
 for(unsigned i=0;i<4;i++)if(!field(names[i],(unsigned char)r[i]))return 0;
 return 1;
}
static struct ak_mmu mmu;
static uint64_t reserves[16],counts[16];
static unsigned nr;
extern __attribute__((noreturn)) void ak_switch(uint64_t,uint64_t,uint64_t,struct handoff *);
extern char ak_switch_end;
struct gop_info {uint32_t version,width,height,format,red,green,blue,reserved,stride;};
struct gop_mode {uint32_t max_mode,mode;struct gop_info *info;uint64_t info_size,base,bytes;};
struct gop {void *query,*set,*blt;struct gop_mode *mode;};
static unsigned char gop_guid[16]={0xde,0xa9,0x42,0x90,0xdc,0x23,0x38,0x4a,0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a};
static int get_screen(struct efi_bs *bs,struct screen *s){
 struct gop *g=0;
 if(bs->locate_protocol(gop_guid,0,(void **)&g)||!g||!g->mode||!g->mode->info||g->mode->info_size<sizeof(struct gop_info))return 0;
 struct gop_mode *m=g->mode;struct gop_info *i=m->info;
 *s=(struct screen){m->base,m->bytes,i->width,i->height,i->stride,i->format,i->red,i->green,i->blue,i->reserved};
 return screen_valid(s);
}
static int alloc(struct efi_bs *bs,uint64_t pages,uint64_t *a){
 if(nr>=16||bs->alloc(0,2,pages,a))return 0;
 reserves[nr]=*a;counts[nr++]=pages;
 if(!bm_npu_alloc_disjoint(*a,pages))return 0;
 unsigned char *p=(void *)(uintptr_t)*a;
 for(uint64_t i=0;i<pages*4096;i++)p[i]=0;
 return 1;
}
static int attrs(uint64_t a,uint64_t n,int write,unsigned *attr,unsigned *sh){
 if((a|n)&4095||!n||a>=mmu.limit||n>mmu.limit-a)return 0;
 uint64_t saved=REG(par_el1);int good=1;
 for(uint64_t i=0;i<n;i+=4096){
  uint64_t p;
  if(write)__asm__ volatile("at s1e1w, %1; isb; mrs %0, par_el1":"=r"(p):"r"(a+i):"memory");
  else __asm__ volatile("at s1e1r, %1; isb; mrs %0, par_el1":"=r"(p):"r"(a+i):"memory");
  unsigned v=(unsigned)(p>>56),q=(unsigned)((p>>7)&3);
  if((p&1)||(p&0x000ffffffffff000ULL)!=a+i||q==1||(i&&(v!=*attr||q!=*sh))){good=0;break;}
  *attr=v;*sh=q;
 }
 __asm__ volatile("msr par_el1, %0; isb"::"r"(saved):"memory");return good;
}
/* MMIO observations are optional and bounded; only admitted first pages,
 * guarded single reads. A synchronous abort is logged; no writes or reset.
 * A bus hang is not recoverable. Log BEGIN before the first access. */
static int observe_read(void *ctx,uint64_t a,uint32_t *v){
 (void)ctx;
 if((a&3)||!((a>=BM_APPS_SMMU&&a<BM_APPS_SMMU+4096)||(a>=BM_GICD&&a<BM_GICD+4096)))return 0;
 struct fault f={0};
 if(!bm_read32_guard(v,(const volatile uint32_t *)(uintptr_t)a,&f))return 1;
 field("OBS_FAULT_ESR",f.esr);field("OBS_FAULT_FAR",f.far);return 0;
}
static int observe_device(uint64_t a,size_t n,size_t ds,uint32_t mv){
 unsigned attr=0,sh=0;
 return bm_device_nomap_read(mmap,n,ds,mv,a,4096)&&attrs(a,4096,0,&attr,&sh)&&
    (attr==0||attr==4||attr==8||attr==12)&&bm_guard_ready();
}
static __attribute__((unused)) int preflight(struct efi_bs *bs){
 uint64_t n=sizeof mmap,key=0,ds=0;uint32_t mv=0;
 if(bs->map(&n,mmap,&key,&ds,&mv)||n>sizeof mmap)return line_log("OBS MAP UNAVAILABLE\n");
 int sm=observe_device(BM_APPS_SMMU,(size_t)n,(size_t)ds,mv);
 int gi=observe_device(BM_GICD,(size_t)n,(size_t)ds,mv);
 if(!field("SMMU_READ_ADMITTED",sm)||!field("GICD_READ_ADMITTED",gi))return 0;
 if(sm){
  if(!line_log("SMMU READ BEGIN\n"))return 0;
  int r=bm_observe_smmu(0,observe_read,icc_field);
  if(!field("SMMU_CAPTURE_OK",r))return 0;
 }
 if(gi){
  if(!line_log("GICD READ BEGIN\n"))return 0;
  int r=bm_observe_gicd(0,observe_read,icc_field);
  if(!field("GICD_CAPTURE_OK",r))return 0;
 }
 return line_log("OBSERVATION ONLY NO OWNERSHIP\n");
}
static int map_same(uint64_t a,uint64_t n,int write,int normal){
 unsigned attr,sh;
 if(!attrs(a,n,write,&attr,&sh))return 0;
 if(normal?(attr!=0x44&&attr!=0xff):(attr!=0&&attr!=4&&attr!=8&&attr!=12))return 0;
 uint64_t mair=REG(mair_el1);unsigned idx=0;
 while(idx<8&&((mair>>(8*idx))&255)!=attr)idx++;
 if(idx==8)return 0;
 mmu.device=idx;mmu.device_sh=sh;
 return ak_map(&mmu,a,n,AK_READ|AK_DEVICE|(write?AK_WRITE:0));
}
#if BM_NATIVE_BOOT
/* Map only the selected context bank RW; keep all other SMmu banks RO.
 * Firmware destination is EfiReservedMemory and never touched pre-EBS. */
static int native_rd(void *ctx,uint64_t a,uint32_t *v){
 (void)ctx;struct fault f={0};
 if(!bm_read32_guard(v,(const volatile uint32_t *)(uintptr_t)a,&f))return 1;
 field("NATIVE_SMMU_FAULT_ADDR",a);field("NATIVE_SMMU_FAULT_ESR",f.esr);return 0;
}
static int native_report(const struct bm_native_diag *d){
 return field("NS_REASON",d->reason)&&field("NS_ID0",d->id0)&&field("NS_ID1",d->id1)&&
 field("NS_ID2",d->id2)&&field("NS_CR0",d->cr)&&field("NS_INDEX",d->index)&&field("NS_VALUE",d->value)&&
 field("NS_ADDRESS",d->address)&&field("NS_VALID_STREAMS",d->valid_streams)&&field("NS_FREE_SLOTS",d->free_slots)&&
 field("NS_ACTIVE_BANKS",d->active_banks)&&field("NS_DISABLED_BANKS",d->disabled_banks)&&field("NS_FREE_BANKS",d->free_banks);
}
static int native_map_one(uint64_t a,uint64_t n,int wr,int normal){
 if(map_same(a,n,wr,normal))return 1;
 field("NATIVE_MAP_FAIL_ADDR",a);field("NATIVE_MAP_FAIL_SPAN",n);field("NATIVE_MAP_FAIL_WR",wr);return 0;
}
static int native_nc(uint64_t a,uint64_t n){
 unsigned idx=0;while(idx<8&&((REG(mair_el1)>>(8*idx))&255)!=0x44)idx++;
 if(idx==8)return 0;
 unsigned old=mmu.normal,sh=mmu.normal_sh;mmu.normal=idx;mmu.normal_sh=2;
 int ok=ak_map(&mmu,a,n,AK_READ|AK_WRITE);mmu.normal=old;mmu.normal_sh=sh;return ok;
}
static int native_map(size_t n,size_t ds,uint32_t mv,const char ranges[4],struct bm_native_plan *out){
 if(ranges[0]!='R'||ranges[1]!='R'||ranges[2]!='R'||ranges[3]!='R'||
    !bm_device_nomap_read(mmap,n,ds,mv,BM_NATIVE_SMMU_BASE,BM_NATIVE_SMMU_SIZE)||
    !bm_device_nomap_read(mmap,n,ds,mv,BM_SMEM_LOCK,4096))return 0;
 unsigned attr,sh;
 if(!attrs(BM_NATIVE_SMMU_BASE,BM_NATIVE_SMMU_SIZE,0,&attr,&sh)||
    (attr!=0&&attr!=4&&attr!=8&&attr!=12))return 0;
 struct bm_native_plan p={0},check={0};struct bm_native_diag d={0};
 if(!line_log("NATIVE SMMU SELECT BEGIN\n"))return 0;
 int ok=bm_native_select_report(0,native_rd,&p,&d);if(!native_report(&d)||!ok)return 0;
 if(!line_log("NATIVE SMMU RESELECT BEGIN\n"))return 0;
 ok=bm_native_select_report(0,native_rd,&check,&d);if(!native_report(&d)||!ok)return 0;
 if(!bm_native_same(&p,&check)){line_log("NATIVE SMMU PLAN DRIFT\n");return 0;}
 if(!field("NATIVE_INITIAL_SCTLR",p.initial_sctlr))return 0;
 if(!field("NATIVE_SLOT",p.grant.slot)||!field("NATIVE_BANK",p.grant.bank)||
    !field("NATIVE_ASID",p.grant.asid)||!field("NATIVE_CB",p.cb))return 0;
 if(!native_map_one(RSC_BASE,RSC_SPAN,1,0)||!native_map_one(QMP_BASE,QMP_SPAN,1,0)||
    !native_map_one(0x00408000,4096,1,0)||!native_map_one(BM_SMEM_LOCK,4096,1,0))return 0;
 for(uint64_t a=BM_NATIVE_SMMU_BASE;a<BM_NATIVE_SMMU_BASE+BM_NATIVE_SMMU_SIZE;a+=4096)
  if(!native_map_one(a,4096,a<BM_NATIVE_SMMU_BASE+8192||a==p.cb,0))return 0;
 if(!native_nc(BM_SMEM_BASE,BM_SMEM_SIZE)){field("NATIVE_NC_FAIL",BM_SMEM_BASE);return 0;}
 if(!native_nc(BM_FW_CDSP_DEST,BM_FW_CDSP_CAP)){field("NATIVE_NC_FAIL",BM_FW_CDSP_DEST);return 0;}
 if(!native_nc(BM_FW_DTB_DEST,BM_FW_DTB_CAP)){field("NATIVE_NC_FAIL",BM_FW_DTB_DEST);return 0;}
 *out=p;return 1;
}
#endif
static void clean_invalidate(uint64_t a,uint64_t n){
 uint64_t line=4ULL<<((REG(ctr_el0)>>16)&15);
 for(uint64_t p=a&~(line-1);p<a+n;p+=line)__asm__ volatile("dc civac, %0"::"r"(p):"memory");
 __asm__ volatile("dsb sy":::"memory");
}
static void clean(uint64_t a,uint64_t n){
 uint64_t line=4ULL<<((REG(ctr_el0)>>16)&15);
 for(uint64_t p=a&~(line-1);p<a+n;p+=line)__asm__ volatile("dc cvac, %0"::"r"(p):"memory");
 __asm__ volatile("dsb sy":::"memory");
}
static __attribute__((noreturn)) void stop(void){for(;;)__asm__ volatile("wfe");}
EStatus efi_main(Handle image,struct efi_st *st){
 if(!st||!st->out||!st->bs)return EFI_INVALID_PARAMETER;
 con=st->out;struct efi_bs *bs=st->bs;const char *why="UNKNOWN\n";
 if(!trust(st)||!open_log(image,bs))return EFI_DEVICE_ERROR;
 if(!line_log("BM1031 START V1\n")||!line_log("TRUST_PASS\n"))goto fail;
 uint64_t el=REG(CurrentEL);
 if(!field("NATIVE_BOOT_POLICY",BM_NATIVE_BOOT))goto fail;
 if(!field("CURRENT_EL",el>>2)||el!=4){why="EL_FAIL\n";goto fail;}
 uint64_t sctlr=REG(sctlr_el1),tcr=REG(tcr_el1),mair=REG(mair_el1),old=REG(ttbr0_el1);
 if(!(sctlr&1)||(sctlr&(1ULL<<25))||(tcr&((1ULL<<37)|(1ULL<<39)|(1ULL<<40)|(1ULL<<59)))){why="TCR_FAIL\n";goto fail;}
 struct ak_elf e;struct screen fb;
 if(!ak_elf_parse(ak_embedded_kernel,sizeof ak_embedded_kernel,&e)||!get_screen(bs,&fb)){why="ELF_OR_GOP_FAIL\n";goto fail;}
 extern const unsigned char bm_fw_cdsp_start[],bm_fw_cdsp_end[],bm_fw_dtb_start[],bm_fw_dtb_end[];
 uint64_t ha,kbase,stack,map,root,fwram,dmaram,poolraw,pooltables;
 if(!alloc(bs,1,&ha)||!alloc(bs,e.span/4096,&kbase)||!alloc(bs,STACK_PAGES,&stack)||
    !alloc(bs,MAP_PAGES,&map)||!alloc(bs,AK_MMU_PAGES,&root)||!alloc(bs,BM_FW_BYTES/4096,&fwram)||!alloc(bs,BM_DMA_CANDIDATE_PAGES,&dmaram)||
    !alloc(bs,BM_POOL_TABLES/4096,&pooltables)||!alloc(bs,(BM_POOL_BYTES+BM_POOL_BLOCK)/4096,&poolraw)){why="ALLOC_FAIL\n";goto fail;}
 struct ak_bootinfo model={0};
 if(!surface_load(image,bs,&model,alloc,model_msg,model_field)||!log_good){why="MODEL LOAD FAIL\n";goto fail;}
 if(!ak_mmu_init(&mmu,root,AK_MMU_PAGES,tcr,mair)||root==(old&AK_ADDR_MASK)){why="MMU_INIT_FAIL\n";goto fail;}
 unsigned attr=0,sh=0;
 for(unsigned i=0;i<nr;i++){
  unsigned a,h;
  if(!attrs(reserves[i],counts[i]*4096,1,&a,&h)||a!=0xff||(i&&h!=sh)){why="RAM_ATTR_FAIL\n";goto fail;}
  sh=h;
 }
 mmu.normal_sh=sh;
 if(!field("CPU_RAM_SH",sh)||!field("CPU_MAIR",mair)||!field("CPU_TCR",tcr))goto fail;
 uint64_t sw=(uint64_t)(uintptr_t)ak_switch&~4095ULL,se=((uint64_t)(uintptr_t)&ak_switch_end+4095)&~4095ULL;
 unsigned ssh;
 if(se<=sw||!attrs(sw,se-sw,0,&attr,&ssh)||attr!=0xff||ssh!=sh){why="SWITCH_MAP_FAIL\n";goto fail;}
 uint64_t fbase=fb.base&~4095ULL,used=((uint64_t)(fb.height-1)*fb.stride+fb.width)*4;
 if(fb.base>UINT64_MAX-used-4095){why="GOP_RANGE_FAIL\n";goto fail;}
 uint64_t fend=(fb.base+used+4095)&~4095ULL;
 for(unsigned i=0;i<nr;i++)if(fbase<reserves[i]+counts[i]*4096&&reserves[i]<fend){why="GOP_OVERLAP_FAIL\n";goto fail;}
 if(fbase<se&&sw<fend){why="GOP_SWITCH_OVERLAP\n";goto fail;}
 /* Require reserved SMEM, and fixed hardware ranges not ordinary RAM.
  * Reuse previously established identity translation attributes. */
 char ranges[4];
 if(!memory_report(bs,ranges)||ranges[2]!='R'){why="SMEM_MAP_FAIL\n";goto fail;}
 uint64_t mn=sizeof mmap,mkey=0,mds=0;uint32_t mv=0;
 if(bs->map(&mn,mmap,&mkey,&mds,&mv)||mn>sizeof mmap||
    !bm_device_nomap_read(mmap,(size_t)mn,(size_t)mds,mv,RSC_BASE,RSC_SPAN)||
    !bm_device_nomap_read(mmap,(size_t)mn,(size_t)mds,mv,QMP_BASE,QMP_SPAN)||
    !bm_device_nomap_read(mmap,(size_t)mn,(size_t)mds,mv,0x00408000,4096)){why="DEVICE_MAP_CONFLICT\n";goto fail;}
 struct bm_native_plan plan={0};
#if BM_NATIVE_BOOT
 if(!native_map((size_t)mn,(size_t)mds,mv,ranges,&plan)){why="NATIVE MAP STOP\n";goto fail;}
#else
 if(!map_same(RSC_BASE,RSC_SPAN,0,0)||!map_same(QMP_BASE,QMP_SPAN,0,0)||
    !map_same(0x00408000,4096,0,0)||!map_same(BM_SMEM_BASE,BM_SMEM_SIZE,0,1)){
  why="NPU_MAP_FAIL\n";goto fail;
 }
#endif
 for(unsigned i=0;i<e.count;i++){
  const struct ak_seg *sg=&e.seg[i];unsigned char *d=(void *)(uintptr_t)(kbase+sg->va);
  for(uint64_t j=0;j<sg->filesz;j++)d[j]=ak_embedded_kernel[sg->offset+j];
  if(!ak_map(&mmu,kbase+sg->va,sg->pages*4096,AK_READ|((sg->flags&2)?AK_WRITE:0)|((sg->flags&1)?AK_EXEC:0))){why="ELF_MAP_FAIL\n";goto fail;}
 }
 uint64_t poolbase=(poolraw+BM_POOL_BLOCK-1)&~(uint64_t)(BM_POOL_BLOCK-1);
 unsigned pool_cache=BM_NATIVE_BOOT||mmu.normal_sh!=3?BM_POOL_NC:BM_POOL_WB;
 if(!ak_map(&mmu,ha,4096,AK_READ)||!ak_map(&mmu,stack,STACK_PAGES*4096,AK_READ|AK_WRITE)||
    !ak_map(&mmu,root,AK_MMU_PAGES*4096,AK_READ)||!ak_map(&mmu,sw,se-sw,AK_READ|AK_EXEC)||
    !bm_fw_map(&mmu,fwram,mair)||
    !bm_pool_cpu_map(&mmu,mair,pooltables,poolbase,pool_cache)||
    !ak_map(&mmu,dmaram,BM_DMA_TABLE_BYTES,AK_READ)||
    !ak_map(&mmu,dmaram+BM_DMA_TABLE_BYTES,4096,AK_READ|AK_WRITE)){
  why="PRIVATE_MAP_FAIL\n";goto fail;
 }
 if(!attrs(fbase,fend-fbase,1,&attr,&sh)){why="GOP_ATTR_FAIL\n";goto fail;}
 unsigned idx=0;while(idx<8&&((mair>>(8*idx))&255)!=attr)idx++;
 if(idx==8){why="GOP_MAIR_FAIL\n";goto fail;}
 mmu.device=idx;mmu.device_sh=sh;
 if(!ak_map(&mmu,fbase,fend-fbase,AK_READ|AK_WRITE|AK_DEVICE)){why="GOP_MAP_FAIL\n";goto fail;}
 if(!ak_map(&mmu,model.model_base,model.model_pages*4096,AK_READ)||
    !ak_map(&mmu,model.runtime_base,model.runtime_bytes,AK_READ|AK_WRITE)||
    !ak_map(&mmu,model.tokenizer_base,model.tokenizer_bytes,AK_READ|AK_WRITE)){why="MODEL MAP FAIL\n";goto fail;}
 struct handoff *h=(void *)(uintptr_t)ha;
 *h=(struct handoff){.magic=BM_MAGIC,.oldroot=old,.mmu=mmu,.fb=fb,.native=plan,.model=model};
 if(!bm_fw_prepare((void *)(uintptr_t)fwram,BM_FW_BYTES,bm_fw_cdsp_start,
                   (uintptr_t)bm_fw_cdsp_end-(uintptr_t)bm_fw_cdsp_start,bm_fw_dtb_start,
                   (uintptr_t)bm_fw_dtb_end-(uintptr_t)bm_fw_dtb_start,&h->firmware)){
  why="OEM STAGING FAIL\n";goto fail;
 }
 if(!field("FW_OWNED_BASE",fwram)||!field("FW_CDSP_SPAN",h->firmware.cdsp.span)||!field("FW_CDSP_METADATA",h->firmware.cdsp.metadata)||
    !field("FW_DTB_SPAN",h->firmware.dtb.span)||!field("FW_DTB_METADATA",h->firmware.dtb.metadata)||
    !line_log("FW OWNED RAM STAGE ONLY NO PAS\n"))goto fail;
 /* BM831 observed geometry; not a live grant. Table RAM was allocated,
  * identity-checked, and disjoint from existing protected ranges.
  * Use the coherent WB/inner-shareable candidate only if CPU RAM matches.
  * The tables remain CPU RO/NX after EBS, never installed in MMU-500. */
 struct bm_smmu_geometry geom;
 int geo_ok=bm_smmu_geometry(BM_NATIVE_BOOT?plan.id0:0x4c017e75,
    BM_NATIVE_BOOT?plan.id1:0x6000004a,BM_NATIVE_BOOT?plan.id2:0x5222,
    BM_NATIVE_BOOT?plan.cr:0x2b0406,&geom);
 int dma_ok=geo_ok&&mmu.normal_sh==3&&
    bm_dma_candidate_prepare((void *)(uintptr_t)dmaram,4*4096,dmaram,BM_DMA_IOVA,&geom,&h->dma);
 if(!field("DMA_GEOMETRY_OK",geo_ok)||!field("DMA_CANDIDATE_OK",dma_ok)||
    !field("DMA_CANDIDATE_OPTIONAL",1)||!field("DMA_CANDIDATE_PA",dmaram))goto fail;
 /* The old one-page diagnostic candidate is never installed. Do not make
  * the real pool depend on its WB/inner-shareable CPU mapping. */
 int pool_ok=geo_ok&&(BM_NATIVE_BOOT?bm_pool_prepare_nc_pd_exec((void *)(uintptr_t)pooltables,BM_POOL_TABLES,pooltables,poolbase,&geom,&h->pool):
              pool_cache==BM_POOL_NC?bm_pool_prepare_nc((void *)(uintptr_t)pooltables,BM_POOL_TABLES,pooltables,poolbase,&geom,&h->pool):
              bm_pool_prepare((void *)(uintptr_t)pooltables,BM_POOL_TABLES,pooltables,poolbase,&geom,&h->pool));
 int cpu_ok=pool_ok&&bm_pool_cpu_valid(&mmu,mair,&h->pool);
 if(!field("DMA_POOL_PREPARED",pool_ok)||!field("DMA_POOL_CPU_MAP_OK",cpu_ok)||
    !field("DMA_POOL_CACHE",h->pool.cache)||!field("DMA_POOL_PD_EXEC",h->pool.pd_exec)||!field("DMA_POOL_PA",poolbase)||
    !field("DMA_POOL_ROOT",pooltables)||!field("PAS_META_NC",1))goto fail;
 if(!pool_ok||!cpu_ok){why="POOL PREPARE FAIL\n";goto fail;}
 if(dma_ok&&(!field("DMA_TABLE_ROOT",h->dma.root_pa)||!field("DMA_DATA_PA",h->dma.data_pa)||
             !field("DMA_CANDIDATE_IOVA",h->dma.iova)||!field("DMA_CANDIDATE_BUS",h->dma.bus)))goto fail;
 /* Reuse the proven Command DB admission and guarded-copy path, exactly
  * once for new BCM metadata and the current ARC plan. Neither is a vote. */
 unsigned dbattr=0,dbsh=0;
 int db_ok=ranges[3]=='R' &&
     attrs(bm_npu_ranges[3].base,bm_npu_ranges[3].size,0,&dbattr,&dbsh) &&
     (dbattr==0x44||dbattr==0xff);
 if(!field("ICC_DB_ADMITTED",db_ok))goto fail;
 if(!bm_platform_icc_snapshot(ranges[3]=='R',db_ok,0,icc_field,&h->power)){
  h->power=(struct bm_platform_snapshot){0};
  if(!line_log("DB CAPTURE UNAVAILABLE NO POWER WRITES\n"))goto fail;
 }
 if(!field("ICC_SNAPSHOT_OK",h->power.icc_ok)||!field("ARC_PLAN_OK",h->power.arc_ok))goto fail;
#if BM_NATIVE_BOOT
 uint32_t missing=bm_hw_map_missing(h,mair,plan.cb);
 struct bm_icc_command cmds[BM_ICC_COUNT];
 int bcm_ok=h->power.icc_ok==1&&bm_icc_native_profile_valid(&h->power.icc);
 int arc_ok=h->power.arc_ok==1&&bm_arc_native_profile_valid(h->power.arc);
 int cmd_ok=bcm_ok&&bm_icc_boot_commands(&h->power.icc,cmds);
 int power_ok=bcm_ok&&arc_ok&&cmd_ok;
 if(!field("NATIVE_BCM_PROFILE_OK",bcm_ok)||!field("NATIVE_ARC_PROFILE_OK",arc_ok)||
    !field("NATIVE_POWER_COMMAND_OK",cmd_ok))goto fail;
 int fw_ok=bm_fw_map_valid(&mmu,h->firmware.owned_base,mair);
 if(!field("NATIVE_MAP_MISSING",missing)||!field("NATIVE_POWER_PLAN_OK",power_ok)||
    !field("NATIVE_FW_MAP_OK",fw_ok))goto fail;
 if(missing||!power_ok||!fw_ok){why="NATIVE PRECHECK STOP\n";goto fail;}
 /* BM831 GIC read survey already passed; the native backend polls IPCC.
  * Do not repeat the old observation-only survey. */
#else
 if(!preflight(bs))goto fail;
#endif
 if(!log_good)goto fail;
 if(bs->watchdog(0,0,0,0)){why="WATCHDOG_FAIL\n";goto fail;}
 if(!field("ROOT_PAGES_USED",mmu.used)||!line_log("BM1031 PRE EBS READY\n"))goto fail;
 /* Last persistent record, no EFI I/O after EBS. */
 logfile->flush(logfile);logfile->close(logfile);logfile=0;
 clean(model.model_base,model.model_pages*4096);
 clean(kbase,e.span);clean(root,AK_MMU_PAGES*4096);clean(ha,4096);clean(fwram,BM_FW_CDSP_META_OFF);clean_invalidate(fwram+BM_FW_CDSP_META_OFF,2*BM_FW_META_CAP);clean(dmaram,4*4096);if(pool_cache==BM_POOL_NC){clean_invalidate(pooltables,BM_POOL_TABLES);clean_invalidate(poolbase,BM_POOL_BYTES);}else{clean(pooltables,BM_POOL_TABLES);clean(poolbase,BM_POOL_BYTES);}
 __asm__ volatile("ic iallu; dsb sy; isb":::"memory");
 for(unsigned j=0;j<4;j++){
  uint64_t n=MAP_PAGES*4096,key=0,ds=0;uint32_t ver=0;
  if(bs->map(&n,(void *)(uintptr_t)map,&key,&ds,&ver)||!n||n>MAP_PAGES*4096||ds<40||n%ds||ver!=1)stop();
#if BM_NATIVE_BOOT
  char final[4];bm_npu_map((const void *)(uintptr_t)map,(size_t)n,(size_t)ds,ver,final);
  for(unsigned z=0;z<4;z++)if(final[z]!='R')stop();
  if(!bm_device_nomap_read((const void *)(uintptr_t)map,(size_t)n,(size_t)ds,ver,BM_NATIVE_SMMU_BASE,BM_NATIVE_SMMU_SIZE)||
     !bm_device_nomap_read((const void *)(uintptr_t)map,(size_t)n,(size_t)ds,ver,BM_SMEM_LOCK,4096)||
     !bm_device_nomap_read((const void *)(uintptr_t)map,(size_t)n,(size_t)ds,ver,RSC_BASE,RSC_SPAN)||
     !bm_device_nomap_read((const void *)(uintptr_t)map,(size_t)n,(size_t)ds,ver,QMP_BASE,QMP_SPAN)||
     !bm_device_nomap_read((const void *)(uintptr_t)map,(size_t)n,(size_t)ds,ver,0x00408000,4096))stop();
#endif
  EStatus rc=bs->exit_boot(image,key);
  if(!rc)ak_switch(root,stack+STACK_PAGES*4096,kbase+e.entry,h);
  if(rc!=EFI_INVALID_PARAMETER)stop();
 }
 stop();
 fail:
 line_log(why);
 if(logfile){logfile->flush(logfile);logfile->close(logfile);}
 while(nr){--nr;bs->free(reserves[nr],counts[nr]);}
 return EFI_DEVICE_ERROR;
}
