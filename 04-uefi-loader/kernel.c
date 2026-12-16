#ifndef GEMMA_SMP_TEST
#define GEMMA_SMP_TEST 0
#endif
#ifndef BOOT_SELFTEST
#define BOOT_SELFTEST 0
#endif
#ifndef GEMMA_SELFTEST
#define GEMMA_SELFTEST 0
#endif
/* v1.6.0: 独立カーネル、メモリ管理、SMP推論、シリアル対話。 */
typedef unsigned long long U;
typedef unsigned short C;
typedef void *P;
typedef U S;
#define EFIAPI __attribute__((ms_abi))
typedef struct { unsigned type,pad; U phys,virt,pages,attr; } DESC;
#include "bootinfo.h"
#include "ramfs.h"
#include "cpu_topology.h"
#include "hal/hal_platform.h"
static inline void idle(void){hal_idle();}
static inline void put(char c){hal_serial_put(c);}
static inline void cpuid(unsigned l,unsigned s,unsigned *a,unsigned *b,unsigned *c,unsigned *d){hal_cpuid(l,s,a,b,c,d);}
static inline U ticks(void){return hal_ticks();}
static inline U timer_hz(void){return hal_timer_hz();}
static void msg(const char *s){while(*s)put(*s++);}
static void hx(U x){msg("0x");for(int i=60;i>=0;i-=4)put("0123456789ABCDEF"[(x>>i)&15]);}
static void field(const char *s,U x){msg(s);hx(x);msg("\r\n");}
static U checksum(const unsigned char *p,U n){U h=14695981039346656037ULL;for(U i=0;i<n;i++)h=(h^p[i])*1099511628211ULL;return h;}
/* 独自 GDT/IDT。割り込みは無効のまま、同期例外のみ試験する。 */
#include "hal/x86_64/tables.h"
extern void EFIAPI test_ud(void), test_bp(void);
extern char ud_fault,ud_resume,bp_resume;
static volatile unsigned test_state,seen_ud,seen_bp;
/* frame: vector,error,RIP,CS,RFLAGS,RSP,SS (64bit CPU frame). */
void EFIAPI exception_dispatch(U *f){
 U v=f[0];field("Exception vector: ",v);field("Error code: ",f[1]);field("RIP: ",f[2]);
 if(v==14){U cr2=hal_cr2();field("CR2: ",cr2);}
 if(v==6&&test_state==1&&f[2]==(U)&ud_fault){seen_ud=1;f[2]=(U)&ud_resume;return;}
 if(v==3&&test_state==2&&f[2]==(U)&bp_resume){seen_bp=1;return;}
 msg("[FATAL] Unexpected exception; power off VM.\r\n");for(;;)idle();
}
static int exception_init(void){
 U cr0,cr4;hal_control_read(&cr0,&cr4);
 if((cr0&12)||!(cr4&512)){msg("[FAIL] FXSAVE prerequisites\r\n");return 0;}
 for(unsigned i=0;i<256;i++){U a=exception_vectors[i];idt[i]=hal_gate(a);}
 DTR gd={sizeof(gdt)-1,(U)gdt},id={sizeof(idt)-1,(U)idt},actual_gd,actual_id;
 hal_tables_install();
 unsigned short cs,ds,ss;hal_tables_read(&actual_gd,&actual_id,&cs,&ds,&ss);
 field("GDTR base: ",actual_gd.base);field("IDTR base: ",actual_id.base);field("CS: ",cs);field("DS: ",ds);field("SS: ",ss);
 if(actual_gd.base!=gd.base||actual_gd.limit!=gd.limit||actual_id.base!=id.base||actual_id.limit!=id.limit||cs!=8||ds!=16||ss!=16)return 0;
 msg("[PASS] Independent GDT and IDT\r\n");
 if(!BOOT_SELFTEST)return 1;
 test_state=1;test_ud();test_state=0;if(!seen_ud)return 0;msg("[PASS] UD exception recovered\r\n");
 test_state=2;test_bp();test_state=0;if(!seen_bp)return 0;msg("[PASS] BP exception recovered\r\n");return 1;
}
/* Conventional Memory のみを管理する。低位1MiBとMMIO窓は除外。 */
#include "identity_plan.h"
static U identity_limit;
#define LIMIT identity_limit
#define HIGH 0x100000000ULL
#define MAX_REGIONS 64
struct region { U base,cur,end; };
static struct region regions[MAX_REGIONS];
static unsigned nr;
static int add_region(U a,U b){
 if(a>=b)return 1;
 if(nr==MAX_REGIONS)return 0;
 for(unsigned i=0;i<nr;i++)if(a<regions[i].end&&b>regions[i].base)return 0;
 regions[nr++]=(struct region){a,a,b};return 1;
}
static int overlaps(U a,U b,U p,U n){return n&&(p>=LIMIT||n>LIMIT-p||(a<p+n&&p<b));}
static int allocator_init(BOOTINFO *bi){
 nr=0;
 for(U i=0;i<bi->map_bytes;i+=bi->descriptor_bytes){
  DESC *d=(DESC*)(bi->map_address+i);if(d->type!=7||!d->pages)continue;
  U a=d->phys;if((a&4095)||d->pages>(~0ULL-a)/4096)return 0;
  U b=a+d->pages*4096;if(a>=LIMIT)continue;if(b>LIMIT)b=LIMIT;
  if(a<0x100000)a=0x100000;
  if(a>=b)continue;
  /* 予約済み領域との重複は異常として停止。 */
  if(overlaps(a,b,bi->model_address,bi->model_bytes)||overlaps(a,b,bi->kernel_cr3,bi->identity_table_pages*4096)||overlaps(a,b,bi->stack_base,65536)||overlaps(a,b,(U)bi,sizeof(*bi))||overlaps(a,b,bi->map_address,bi->map_bytes))return 0;
  /* ELFの実使用範囲はリンカシンボルから取得。 */
  extern char kernel_end;
  if(overlaps(a,b,0x2000000,(U)&kernel_end-0x2000000))return 0;
  if(a<0xf0000000ULL&&!add_region(a,b<0xf0000000ULL?b:0xf0000000ULL))return 0;
  if(b>HIGH&&!add_region(a>HIGH?a:HIGH,b))return 0;
 }
 return nr!=0;
}
/* 高位優先、同じ優先度なら最大空き領域から確保。失敗時は状態不変。 */
static void *allocate(U n,U align){
 if(!n||!align||(align&(align-1))||align>LIMIT)return 0;
 int best=-1;U addr=0;
 for(unsigned i=0;i<nr;i++){
  struct region *r=&regions[i];U p=(r->cur+align-1)&~(align-1);
  if(p>r->end||n>r->end-p)continue;
  if(best<0||(r->base>=HIGH&&regions[best].base<HIGH)||((r->base>=HIGH)==(regions[best].base>=HIGH)&&r->end-r->cur>regions[best].end-regions[best].cur)){best=i;addr=p;}
 }
 if(best<0)return 0;
 regions[best].cur=addr+n;volatile unsigned char *p=(volatile unsigned char*)addr;for(U i=0;i<n;i++)p[i]=0;return (void*)addr;
}
static U vm_live_free(void);
static U free_bytes(void){U n=vm_live_free();for(unsigned i=0;i<nr;i++)n+=regions[i].end-regions[i].cur;return n;}
static int allocator_test(void){
 U before=free_bytes();field("Allocator regions: ",nr);field("Allocator free bytes: ",before);
 for(unsigned i=0;i<nr;i++){field("Region base: ",regions[i].base);field("Region end: ",regions[i].end);}
 volatile U *p=allocate(4096,4096);if(!p||(U)p<HIGH||((U)p&4095))return 0;
 field("High allocation: ",(U)p);for(unsigned i=0;i<512;i++)if(p[i])return 0;
 for(unsigned i=0;i<512;i++)p[i]=0xa55aa55a12340000ULL+i;
 for(unsigned i=0;i<512;i++)if(p[i]!=0xa55aa55a12340000ULL+i)return 0;
 msg("[PASS] High allocation and read/write\r\n");
 /* 一時的に高位領域を満杯扱いにして低位へのフォールバックを検証。 */
 U saved[MAX_REGIONS];for(unsigned i=0;i<nr;i++){saved[i]=regions[i].cur;if(regions[i].base>=HIGH)regions[i].cur=regions[i].end;}
 volatile U *q=allocate(4096,4096);int ok=q&&(U)q<HIGH&&!((U)q&4095);
 if(ok){for(unsigned i=0;i<512;i++)if(q[i])ok=0;q[0]=0x123456789abcdef0ULL;if(q[0]!=0x123456789abcdef0ULL)ok=0;field("Fallback allocation: ",(U)q);}
 for(unsigned i=0;i<nr;i++)regions[i].cur=saved[i];if(!ok)return 0;
 msg("[PASS] Low fallback allocation\r\n");
 U remaining=free_bytes();if(allocate(LIMIT,4096)||allocate(1,3)||allocate(0,1)||free_bytes()!=remaining)return 0;
 msg("[PASS] OOM and invalid request\r\n");
 field("Allocator free after tests: ",remaining);return 1;
}
/* Experimental VM pool: exclusively carved from the legacy allocator.
 * Run before AP startup; no remote page walks or TLB shootdown required. */
#include "memory_manager.h"
static struct pm_state vm_test_pm;
static struct vm_manager vm_test_manager;
static struct mmu vm_test_mmu;
static int vm_boot_test(BOOTINFO *bi){
 U saved[MAX_REGIONS];for(unsigned i=0;i<nr;i++)saved[i]=regions[i].cur;
 U before=free_bytes();
 U pool=(U)allocate(8*1024*1024,4096);if(!pool)return 0;
 pm_init(&vm_test_pm);
 if(!pm_add(&vm_test_pm,pool,pool+3*1024*1024)||
    !pm_add(&vm_test_pm,pool+4*1024*1024,pool+8*1024*1024))return 0;
 vm_test_mmu=(struct mmu){bi->kernel_cr3,&vm_test_pm,x86_identity_access,x86_invalidate_local};
 if(!vm_init(&vm_test_manager,&vm_test_mmu))return 0;
 pm_addr a,p,prev=0;int gap=0;pm_addr total=pm_free_bytes(&vm_test_pm);
 const U bytes=5*1024*1024;
 if(!vm_alloc(&vm_test_manager,bytes,4096,&a))return 0;
 volatile unsigned char *v=(volatile unsigned char*)a;
 for(U i=0;i<bytes;i+=4096){
  if(!mmu_lookup(&vm_test_mmu,a+i,&p,0))return 0;
  if(i&&p!=prev+4096)gap=1;prev=p;
  if(v[i]||v[i+4095])return 0;
  v[i]=(unsigned char)(i/4096);v[i+4095]=0xa5;
  if(*(volatile unsigned char*)p!=v[i])return 0;
 }
 for(U i=0;i<bytes;i+=4096)if(v[i]!=(unsigned char)(i/4096)||v[i+4095]!=0xa5)return 0;
 if(!gap||!vm_release(&vm_test_manager,a,bytes)||vm_release(&vm_test_manager,a,bytes)||
    pm_free_bytes(&vm_test_pm)!=total||mmu_lookup(&vm_test_mmu,a,&p,0))return 0;
 if(!vm_alloc(&vm_test_manager,4096,4096,&a)||*(volatile U*)a||!vm_release(&vm_test_manager,a,4096))return 0;
 if(pm_free_bytes(&vm_test_pm)!=total||((volatile U*)bi->kernel_cr3)[128])return 0;
 for(unsigned i=0;i<nr;i++)regions[i].cur=saved[i];
 if(free_bytes()!=before)return 0;
 msg("[PASS] VM fragmented mapping, read/write, release and reuse\r\n");return 1;
}
/* SysV ABI: existing NASM inference primitives and allocator contract. */
static int vm_live;
static U vm_live_free(void){return vm_live?pm_free_bytes(&vm_test_pm):0;}
static void *inference_allocate(U n,U align){
 if(!vm_live)return allocate(n,align);
 if(!n||n>vm_live_free())return 0;
 pm_addr a;return vm_alloc(&vm_test_manager,n,align,&a)?(void*)a:0;
}
static int inference_owned(U a,U n){
 for(unsigned i=0;i<VM_CAP;i++)if(vm_test_manager.records[i].base==a&&vm_test_manager.records[i].bytes==n)return 1;
 return 0;
}
static U inference_release(void *p,U n);
void *sys_mmap_anon(U n){void *p=inference_allocate(n,64);return p?p:(void*)~0ULL;}
U sys_munmap(void *p,U n){return inference_release(p,n);}
static void vm_report(void){
 U bytes=0,count=0;for(unsigned i=0;i<VM_CAP;i++)if(vm_test_manager.records[i].base){bytes+=vm_test_manager.records[i].pages*4096;count++;}
 field("[mem] Identity limit: ",LIMIT);
 field("VM mapped data bytes: ",bytes);field("VM allocations: ",count);field("VM physical free bytes: ",vm_live_free());
 if(vm_live){struct pm_stats st;pm_get_stats(&vm_test_pm,&st);
  field("[mem] Low free bytes: ",st.low_bytes);field("[mem] High free bytes: ",st.high_bytes);
  field("[mem] Largest physical extent: ",st.largest_bytes);field("[mem] Free physical extents: ",st.free_extents);
  field("[mem] Used physical extents: ",st.used_extents);
 }

}
extern float dot_f32_avx2(const float*,const float*,U);
extern void matmul_set_fp16(U);
extern void dequant_row_q8_0(const void*,float*,U);
extern unsigned cpu_vector_test(void);
#include "cpu_features.h"
static struct cpu_caps boot_cpu;
static int cpu_init(int bsp){
 struct cpu_caps cap={0};
 unsigned a,b,c,d;cpuid(0,0,&a,&b,&c,&d);cap.max_leaf=a;if(a<13)return 0;
 cpuid(1,0,&a,&b,&c,&d);cap.ecx1=c;cap.edx1=d;field("CPUID.1 ECX: ",c);field("CPUID.1 EDX: ",d);
 cpuid(7,0,&a,&b,&c,&d);cap.ebx7=b;field("CPUID.7 EBX: ",b);
 cpuid(13,0,&a,&b,&c,&d);cap.xstate=a;
 cap.hardware=cpu_hardware(cap);if(!cpu_fast_candidate(cap))return 0;
 U cr0,cr4;hal_control_read(&cr0,&cr4);hal_simd_enable(cr0,cr4);
 cpuid(1,0,&a,&b,&c,&d);cap.osxsave=!!(c&(1U<<27));
 hal_control_read(&cr0,&cr4);if(!cap.osxsave||!(cr4&(1ULL<<18)))return 0;
 cap.xcr0=hal_xcr0();field("XCR0: ",cap.xcr0);
 cap.usable=cpu_usable(cap,cr0,cr4);
 if(cap.xcr0!=7||(cap.usable&CPU_FAST_REQUIRED)!=CPU_FAST_REQUIRED)return 0;
 hal_fp_reset();cap.executed=!!cpu_vector_test();
 if(!cap.executed)return 0;if(bsp)boot_cpu=cap;msg("[PASS] SSE2 AVX AVX2 FMA F16C execution\r\n");return 1;
}
static int runtime_test(void){
 float *p=sys_mmap_anon(4096);if((U)p==~0ULL||((U)p&63))return 0;
 for(unsigned i=0;i<1024;i++)if(p[i]!=0)return 0;
 for(unsigned i=0;i<32;i++){p[i]=2;p[32+i]=3;}
 if(dot_f32_avx2(p,p+32,32)!=192.0f)return 0;
 msg("[PASS] Original NASM dot_f32_avx2\r\n");
 unsigned char *row=(unsigned char*)(p+64);for(unsigned i=0;i<32;i++)row[i]=2;row[32]=0;row[33]=0x38;
 matmul_set_fp16(1);dequant_row_q8_0(row,p+80,32);
 for(unsigned i=0;i<32;i++)if(p[80+i]!=1.0f)return 0;
 msg("[PASS] Original NASM Q8_0 FP16 dequant\r\n");
 if(sys_mmap_anon(0)!=(void*)~0ULL||sys_mmap_anon(LIMIT)!=(void*)~0ULL)return 0;
 field("Runtime allocation: ",(U)p);msg("[PASS] SysV allocator bridge\r\n");return 1;
}
/* Existing transformer uses SysV ABI. Single-core dispatch, same as BIOS BSP path. */
extern void quantize_x_q8_0(const float*,U);
extern void matmul_q8_0_range(const void*,const float*,float*,U,U,U);
extern void gqa_attn_range(U,U,U,U,U);
static unsigned inference_cores=1;
static BootConfig runtime_config;
#include "numeric_backend.h"
#include "hal/x86_64/numeric_fast.h"
/* Selected once before serving any inference; never changed while AP jobs exist. */
static unsigned numeric_mode, numeric_fp16;
static int numeric_range(const void *w,const float *x,float *o,U k,U first,U last){
 if(numeric_mode==NUM_COMPAT)return num_compat_range(w,x,o,k,first,last,numeric_fp16);
 return hal_numeric_fast_range(w,x,o,k,first,last);
}
static void numeric_report(void){msg(numeric_mode==NUM_COMPAT?"[backend] COMPAT (FP32 Q8 projection; other operators unchanged)\r\n":"[backend] FAST (NASM)\r\n");}
static void numeric_activate(unsigned fp16){numeric_fp16=fp16;numeric_mode=runtime_config.numeric_backend;numeric_report();}

static unsigned online_cores=1;
/* BSP-only profiling; APs read the published active count. */
static unsigned active_cores=1;
static int profiling=0;
typedef struct { U jobs, publish, compute, wait, total; } Profile;
static Profile profiles[2];
static void publish_cores(void){if(__atomic_load_n(&active_cores,__ATOMIC_RELAXED)!=inference_cores)__atomic_store_n(&active_cores,inference_cores,__ATOMIC_RELEASE);}
static void profile_report(U hz);
static void ap_counts(void);
static int ap_set_awake(unsigned cores);
static U parallel_jobs,attention_jobs,parallel_hz;
static int parallel_matmul(const void*,const float*,float*,U,U,U);
static int ap_available(void);
static int parallel_attention(U,U,U,U,U);
void tp_matmul_q8_0(const void *w,const float *x,float *out,U m,U k){
 quantize_x_q8_0(x,k);
 if(inference_cores>1 && m>=2){
  if(!parallel_matmul(w,x,out,m,k,parallel_hz)){msg("[FAIL] Inference AP job; power off VM.\r\n");for(;;)idle();}
  parallel_jobs++;
 }else if(!numeric_range(w,x,out,k,0,m)){msg("[FAIL] Numeric range\r\n");for(;;)idle();}
}
void tp_gqa_attn(U base,U pos,U scale,U heads){
 if(inference_cores>1 && heads>=2){
  if(!parallel_attention(base,pos,scale,heads,parallel_hz)){msg("[FAIL] Attention AP job; power off VM.\r\n");for(;;)idle();}
  attention_jobs++;
 }else gqa_attn_range(base,pos,scale,0,heads);
}
extern long long model_init(const void*,U,U);
extern unsigned char g_ctx[];
/* Offsets are generated from the actual NASM constants at build time. */
#include "ctx_offsets.h"
static U get64(const void *p,unsigned off){const unsigned char *b=(const unsigned char*)p+off;U v=0;for(unsigned i=0;i<8;i++)v|=(U)b[i]<<(8*i);return v;}
static unsigned get32(const void *p,unsigned off){const unsigned char *b=(const unsigned char*)p+off;return (unsigned)b[0]|((unsigned)b[1]<<8)|((unsigned)b[2]<<16)|((unsigned)b[3]<<24);}
#define H(x) get32(m,HDR_##x)
#define Q(x) get64(m,HDR_##x)
#define C(x) get64(g_ctx,CTX_##x)
static int zero_range(U p,U n){volatile const U *q=(volatile const U*)p;for(U i=0;i<n/8;i++)if(q[i])return 0;return 1;}
#include "gemma_runtime.h"
#include "workspace_plan.h"
#include "gemma_tokenizer.h"
#include "gemma_tokenizer_boot.inc"
#include "gemma_chat_boot.inc"
static GemmaRuntime gemma;
/* Dump all elements as exact IEEE754 bits for host-side comparison. */
static int gemma_dump(const char *name,const float *x,unsigned n){
 msg(name);msg(":");
 for(unsigned i=0;i<n;i++){
  union {float f;unsigned u;} b={.f=x[i]};
  if((b.u&0x7f800000)==0x7f800000){msg("\r\n[FAIL] Nonfinite Gemma vector\r\n");return 0;}
  if(i)put(',');
  for(int j=28;j>=0;j-=4)put("0123456789ABCDEF"[(b.u>>j)&15]);
 }
 msg("\r\n");return 1;
}
/* Read-only snapshots of NASM activation buffers, BSP only. */
extern signed char q8_xq[];
extern float q8_xs[];
static int diag_on,diag_bad;
void gemma_diag(const char *name,const float *x,unsigned n,unsigned quant){
 if(!diag_on)return;
 msg("G177B_STAGE: ");msg(name);msg("\r\n");
 if(!gemma_dump("G177B_INPUT",x,n))diag_bad=1;
 if(quant){
  unsigned csr=hal_mxcsr();field("G177B_MXCSR: ",csr);
  float q[2048];if(n>2048){diag_bad=1;return;}for(unsigned i=0;i<n;i++)q[i]=(float)q8_xq[i];
  if(!gemma_dump("G177B_Q",q,n)||!gemma_dump("G177B_SCALE",q8_xs,n/32))diag_bad=1;
 }
}
static int gemma_embedding_test(void){
 static const unsigned tokens[]={2,85141,25057};
 for(unsigned i=0;i<3;i++){
  field("GEMMA_TOKEN: ",tokens[i]);
  if(!gemma_embed(&gemma,tokens[i]))return 0;
  if(!gemma_dump("GEMMA_EMBED",gemma.x,640))return 0;
  gemma_rmsnorm(gemma.normed,gemma.x,gemma.layer[0].norm[0],640);
  if(!gemma_dump("GEMMA_NORM",gemma.normed,640))return 0;
 }
 return !gemma_embed(&gemma,262144);
}
/* Deterministic binary-exact synthetic cache, distinct by layer and position. */
static int gemma_attention_test(void){
 static const unsigned positions[]={0,1,511,512,513,2047};
 for(unsigned layer=0;layer<=5;layer+=5){
  field("G175_LAYER: ",layer);
  for(unsigned t=0;t<GEMMA_CTX;t++){
   for(unsigned d=0;d<256;d++){
    gemma.key[d]=((int)((t*13+d*7+layer*3)%31)-15)*0.0625f;
    gemma.value[d]=((int)((t*17+d*11+layer*5)%37)-18)*0.125f;
   }
   if(!gemma_cache_store(&gemma,layer,t))return 0;
  }
  for(unsigned h=0;h<4;h++)for(unsigned d=0;d<256;d++)
   gemma.q[h*256+d]=((int)((h*19+d*3+layer)%29)-14)*0.125f;
  if(!gemma_dump("G175_Q",gemma.q,1024))return 0;
  for(unsigned i=0;i<6;i++){
   unsigned pos=positions[i];field("G175_POS: ",pos);
   if(!gemma_attention(&gemma,layer,pos)||!gemma_dump("G175_ATTN",gemma.attn,1024))return 0;
   if(!gemma_o_proj(&gemma,layer)||!gemma_dump("G175_O",gemma.residual,640))return 0;
  }
 }
 /* Invalid requests must be rejected before touching cache. */
 return !gemma_cache_store(&gemma,18,0)&&!gemma_cache_store(&gemma,0,2048)&&!gemma_attention(&gemma,18,0)&&!gemma_attention(&gemma,0,2048)&&!gemma_o_proj(&gemma,18);
}
/* Stage-local checks with exact synthetic layer input and O projection. */
static int gemma_mlp_test(void){
 for(unsigned i=0;i<257;i++)gemma.gate[i]=gemma_gelu(((int)i-128)*0.125f);
 if(!gemma_dump("G176_GELU",gemma.gate,257))return 0;
 for(unsigned layer=0;layer<=5;layer+=5){
  field("G176_LAYER: ",layer);
  for(unsigned i=0;i<640;i++){
   gemma.x[i]=((int)((i*7+layer)%41)-20)*0.0625f;
   gemma.residual[i]=((int)((i*13+layer)%37)-18)*0.125f;
  }
  if(!gemma_post_attention(&gemma,layer)||!gemma_dump("G176_X1",gemma.x,640)||!gemma_dump("G176_PRE",gemma.normed,640))return 0;
  if(!gemma_mlp_project(&gemma,layer)||!gemma_dump("G176_GATE",gemma.gate,2048)||!gemma_dump("G176_UP",gemma.up,2048))return 0;
  gemma_mlp_activate(&gemma);
  if(!gemma_dump("G176_PRODUCT",gemma.gate,2048))return 0;
  if(!gemma_mlp_down(&gemma,layer)||!gemma_dump("G176_DOWN",gemma.residual,640))return 0;
  if(!gemma_post_mlp(&gemma,layer)||!gemma_dump("G176_POST",gemma.normed,640)||!gemma_dump("G176_X2",gemma.x,640))return 0;
 }
 return 1;
}
/* Gemma 270M layout only; never call the Qwen runtime. */
static void profile_ms(const char *,U,U);
extern U argmax_f32(const float *,U);
#if GEMMA_SELFTEST
/* Guard every arena buffer, preserve past KV and check untouched future KV. */

static U gptr[13],gfree,gstack;
static U oldkv[18][2],replay[2];
static U guardword=0xA55A39C7D24E81B6ULL;
static int gguard(int init){
 float *slots[]={gemma.k,gemma.v,gemma.x,gemma.residual,gemma.normed,gemma.q,gemma.key,gemma.value,gemma.attn,gemma.gate,gemma.up,gemma.scores,gemma.logits};
 U p=(U)gemma.arena;
 for(unsigned i=0;i<13;i++){
  p=(p+63)&~63ULL;
  if((U)slots[i]!=p+64||(!init&&gptr[i]!=(U)slots[i]))return 0;
  if(init)gptr[i]=(U)slots[i];
  volatile U *lo=(volatile U*)p,*hi=(volatile U*)(p+64+gemma.sizes[i]);
  for(unsigned j=0;j<8;j++){if(init){lo[j]=guardword;hi[j]=guardword;}else if(lo[j]!=guardword||hi[j]!=guardword){field("Guard slot: ",i);return 0;}}
  p+=gemma.sizes[i]+128;
 }
 U rsp=hal_stack_pointer();
 return ((p+63)&~63ULL)==(U)gemma.arena+gemma.arena_bytes&&rsp>=gstack+64&&rsp<gstack+65536&&free_bytes()==gfree&&*(volatile U*)gstack==guardword;
}
/* Two fixed prompts, independent cache reset and deterministic replay. */
static const unsigned hello[]={2,105,2364,107,85141,106,107,105,4368,107};
static const unsigned sushi[]={2,105,2364,107,25057,237010,184492,236945,71394,142122,113040,15142,236924,106,107,105,4368,107};
static U history[18][2], hashes[2][32];
static unsigned generated[2][32], counts[2];
static int gemma_forward_test(void){
 gfree=free_bytes();if(!gguard(1))return 0;
 for(unsigned test=0;test<2;test++)for(unsigned run=0;run<2;run++){
  const unsigned *prompt=test?sushi:hello;unsigned n=test?sizeof(sushi)/sizeof(*sushi):sizeof(hello)/sizeof(*hello);
  for(unsigned i=0;i<13;i++)for(U j=0;j<gemma.sizes[i]/8;j++)((volatile U*)gptr[i])[j]=0;
  unsigned token=prompt[0],count=0,pos=0;field("G178_CASE: ",test);field("G178_RUN: ",run);
  for(;pos<n+32-1;pos++){
   if(pos<n)token=prompt[pos];
   if(!gemma_embed(&gemma,token))return 0;
   for(unsigned l=0;l<18;l++){
    U off=(U)l*GEMMA_CTX*256;U bytes=(U)pos*1024;
    history[l][0]=checksum((unsigned char*)(gemma.k+off),bytes);history[l][1]=checksum((unsigned char*)(gemma.v+off),bytes);
   }
   for(unsigned l=0;l<18;l++){
    if(!gemma_forward_layer(&gemma,l,pos)||!gguard(0))return 0;
   }
   for(unsigned l=0;l<18;l++){
    U off=(U)l*GEMMA_CTX*256;U bytes=(U)pos*1024;
    if(history[l][0]!=checksum((unsigned char*)(gemma.k+off),bytes)||history[l][1]!=checksum((unsigned char*)(gemma.v+off),bytes))return 0;
   }
   if(pos+1<n)continue;
   if(!gemma_finish(&gemma)||!gguard(0))return 0;
   for(unsigned i=0;i<262144;i++){union{float f;unsigned u;} b={.f=gemma.logits[i]};if((b.u&0x7f800000)==0x7f800000)return 0;}
   U hash=checksum((unsigned char*)gemma.logits,1048576);unsigned best=(unsigned)argmax_f32(gemma.logits,262144);
   if(best>=262144)return 0;
   if(run){if(count>=counts[test]||generated[test][count]!=best||hashes[test][count]!=hash)return 0;}
   else {generated[test][count]=best;hashes[test][count]=hash;}
   field("G178_POS: ",pos);field("G178_TOKEN: ",best);field("G178_HASH: ",hash);
   if(!run){float sample[257];for(unsigned i=0;i<256;i++)sample[i]=gemma.logits[i*1024];sample[256]=gemma.logits[best];if(!gemma_dump("G178_SAMPLE",sample,257))return 0;}
   count++;token=best;if(best==1||best==106||count==32)break;
  }
  if(run){if(count!=counts[test])return 0;}else counts[test]=count;
  for(unsigned l=0;l<18;l++){U off=((U)l*GEMMA_CTX+pos+1)*256;U bytes=(GEMMA_CTX-pos-1ULL)*1024;if(!zero_range((U)(gemma.k+off),bytes)||!zero_range((U)(gemma.v+off),bytes))return 0;}
  field("G178_COUNT: ",count);
 }
 msg("[PASS] Gemma generation guards, past/future KV and replay hashes\r\n");return 1;
}
#endif
static int gemma_layout(const void *m,U n){
 if(n<128||H(MAGIC)!=0x4c4d5341||H(VERSION)!=3||H(FLAGS)!=7||!((H(DIM)==640&&H(HIDDEN_DIM)==2048&&H(N_LAYERS)==18)||(H(DIM)==1152&&H(HIDDEN_DIM)==6912&&H(N_LAYERS)==26))||H(N_HEADS)!=4||H(N_KV_HEADS)!=1||H(HEAD_DIM)!=256||H(VOCAB_SIZE)!=262144||H(MAX_SEQ_LEN)!=2048||H(HT_MASK)!=0||H(EOS_1)!=1||H(EOS_2)!=106||Q(FILE_SIZE)!=n)return 0;
 if(H(RMS_EPS)!=0x358637bd||H(ROPE_THETA)!=0x49742400||get32(m,112)!=2||get32(m,116)!=512||get32(m,120)!=0x461c4000||get32(m,124)!=6)return 0;
 U t=Q(OFF_TOKENIZER),e=Q(OFF_EMBED),l=Q(OFF_LAYERS),f=Q(OFF_FINAL_NORM),stride=Q(LAYER_STRIDE);
 if(t!=128||e<=t||l<=e||f<=l||f>=n||((e|l|f|stride|n)&63)||e-t<8||!stride||stride>(f-l)/H(N_LAYERS)||l-e!=262144ULL*(H(DIM)+H(DIM)/16)||f-l!=H(N_LAYERS)*stride||n-f!=4ULL*H(DIM))return 0;
 U len=get64(m,128);if(!len||len>e-t-8||e-t-8-len>=64)return 0;
 const unsigned char *b=m;if(b[t+8]!='{')return 0;
 for(U i=t+8+len;i<e;i++)if(b[i])return 0;
 field("Gemma tokenizer JSON bytes: ",len);field("Gemma embedding offset: ",e);field("Gemma layer offset: ",l);field("Gemma layer stride: ",stride);field("Gemma final norm offset: ",f);
 msg("[PASS] Gemma ASMBIN v3 layout\r\n");return 1;
}
static int model_test(const RamFile *file){
 const void *m=file->data;U n=file->bytes;
 if(n<128||(U)m>=LIMIT||n>LIMIT-(U)m)return 0;
 /* Deliberately restrict this milestone to the known 1.7B v2 model shape. */
 if(H(MAGIC)!=0x4c4d5341||H(VERSION)!=2||H(FLAGS)!=7||H(DIM)!=2048||H(HIDDEN_DIM)!=6144||H(N_LAYERS)!=28||H(N_HEADS)!=16||H(N_KV_HEADS)!=8||H(HEAD_DIM)!=128||H(VOCAB_SIZE)!=151936||H(MAX_SEQ_LEN)<2048||H(HT_MASK)!=524287||Q(FILE_SIZE)!=n)return 0;
 U t=Q(OFF_TOKENIZER),e=Q(OFF_EMBED),l=Q(OFF_LAYERS),f=Q(OFF_FINAL_NORM),stride=Q(LAYER_STRIDE);
 U expected_stride=4*(2048*2+128*2)+ (2048+1024*2+2048+6144*2)*2176ULL+2048*6528ULL;
 if(t<128||t>=e||e>=l||l>=f||f>n||((t|e|l|f|stride)&63)||e-t<32||l-e<151936ULL*2176||stride!=expected_stride||f-l!=28*stride||n-f<8192)return 0;
 const void *tok=(const unsigned char*)m+t;U tn=e-t;
 U b=get64(tok,TOKH_OFF_B2T),o=get64(tok,TOKH_OFF_OFFSETS),v=get64(tok,TOKH_OFF_BYTES),h=get64(tok,TOKH_OFF_HT);
 if(b<32||b>o||o>v||v>h||h>tn||o-b<1024||v-o<151937ULL*4||((U)H(HT_MASK)+1)*16>tn-h)return 0;
 msg("[PASS] ASMBIN model layout\r\n");
 U planned=ws_qwen(runtime_config.context);
 field("[mem] Qwen workspace required: ",planned);
 if(!planned||!ws_fits(vm_live_free(),planned,0)){msg("[FAIL] Qwen workspace memory budget\r\n");return 0;}
 U before=free_bytes();long long rc=model_init(m,n,runtime_config.context);field("model_init result: ",(U)rc);if(rc)return 0;
 U a=C(ARENA_BASE),z=C(ARENA_SIZE),k=C(BUF_K_CACHE),vv=C(BUF_V_CACHE),kv=28ULL*runtime_config.context*1024*4;
 field("Arena base: ",a);field("Arena bytes: ",z);field("K cache: ",k);field("V cache: ",vv);field("KV cache bytes: ",2*kv);
 if(C(MMAP_BASE)!=(U)m||C(MMAP_SIZE)!=n||C(MAX_SEQ)!=runtime_config.context||C(DIM)!=2048||C(N_LAYERS)!=28||C(KV_DIM)!=1024||C(EMB_PTR)!=(U)m+e||C(LAYERS_PTR)!=(U)m+l||C(FINAL_NORM_PTR)!=(U)m+f)return 0;
 if(!inference_owned(a,z)||(a&63)||z!=planned||k<a||vv<k||vv-k!=kv||vv>a+z||kv>a+z-vv||before-free_bytes()<z)return 0;
 for(unsigned off=CTX_BUF_X;off<=CTX_BUF_PROBS;off+=8){U p=get64(g_ctx,off);if(p<a||p>=a+z||(p&63))return 0;}
 if(!zero_range(k,kv)||!zero_range(vv,kv))return 0;
 msg("[PASS] Original NASM model_init and zeroed KV cache\r\n");
 const double *freq=(const double*)C(BUF_INV_FREQ);if(freq[0]!=1.0)return 0;for(unsigned i=1;i<64;i++)if(!(freq[i]>0&&freq[i]<freq[i-1]))return 0;
 msg("[PASS] RoPE frequencies\r\n");field("Allocator free after model_init: ",free_bytes());return 1;
}
/* Fixed-token regression: original NASM forward and argmax. */
extern void transformer_forward(unsigned token,U pos,int compute_logits);
extern U argmax_f32(const float *x,U n);
static int finite_nonzero(const float *p,U n){
 int nonzero=0;for(U i=0;i<n;i++){union {float f;unsigned u;} x={p[i]};if((x.u&0x7f800000U)==0x7f800000U)return 0;if(x.u&0x7fffffffU)nonzero=1;}return nonzero;
}
static U forward_hash[4];
static int forward_test(void){
 const U vocab=C(VOCAB_SIZE),seq=runtime_config.context;float *logits=(float*)C(BUF_LOGITS);
 unsigned token=151644; /* Qwen3 IM_START */
 if(vocab!=151936||seq<4)return 0;
 for(U pos=0;pos<4;pos++){
  field("Forward position: ",pos);field("Input token: ",token);
  /* Poison logits so an incomplete write cannot silently pass. */
  for(U i=0;i<vocab;i++){union {unsigned u;float f;} x={0x7fc00000U};logits[i]=x.f;}
  transformer_forward(token,pos,1);
  if(!finite_nonzero(logits,vocab))return 0;
  U next=argmax_f32(logits,vocab),ref=0;
  for(U i=1;i<vocab;i++)if(logits[i]>logits[ref])ref=i;
  if(next>=vocab||next!=ref)return 0;
  /* FAST_Q8 cache layout: layer, KV head, position, head dimension. */
  for(U l=0;l<28;l++)for(U h=0;h<8;h++){
   U off=((l*8+h)*seq+pos)*128;
   if(!finite_nonzero((float*)C(BUF_K_CACHE)+off,128)||!finite_nonzero((float*)C(BUF_V_CACHE)+off,128))return 0;
  }
  union {float f;unsigned u;} peak={logits[next]};
  U hash=checksum((const unsigned char*)logits,vocab*4);
  field("Logits FNV1a64: ",hash);
  if(inference_cores==1)forward_hash[pos]=hash;else if(hash!=forward_hash[pos])return 0;
  field("Peak logit FP32 bits: ",peak.u);field("Next token: ",next);
  msg("[PASS] Forward logits argmax and KV cache\r\n");token=(unsigned)next;
 }
 msg("[PASS] Four consecutive NASM forward steps\r\n");return 1;
}
/* Serial REPL, SysV tokenizer bridge, BIOS-compatible incremental chat. */
extern U tok_build_chat_prompt(const char*,unsigned*,U,int,int);
extern void tok_write_stdout(unsigned);
U str_len(const char *s){U n=0;while(s[n])n++;return n;}
U sys_write_all(U fd,const char *s,U n){(void)fd;for(U i=0;i<n;i++)put(s[i]);return 0;}
static void dec(U n){char b[24];unsigned i=0;do{b[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)put(b[--i]);}
static void token_csv(const char *label,const unsigned *tokens,U n){msg(label);for(U i=0;i<n;i++){if(i)put(',');dec(tokens[i]);}msg("\r\n");}
static int eq(const char*a,const char*b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static RamFS bootfs;
static int bootfs_mount(BOOTINFO *bi){
 if(bi->config_bytes>sizeof(bi->config_data)||bi->model_bytes<128||
    !id_span(LIMIT,(U)bi,sizeof(*bi))||!id_span(LIMIT,bi->model_address,bi->model_bytes))return 0;
 if(checksum(bi->config_data,bi->config_bytes)!=bi->config_checksum)return 0;
 if(!ramfs_add(&bootfs,"/CONFIG.INI",bi->config_data,bi->config_bytes,bi->config_checksum)||
    !ramfs_add(&bootfs,"/MODEL.ASMBIN",(const void*)bi->model_address,bi->model_bytes,bi->model_checksum))return 0;
 const RamFile *f=ramfs_open(&bootfs,"/CONFIG.INI");
 char config[4097];
 if(!f||!ramfs_read(f,0,config,f->bytes))return 0;
 for(U i=0;i<f->bytes;i++)if(!config[i])return 0;
 config[f->bytes]=0;BootConfig parsed=config_defaults();
 if(!config_parse(config,&parsed))return 0;
 _Static_assert(sizeof(BootConfig)==52,"BootConfig byte comparison requires no padding");
 for(U i=0;i<sizeof(parsed);i++)
  if(((const unsigned char*)&parsed)[i]!=((const unsigned char*)&bi->config)[i])return 0;
 runtime_config=parsed;
 field("[ramfs] CONFIG FNV1a64: ",f->hash);
 field("[ramfs] model bytes: ",bi->model_bytes);
 msg("[PASS] RAM-FS mounted; selected CONFIG and model; zero-copy model\r\n");return 1;
}
static int bootfs_command(const char *cmd){
 if(eq(cmd,"/ls")){
  for(unsigned i=0;i<bootfs.count;i++){
   const RamFile *f=bootfs.file+i;
   msg("[ramfs] ");msg(f->path);msg(" bytes=");dec(f->bytes);msg(" fnv=");hx(f->hash);msg("\r\n");
  }
  return 1;
 }
 if(eq(cmd,"/cat /CONFIG.INI")){
  const RamFile *f=ramfs_open(&bootfs,"/CONFIG.INI");
  if(!f){msg("[ramfs] file not found\r\n");return 1;}
  for(U i=0;i<f->bytes;i++){
   unsigned char c;if(!ramfs_read(f,i,&c,1))break;
   if(c=='\n'){put('\r');put('\n');}
   else if(c!='\r')put(c=='\t'||(c>=32&&c<127)?(char)c:'?');
  }
  msg("\r\n");return 1;
 }
 return 0;
}
static void stats(const char *label,U n,U passes,U elapsed,U hz){msg(label);dec(n);msg(" tok");if(hz&&elapsed){U ms=(U)((double)elapsed*1000.0/(double)hz);U rate=(U)((double)passes*(double)hz*100.0/(double)elapsed);msg(" in ");dec(ms);msg(" ms (");dec(rate/100);put('.');put('0'+(rate/10)%10);put('0'+rate%10);msg(" tok/s)");}else msg(" (timer unavailable)");}
static void profile_ms(const char *label,U t,U hz){msg(label);dec(hz?(U)((double)t*1000.0/(double)hz):0);msg(" ms\r\n");}
static void profile_report(U hz){
 if(!hz){msg("[profile] timer unavailable\r\n");return;}
 for(unsigned i=0;i<2;i++){Profile *p=&profiles[i];msg(i?"[profile] attention\r\n":"[profile] matmul\r\n");msg(" jobs: ");dec(p->jobs);msg("\r\n");profile_ms(" publish: ",p->publish,hz);profile_ms(" BSP compute: ",p->compute,hz);profile_ms(" BSP wait/check: ",p->wait,hz);profile_ms(" dispatch total: ",p->total,hz);}
}
#include "net/inference.h"
static struct web_api shared_api;
static int model_ready;
static int model_switch_command(const char *);
static void network_pump(void);
static void network_service(void);
static void network_start(BOOTINFO *,const char *,int);
#include "serial_queue.h"
static struct serial_queue serial_rx;
static void network_report(void);
/* Drain at bounded inference/network checkpoints; no interrupt or AP owns UART. */
static void serial_capture(void){for(unsigned i=0;i<256;i++){unsigned l=hal_serial_status();if(l==255||!(l&1))break;serial_queue_push(&serial_rx,hal_serial_read(),!!(l&0x1e));}}
static char line[4096];
static int readline(void){static int skip_lf;U n=0;int overflow=0;for(;;){unsigned c;serial_capture();if(!serial_queue_pop(&serial_rx,&c)){network_service();idle();continue;}if(c==SERIAL_QUEUE_ERROR){msg("\r\n[chat] UART input lost; line discarded\r\n");skip_lf=1;line[0]=0;return 0;}if(skip_lf){skip_lf=0;if(c==10)continue;}if(c==13||c==10){skip_lf=c==13;line[n]=0;msg("\r\n");return !overflow;}if(c==8||c==127){if(n){do{n--;}while(n&&((unsigned char)line[n]&0xc0)==0x80);}continue;}if(c<32)continue;if(n+1>=sizeof(line)){overflow=1;continue;}line[n++]=(char)c;}}
static int utf8_ok(const unsigned char *s){while(*s){unsigned c=*s++;if(c<128)continue;unsigned n,min=128,max=191;if(c>=194&&c<=223)n=1;else if(c>=224&&c<=239){n=2;if(c==224)min=160;if(c==237)max=159;}else if(c>=240&&c<=244){n=3;if(c==240)min=144;if(c==244)max=143;}else return 0;if(*s<min||*s>max)return 0;s++;while(--n){if(*s<128||*s>191)return 0;s++;}}return 1;}
#include "cpu_diagnostics.inc"
#include "gemma_interactive.inc"
#include "inference_web.inc"
static void chat_loop(void){
 U pos=0,seq=runtime_config.context,vocab=C(VOCAB_SIZE),hz=timer_hz();int think=0,trace=0;
 unsigned *prompt=(unsigned*)C(BUF_PROMPT);float *logits=(float*)C(BUF_LOGITS);
 unsigned *generated=(unsigned*)C(BUF_GEN);
 field("TSC Hz: ",hz);msg("asm-llm OS Extended v1.9.0 | UEFI | selectable cores\r\nInteractive Bare-Metal Chat (/clear, /think, /nothink, /mem, /cpu, /backend, /bench, /net, /trace, /notrace, /profile, /noprofile, /cores, /halt, /help)\r\n");
 for(;;){msg("\r\nasm-llm> ");if(!readline()){msg("[chat] input rejected\r\n");continue;}if(!line[0])continue;
 if(eq(line,"/clear")||eq(line,"/new")||eq(line,"/reset")){pos=0;msg("[chat] history cleared (ctx=0/");dec(seq);msg(")\r\n");continue;}
 if(eq(line,"/think")||eq(line,"/nothink")){think=eq(line,"/think");msg(think?"[mode] think=1\r\n":"[mode] think=0\r\n");continue;}
 if(eq(line,"/trace")||eq(line,"/notrace")){trace=eq(line,"/trace");msg(trace?"[trace] enabled\r\n":"[trace] disabled\r\n");continue;}
 {unsigned requested;int cmd=cpu_command(line,inference_cores,online_cores,&requested);
 if(cmd){if(cmd<0){msg("[cores] CPU unavailable or invalid count\r\n");continue;}inference_cores=requested;
  msg("[cores] inference cores=");dec(inference_cores);msg(" online=");dec(online_cores);msg("\r\n");ap_counts();continue;
 }
 }
 if(eq(line,"/profile")||eq(line,"/noprofile")){profiling=eq(line,"/profile");msg(profiling?"[profile] enabled\r\n":"[profile] disabled\r\n");continue;}
 if(bootfs_command(line))continue;
 if(eq(line,"/cpu")){cpu_report();continue;}
 if(eq(line,"/backend")){numeric_report();continue;}
 if(eq(line,"/bench")){cpu_bench(!!get32(g_ctx,CTX_FP16_SCALES));continue;}
 if(eq(line,"/net")){network_report();continue;}
 if(eq(line,"/mem")){field("Model bytes: ",C(MMAP_SIZE));field("Arena bytes: ",C(ARENA_SIZE));field("KV cache bytes: ",56ULL*runtime_config.context*1024*4);field("Attention scratch bytes: ",16ULL*runtime_config.context*4);field("Allocator free bytes: ",free_bytes());vm_report();msg("ctx=");dec(pos);put('/');dec(seq);msg("\r\n");continue;}
 if(eq(line,"/halt")||eq(line,"/quit")||eq(line,"exit")){msg("[DONE] Power off VM.\r\n");return;}
 if(eq(line,"/help")){msg("/clear /think /nothink /mem /cpu /backend /bench /net /trace /notrace /profile /noprofile /cores /halt /help\r\n");continue;}
 if(!utf8_ok((unsigned char*)line)){msg("[chat] invalid UTF-8\r\n");continue;}
 U n=tok_build_chat_prompt(line,prompt,8192,0,think);if(!n||n+3>seq){msg("[chat] prompt too long\r\n");continue;}int valid=1;for(U i=0;i<n;i++)if(prompt[i]>=vocab)valid=0;if(!valid){msg("[chat] invalid token\r\n");continue;}
 if(pos&&pos+n+64>=seq){pos=0;msg("[chat] context full, resetting KV-cache\r\n");}
 if(trace){field("TRACE_START_POS: ",pos);field("TRACE_THINK: ",think);token_csv("PROMPT_TOKENS:",prompt,n);}
 if(!web_try_lock(&shared_api)){msg("[chat] inference busy\r\n");continue;}
 if(!ap_set_awake(inference_cores)){web_unlock(&shared_api);msg("[FAIL] AP wake\r\n");return;}
 if(qserial_dirty){for(U i=0;i<pos;i++){transformer_forward(qserial_cache[i],i,0);network_pump();}qserial_dirty=0;}
 profiles[0]=(Profile){0};profiles[1]=(Profile){0};
 U jobs_before=parallel_jobs,att_before=attention_jobs;U start=ticks();for(U i=0;i<n;i++){qserial_cache[pos]=prompt[i];transformer_forward(prompt[i],pos++,i+1==n);network_pump();}U pre=ticks()-start;
 if(trace)field("PREFILL_LOGITS_FNV1A64: ",checksum((const unsigned char*)logits,vocab*4));
 U next=argmax_f32(logits,vocab),gen=0,passes=0;start=ticks();
 while(gen<runtime_config.max_tokens&&pos+2<seq&&next<vocab&&next!=C(EOS_1)&&next!=C(EOS_2)){
  if(trace)generated[gen]=(unsigned)next;
  tok_write_stdout((unsigned)next);gen++;int more=gen<runtime_config.max_tokens&&pos+3<seq;qserial_cache[pos]=(unsigned)next;transformer_forward((unsigned)next,pos++,more);network_pump();if(!more)break;passes++;next=argmax_f32(logits,vocab);
 }
 U elapsed=ticks()-start;msg("\r\n");if(pos+2<seq){qserial_cache[pos]=151645;transformer_forward(151645,pos++,0);qserial_cache[pos]=198;transformer_forward(198,pos++,0);}
 if(!ap_set_awake(1)){web_unlock(&shared_api);msg("[FAIL] AP park\r\n");return;}
 web_unlock(&shared_api);
 if(trace)token_csv("GEN_TOKENS:",generated,gen);
 stats("[asm-llm-os] prefill: ",n,n,pre,hz);msg("\r\n");stats("[asm-llm-os] decode : ",gen,passes,elapsed,hz);msg(" cores=");dec(inference_cores);msg(" ctx=");dec(pos);put('/');dec(seq);msg("\r\n");msg("[smp] parallel matmul jobs: ");dec(parallel_jobs-jobs_before);msg("\r\n[smp] parallel attention jobs: ");dec(attention_jobs-att_before);msg("\r\n");if(profiling)profile_report(hz);
 }
}

#include "smp_probe.inc"
/* BSP-only test: all APs awake, no inference jobs or remote walkers during
 * page-table edits. Acknowledge invalidation before releasing any frame. */
static U vm_sync_hz;
static void vm_sync_invalidate(pm_addr va){
 x86_invalidate_local(va);
 for(unsigned i=0;i+1<online_cores;i++){
  U r;if(!mailbox_call(&mailboxes[i],6,va,0,0,vm_sync_hz,&r)||r!=1){
   msg("[FAIL] VM remote TLB invalidation\r\n");for(;;)idle();
  }
 }
}
/* Transfer ownership of unused, page-aligned legacy extents after AP startup.
 * BSP only; no inference jobs may run during release. */
static int vm_live_init(BOOTINFO *bi){
 pm_init(&vm_test_pm);
 for(unsigned i=0;i<nr;i++){
  U a=(regions[i].cur+4095)&~4095ULL,b=regions[i].end&~4095ULL;
  if(a<b&&!pm_add(&vm_test_pm,a,b))return 0;
 }
 vm_test_mmu=(struct mmu){bi->kernel_cr3,&vm_test_pm,x86_identity_access,x86_invalidate_local};
 if(!vm_init(&vm_test_manager,&vm_test_mmu))return 0;
 for(unsigned i=0;i<nr;i++)regions[i].cur=regions[i].end;
 vm_live=1;vm_report();return 1;
}
static U inference_release(void *p,U n){
 if(!vm_live||!inference_owned((U)p,n))return ~0ULL;
 vm_sync_hz=timer_hz();if(!vm_sync_hz||!ap_set_awake(online_cores))return ~0ULL;
 vm_test_mmu.invalidate=vm_sync_invalidate;
 int ok=vm_release(&vm_test_manager,(U)p,n);
 vm_test_mmu.invalidate=x86_invalidate_local;
 if(!ap_set_awake(1)){msg("[FAIL] VM AP park\r\n");for(;;)idle();}
 return ok?0:~0ULL;
}
static int vm_live_test(void){
 U before=free_bytes();void *p=sys_mmap_anon(8193);
 if(p==(void*)~0ULL||!inference_owned((U)p,8193))return 0;
 volatile unsigned char *v=p;if(v[0]||v[4096]||v[8192])return 0;
 v[4095]=42;v[4096]=43;if(v[4095]!=42||v[4096]!=43)return 0;
 if(sys_munmap(p,8192)!=~0ULL||sys_munmap(p,8193)||sys_munmap(p,8193)!=~0ULL||free_bytes()!=before)return 0;
 msg("[PASS] Live VM allocator bridge and release\r\n");return 1;
}
static int vm_smp_test(BOOTINFO *bi){
 if(online_cores==1){msg("[SKIP] VM remote TLB: no AP\r\n");return 1;}
 vm_sync_hz=timer_hz();if(!vm_sync_hz||!ap_set_awake(online_cores))return 0;
 U saved[MAX_REGIONS];for(unsigned i=0;i<nr;i++)saved[i]=regions[i].cur;
 U before=free_bytes(),pool=(U)allocate(65536,4096);if(!pool)return 0;
 pm_init(&vm_test_pm);if(!pm_add(&vm_test_pm,pool,pool+65536))return 0;
 vm_test_mmu=(struct mmu){bi->kernel_cr3,&vm_test_pm,x86_identity_access,vm_sync_invalidate};
 pm_addr a,b,r;U total=pm_free_bytes(&vm_test_pm);
 if(!pm_alloc(&vm_test_pm,1,4096,&a)||!pm_alloc(&vm_test_pm,1,4096,&b))return 0;
 *(volatile U*)a=0x123456789abcdef0ULL;*(volatile U*)b=0xfedcba9876543210ULL;
 for(unsigned pass=0;pass<2;pass++){
  pm_addr pa=pass?b:a;U expected=*(volatile U*)pa;
  if(!mmu_map(&vm_test_mmu,MMU_BASE,pa,1))return 0;
  if(*(volatile U*)MMU_BASE!=expected)return 0;
  for(unsigned i=0;i+1<online_cores;i++){
   if(!mailbox_call(&mailboxes[i],7,MMU_BASE,0,0,vm_sync_hz,&r)||r!=expected)return 0;
  }
  if(!mmu_unmap(&vm_test_mmu,MMU_BASE,&r)||r!=pa)return 0;
 }
 if(!pm_release(&vm_test_pm,a,1)||!pm_release(&vm_test_pm,b,1)||pm_free_bytes(&vm_test_pm)!=total||((volatile U*)bi->kernel_cr3)[128])return 0;
 for(unsigned i=0;i<nr;i++)regions[i].cur=saved[i];
 if(free_bytes()!=before)return 0;
 msg("[PASS] VM remote TLB remap on all online APs\r\n");return 1;
}

void gemma_matmul_dispatch(const void *w,const float *x,float *out,U k,U m){
 if(inference_cores==1){if(!numeric_range(w,x,out,k,0,m)){msg("[FAIL] Numeric range\r\n");for(;;)idle();}}
 else {if(!parallel_matmul(w,x,out,m,k,parallel_hz)){msg("[FAIL] Gemma matmul dispatch\r\n");for(;;)idle();}parallel_jobs++;}
}
int gemma_attention_dispatch(GemmaRuntime *r,unsigned l,unsigned pos){
 if(inference_cores==1)return gemma_attention_range(r,l,pos,0,r->q_heads);
 if(!dispatch_ranges(5,(U)r,l,pos,0,r->q_heads,parallel_hz))return 0;attention_jobs++;return 1;
}
#include "gemma_smp_test.inc"
#include "network_runtime.inc"
#include "model_switch.inc"
/* 新しいスタック上で実行する診断カーネル。 */
void EFIAPI kernel_main(BOOTINFO *bi){
 U cr3,rsp;hal_execution_state(&cr3,&rsp);
 msg("[6] Independent kernel entered\r\n");field("Kernel CR3: ",cr3);field("Kernel RSP: ",rsp);
 if(cr3!=bi->kernel_cr3||rsp<bi->stack_base||rsp>=bi->stack_base+65536||bi->magic!=0x4c4c4d424f4f5431ULL||bi->version!=9||bi->size!=sizeof(*bi)){msg("[FAIL] Kernel handoff\r\n");goto halt;}
 unsigned ia,ib,ic,ie;cpuid(0x80000000U,0,&ia,&ib,&ic,&ie);if(ia<0x80000008U){msg("[FAIL] Physical address width unavailable\r\n");goto halt;}
 cpuid(0x80000008U,0,&ia,&ib,&ic,&ie);U physical_cap=id_cpu_cap(ia&255);
 if(!physical_cap||bi->identity_limit>physical_cap||!id_limit_valid(bi->identity_limit)||bi->identity_table_pages!=id_pages(bi->identity_limit)||(bi->kernel_cr3&4095)||!id_span(ID_MIN,bi->kernel_cr3,bi->identity_table_pages*4096)||!id_span(ID_MIN,bi->stack_base,65536)||!x86_identity_set_limit(bi->identity_limit)){msg("[FAIL] Identity handoff\r\n");goto halt;}
 identity_limit=bi->identity_limit;field("[mem] Identity limit: ",LIMIT);field("[mem] Identity table pages: ",bi->identity_table_pages);
 if(!bootfs_mount(bi)){msg("[FAIL] RAM-FS mount or CONFIG mismatch\r\n");goto halt;}
 if(runtime_config.context<512||runtime_config.context>2048||runtime_config.context%16||runtime_config.cores<1||runtime_config.cores>CPU_LIMIT||runtime_config.max_tokens<1||runtime_config.max_tokens>1024||runtime_config.numeric_backend>NUM_COMPAT)goto halt;
 if(GEMMA_SELFTEST&&runtime_config.context!=2048){msg("[FAIL] Numerical selftest requires ContextSize=2048\r\n");goto halt;}
 field("Configured ContextSize: ",runtime_config.context);field("Configured Cores: ",runtime_config.cores);field("Configured MaxTokens: ",runtime_config.max_tokens);
 msg("[PASS] Independent CR3 and stack\r\n");
 msg(BOOT_SELFTEST?"[mode] BOOT_SELFTEST=1\r\n":"[mode] BOOT_SELFTEST=0\r\n");
 if(!exception_init()){msg("[FAIL] Exception self-test\r\n");goto halt;}
 if(bi->descriptor_bytes<sizeof(DESC)||bi->map_bytes>262144||bi->map_bytes%bi->descriptor_bytes||!id_span(LIMIT,bi->map_address,bi->map_bytes)){msg("[FAIL] BootInfo map\r\n");goto halt;}
 U checked_limit=0;if(!id_plan((void*)bi->map_address,bi->map_bytes,bi->descriptor_bytes,physical_cap,&checked_limit)||checked_limit>LIMIT){msg("[FAIL] Malformed memory map\r\n");goto halt;}
 U high=0;for(U i=0;i<bi->map_bytes;i+=bi->descriptor_bytes){DESC *d=(DESC*)(bi->map_address+i);if(d->type==7){U end=d->phys+d->pages*4096;if(end>LIMIT)end=LIMIT;if(d->phys<end&&end>0x100000000ULL)high+=end-(d->phys>0x100000000ULL?d->phys:0x100000000ULL);}}
 field("Conventional RAM above 4 GiB (bytes): ",high);msg("[PASS] Kernel BootInfo map\r\n");
 if(!allocator_init(bi)||(BOOT_SELFTEST&&!allocator_test())){msg("[FAIL] Allocator self-test\r\n");goto halt;}
 msg("[PASS] Multi-region allocator\r\n");
 if(!cpu_init(1)||(BOOT_SELFTEST&&!runtime_test())){msg("[FAIL] CPU/runtime self-test\r\n");goto halt;}
 if(BOOT_SELFTEST&&!vm_boot_test(bi)){msg("[FAIL] VM boot test\r\n");goto halt;}
 if(!smp_probe(bi)){msg("[FAIL] SMP probe; power off VM.\r\n");goto halt;}
 if(BOOT_SELFTEST&&!vm_smp_test(bi)){msg("[FAIL] VM SMP test\r\n");goto halt;}
 if(BOOT_SELFTEST&&!mailbox_test()){msg("[FAIL] AP mailbox; power off VM.\r\n");goto halt;}
 if(BOOT_SELFTEST&&!parallel_test()){msg("[FAIL] Parallel matmul; power off VM.\r\n");goto halt;}
 if(!vm_live_init(bi)||(BOOT_SELFTEST&&!vm_live_test())){msg("[FAIL] VM live init\r\n");goto halt;}
 const RamFile *model_file=ramfs_open(&bootfs,"/MODEL.ASMBIN");
 if(!model_file||model_file->bytes<128||!id_span(LIMIT,(U)model_file->data,model_file->bytes)){msg("[FAIL] Model bounds\r\n");goto halt;}
 const void *model=model_file->data;U model_bytes=model_file->bytes;
 msg("[ramfs] inference model opened /MODEL.ASMBIN\r\n");
 if(get32(model,4)==3||get32(model,4)==4){
  msg("Architecture: Gemma3\r\n");
  if(get32(model,4)==3&&!gemma_layout(model,model_bytes)){msg("[FAIL] Gemma layout\r\n");goto halt;}
  U gh=checksum(model,model_bytes);field("Kernel model FNV1a64: ",gh);
  if(gh!=model_file->hash){msg("[FAIL] Kernel model checksum\r\n");goto halt;}
  msg("[PASS] Kernel model checksum\r\n");
  if(get32(model,4)==3){
   switch_adopted=boot_model_adopt(bi);
   msg(switch_adopted?"[model] boot weight ownership adopted\r\n":"[model] boot weights not reclaimable; switching disabled\r\n");
  }
  struct workspace_plan wp;
  if(!ws_gemma(get32(model,8),get32(model,12),get32(model,16),get32(model,20),get32(model,24),get32(model,32),runtime_config.context,&wp)){msg("[FAIL] Gemma workspace profile\r\n");goto halt;}
  field("[mem] Gemma workspace required: ",wp.total);
  field("[mem] Gemma attention scratch bytes: ",wp.score_bytes);
  field("[mem] Workspace physical free: ",vm_live_free());
  if(!ws_fits(vm_live_free(),wp.total,0)){msg("[FAIL] Gemma workspace memory budget\r\n");goto halt;}
  U before=free_bytes();
  if(!gemma_init_context(&gemma,model,model_bytes,inference_allocate,runtime_config.context)){msg("[FAIL] Gemma runtime init\r\n");goto halt;}
  if(get32(model,4)==4)msg("[PASS] Gemma ASMBIN v4 layout and runtime validation\r\n");
  field("Gemma layers: ",gemma.layers);field("Gemma hidden size: ",gemma.dim);field("Gemma intermediate size: ",gemma.hidden);
  field("Gemma arena base: ",(U)gemma.arena);field("Gemma arena bytes: ",gemma.arena_bytes);
  field("Gemma K cache: ",(U)gemma.k);field("Gemma V cache: ",(U)gemma.v);
  field("Gemma KV cache bytes: ",2*gemma.kv_bytes);
  field("Gemma logits: ",(U)gemma.logits);
  if(((U)gemma.arena&63)||!inference_owned((U)gemma.arena,gemma.arena_bytes)||before-free_bytes()<gemma.arena_bytes||!zero_range((U)gemma.arena,gemma.arena_bytes)){msg("[FAIL] Gemma arena validation\r\n");goto halt;}
  msg("[PASS] Gemma runtime pointers and zeroed arena\r\n");
  field("Allocator free after Gemma init: ",free_bytes());
  if((BOOT_SELFTEST&&!ap_idle_test())||!ap_set_awake(1)){msg("[FAIL] AP idle test\r\n");goto halt;}
  U tokneed=gt_json_arena_bytes(get64(model,get64(model,64)));
  field("[mem] Tokenizer workspace required: ",tokneed?tokneed+128:0);
  if(!tokneed||tokneed>~0ULL-128||!ws_fits(vm_live_free(),tokneed+128,0)||!gt_boot(model,gemma.vocab)){msg("[FAIL] Gemma tokenizer boot\r\n");goto halt;}
  field("Allocator free after tokenizer: ",free_bytes());
  if(BOOT_SELFTEST&&!gt_chat_boot()){msg("[FAIL] Gemma chat template\r\n");goto halt;}
  msg("asm-llm OS Extended v1.9.0 | UEFI | Gemma3\r\n");
#if GEMMA_SELFTEST
  msg("[mode] GEMMA_SELFTEST=1\r\n");
  if(gemma.dim!=640){msg("[INFO] Legacy numerical selftest requires 270M; use SMP test for 1B\r\n");goto halt;}
  gstack=bi->stack_base;*(volatile U*)gstack=guardword;
  if(!gemma_forward_test()){msg("[FAIL] Gemma forward test\r\n");goto halt;}
  if(checksum(model,model_bytes)!=gh){msg("[FAIL] Gemma model changed\r\n");goto halt;}
  msg("[PASS] Gemma generation vectors emitted; host comparison required\r\n");
  msg("[DONE] Gemma STEP 178; power off VM.\r\n");
#else
  msg("[mode] GEMMA_SELFTEST=0\r\n");
  msg("[PASS] Gemma runtime initialized\r\n");
  msg("[READY] Gemma runtime is ready\r\n");
  parallel_hz=timer_hz();if(!parallel_hz)goto halt;
  msg(GEMMA_SMP_TEST?"[mode] GEMMA_SMP_TEST=1\r\n":"[mode] GEMMA_SMP_TEST=0\r\n");
  if(GEMMA_SMP_TEST){if(!gemma_smp_test()){msg("[FAIL] Gemma SMP test\r\n");goto halt;}}
  inference_cores=runtime_config.cores<=online_cores?runtime_config.cores:online_cores;
 field("Effective inference cores: ",inference_cores);
  numeric_activate(1);
  network_start(bi,gemma.dim==640?"gemma3-270m":gemma.dim==1152?"gemma3-1b":"gemma3-4b",1);
  model_ready=1;
  gemma_chat_loop();
#endif
  goto halt;
 }
 msg("Architecture: Qwen3\r\n");
 if(!model_test(model_file)){msg("[FAIL] Model initialization\r\n");goto halt;}
 if(BOOT_SELFTEST&&!forward_test()){msg("[FAIL] Transformer forward self-test\r\n");goto halt;}
 if(ap_available()){
  parallel_hz=timer_hz();if(!parallel_hz)goto halt;
  if(BOOT_SELFTEST)for(inference_cores=2;inference_cores<=online_cores;inference_cores++){
   U j=parallel_jobs,t=attention_jobs;field("Forward regression cores: ",inference_cores);
   /* The live VM release test parks APs; wake the selected workers before dispatch. */
   if(!ap_set_awake(inference_cores)){msg("[FAIL] Forward regression AP wake\r\n");goto halt;}
   if(!forward_test()||parallel_jobs-j!=452||attention_jobs-t!=112){msg("[FAIL] Multicore forward regression\r\n");goto halt;}
   field("Multicore forward jobs: ",parallel_jobs-j);field("Multicore attention jobs: ",attention_jobs-t);msg("[PASS] Multicore forward logits bitwise checksum comparison\r\n");
  }ap_counts();
  inference_cores=1;
 }
 field("Kernel model address: ",bi->model_address);field("Kernel model bytes: ",model_bytes);
 U hash=checksum((const unsigned char*)bi->model_address,model_bytes);field("Kernel model FNV1a64: ",hash);
 if(hash!=model_file->hash){msg("[FAIL] Kernel model checksum\r\n");goto halt;}
 msg("[PASS] Kernel model checksum\r\n");
 if((BOOT_SELFTEST&&!ap_idle_test())||!ap_set_awake(1)){msg("[FAIL] AP idle test\r\n");goto halt;}
 inference_cores=runtime_config.cores<=online_cores?runtime_config.cores:online_cores;
 field("Effective inference cores: ",inference_cores);
 numeric_activate(!!get32(g_ctx,CTX_FP16_SCALES));
 network_start(bi,"qwen3-1.7b",0);
 chat_loop();
 halt: network_stop(); for(;;)hal_halt();
}
