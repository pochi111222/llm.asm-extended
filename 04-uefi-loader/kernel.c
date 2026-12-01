/* v1.0.0: 独立カーネル、メモリ管理、SMP推論、シリアル対話。 */
typedef unsigned long long U;
typedef unsigned short C;
typedef void *P;
typedef U S;
#define EFIAPI __attribute__((ms_abi))
typedef struct { unsigned type,pad; U phys,virt,pages,attr; } DESC;
#include "bootinfo.h"
static void wr(unsigned short p,unsigned char v){__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p));}
static unsigned char rd(unsigned short p){unsigned char v;__asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p));return v;}
static void serial_init(void){wr(0x3f9,0);wr(0x3fb,0x80);wr(0x3f8,1);wr(0x3f9,0);wr(0x3fb,3);wr(0x3fa,0xc7);wr(0x3fc,0x0b);}
static void idle(void){__asm__ volatile("pause");}
static void put(char c){for(unsigned i=0;i<1000000;i++)if(rd(0x3fd)&0x20){wr(0x3f8,c);return;}}
static void msg(const char *s){while(*s)put(*s++);}
static void hx(U x){msg("0x");for(int i=60;i>=0;i-=4)put("0123456789ABCDEF"[(x>>i)&15]);}
static void field(const char *s,U x){msg(s);hx(x);msg("\r\n");}
static U checksum(const unsigned char *p,U n){U h=14695981039346656037ULL;for(U i=0;i<n;i++)h=(h^p[i])*1099511628211ULL;return h;}
/* 独自 GDT/IDT。割り込みは無効のまま、同期例外のみ試験する。 */
typedef struct __attribute__((packed)) { unsigned short limit; U base; } DTR;
typedef struct __attribute__((packed)) { unsigned short lo,sel; unsigned char ist,attr; unsigned short mid; unsigned hi,zero; } GATE;
static U gdt[3]={0,0x00af9a000000ffffULL,0x00cf92000000ffffULL};
static GATE idt[256] __attribute__((aligned(16)));
extern U exception_vectors[256];
extern void EFIAPI install_tables(DTR*,DTR*);
extern void EFIAPI test_ud(void), test_bp(void);
extern char ud_fault,ud_resume,bp_resume;
static volatile unsigned test_state,seen_ud,seen_bp;
/* frame: vector,error,RIP,CS,RFLAGS,RSP,SS (64bit CPU frame). */
void EFIAPI exception_dispatch(U *f){
 U v=f[0];field("Exception vector: ",v);field("Error code: ",f[1]);field("RIP: ",f[2]);
 if(v==14){U cr2;__asm__ volatile("mov %%cr2,%0":"=r"(cr2));field("CR2: ",cr2);}
 if(v==6&&test_state==1&&f[2]==(U)&ud_fault){seen_ud=1;f[2]=(U)&ud_resume;return;}
 if(v==3&&test_state==2&&f[2]==(U)&bp_resume){seen_bp=1;return;}
 msg("[FATAL] Unexpected exception; power off VM.\r\n");for(;;)idle();
}
static int exception_init(void){
 U cr0,cr4;__asm__ volatile("mov %%cr0,%0; mov %%cr4,%1":"=r"(cr0),"=r"(cr4));
 if((cr0&12)||!(cr4&512)){msg("[FAIL] FXSAVE prerequisites\r\n");return 0;}
 for(unsigned i=0;i<256;i++){U a=exception_vectors[i];idt[i]=(GATE){(unsigned short)a,8,0,0x8e,(unsigned short)(a>>16),(unsigned)(a>>32),0};}
 DTR gd={sizeof(gdt)-1,(U)gdt},id={sizeof(idt)-1,(U)idt},actual_gd,actual_id;
 install_tables(&gd,&id);
 unsigned short cs,ds,ss;__asm__ volatile("sgdt %0; sidt %1; mov %%cs,%2; mov %%ds,%3; mov %%ss,%4":"=m"(actual_gd),"=m"(actual_id),"=r"(cs),"=r"(ds),"=r"(ss));
 field("GDTR base: ",actual_gd.base);field("IDTR base: ",actual_id.base);field("CS: ",cs);field("DS: ",ds);field("SS: ",ss);
 if(actual_gd.base!=gd.base||actual_gd.limit!=gd.limit||actual_id.base!=id.base||actual_id.limit!=id.limit||cs!=8||ds!=16||ss!=16)return 0;
 msg("[PASS] Independent GDT and IDT\r\n");
 test_state=1;test_ud();test_state=0;if(!seen_ud)return 0;msg("[PASS] UD exception recovered\r\n");
 test_state=2;test_bp();test_state=0;if(!seen_bp)return 0;msg("[PASS] BP exception recovered\r\n");return 1;
}
/* Conventional Memory のみを管理する。低位1MiBとMMIO窓は除外。 */
#define LIMIT 0x400000000ULL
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
  if(overlaps(a,b,bi->model_address,bi->model_bytes)||overlaps(a,b,bi->kernel_cr3,18*4096)||overlaps(a,b,bi->stack_base,65536)||overlaps(a,b,(U)bi,sizeof(*bi))||overlaps(a,b,bi->map_address,bi->map_bytes))return 0;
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
static U free_bytes(void){U n=0;for(unsigned i=0;i<nr;i++)n+=regions[i].end-regions[i].cur;return n;}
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
/* SysV ABI: existing NASM inference primitives and allocator contract. */
void *sys_mmap_anon(U n){if(n>~0ULL-63)return (void*)~0ULL;void *p=allocate((n+63)&~63ULL,64);return p?p:(void*)~0ULL;}
U sys_munmap(void *p,U n){(void)p;(void)n;return 0;}
extern float dot_f32_avx2(const float*,const float*,U);
extern void matmul_set_fp16(U);
extern void dequant_row_q8_0(const void*,float*,U);
extern unsigned cpu_vector_test(void);
static void cpuid(unsigned leaf,unsigned sub,unsigned *a,unsigned *b,unsigned *c,unsigned *d){__asm__ volatile("cpuid":"=a"(*a),"=b"(*b),"=c"(*c),"=d"(*d):"a"(leaf),"c"(sub));}
static int cpu_init(void){
 unsigned a,b,c,d;cpuid(0,0,&a,&b,&c,&d);if(a<13)return 0;
 cpuid(1,0,&a,&b,&c,&d);field("CPUID.1 ECX: ",c);field("CPUID.1 EDX: ",d);
 if((d&0x07000001U)!=0x07000001U||(c&0x34001000U)!=0x34001000U)return 0;
 cpuid(7,0,&a,&b,&c,&d);field("CPUID.7 EBX: ",b);if(!(b&32))return 0;
 cpuid(13,0,&a,&b,&c,&d);if((a&7)!=7)return 0;
 U cr0,cr4;__asm__ volatile("mov %%cr0,%0; mov %%cr4,%1":"=r"(cr0),"=r"(cr4));
 cr0=(cr0&~12ULL)|2|32;cr4|=(1ULL<<9)|(1ULL<<10)|(1ULL<<18);
 __asm__ volatile("mov %0,%%cr0; mov %1,%%cr4"::"r"(cr0),"r"(cr4):"memory");
 __asm__ volatile("xsetbv"::"a"(7),"d"(0),"c"(0):"memory");
 __asm__ volatile("xgetbv":"=a"(a),"=d"(d):"c"(0));field("XCR0: ",((U)d<<32)|a);if(a!=7||d)return 0;
 unsigned mxcsr=0x1f80;__asm__ volatile("fninit; ldmxcsr %0"::"m"(mxcsr):"memory");
 if(!cpu_vector_test())return 0;msg("[PASS] SSE2 AVX AVX2 FMA F16C execution\r\n");return 1;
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
static unsigned online_cores=1;
/* BSP-only profiling; APs read the published active count. */
static unsigned active_cores=1;
static int profiling=0;
typedef struct { U jobs, publish, compute, wait, total; } Profile;
static Profile profiles[2];
static void publish_cores(void){if(__atomic_load_n(&active_cores,__ATOMIC_RELAXED)!=inference_cores)__atomic_store_n(&active_cores,inference_cores,__ATOMIC_RELEASE);}
static void profile_report(U hz);
static void ap_counts(void);
static U parallel_jobs,attention_jobs,parallel_hz;
static int parallel_matmul(const void*,const float*,float*,U,U,U);
static int ap_available(void);
static int parallel_attention(U,U,U,U,U);
void tp_matmul_q8_0(const void *w,const float *x,float *out,U m,U k){
 quantize_x_q8_0(x,k);
 if(inference_cores>1 && m>=2){
  if(!parallel_matmul(w,x,out,m,k,parallel_hz)){msg("[FAIL] Inference AP job; power off VM.\r\n");for(;;)idle();}
  parallel_jobs++;
 }else matmul_q8_0_range(w,x,out,k,0,m);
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
static int model_test(BOOTINFO *bi){
 const void *m=(const void*)bi->model_address;U n=bi->model_bytes;
 if(n<128||bi->model_address>=LIMIT||n>LIMIT-bi->model_address)return 0;
 /* Deliberately restrict this milestone to the known 1.7B v2 model shape. */
 if(H(MAGIC)!=0x4c4d5341||H(VERSION)!=2||H(FLAGS)!=7||H(DIM)!=2048||H(HIDDEN_DIM)!=6144||H(N_LAYERS)!=28||H(N_HEADS)!=16||H(N_KV_HEADS)!=8||H(HEAD_DIM)!=128||H(VOCAB_SIZE)!=151936||H(MAX_SEQ_LEN)<2048||H(HT_MASK)!=524287||Q(FILE_SIZE)!=n)return 0;
 U t=Q(OFF_TOKENIZER),e=Q(OFF_EMBED),l=Q(OFF_LAYERS),f=Q(OFF_FINAL_NORM),stride=Q(LAYER_STRIDE);
 U expected_stride=4*(2048*2+128*2)+ (2048+1024*2+2048+6144*2)*2176ULL+2048*6528ULL;
 if(t<128||t>=e||e>=l||l>=f||f>n||((t|e|l|f|stride)&63)||e-t<32||l-e<151936ULL*2176||stride!=expected_stride||f-l!=28*stride||n-f<8192)return 0;
 const void *tok=(const unsigned char*)m+t;U tn=e-t;
 U b=get64(tok,TOKH_OFF_B2T),o=get64(tok,TOKH_OFF_OFFSETS),v=get64(tok,TOKH_OFF_BYTES),h=get64(tok,TOKH_OFF_HT);
 if(b<32||b>o||o>v||v>h||h>tn||o-b<1024||v-o<151937ULL*4||((U)H(HT_MASK)+1)*16>tn-h)return 0;
 msg("[PASS] ASMBIN model layout\r\n");
 U before=free_bytes();long long rc=model_init(m,n,2048);field("model_init result: ",(U)rc);if(rc)return 0;
 U a=C(ARENA_BASE),z=C(ARENA_SIZE),k=C(BUF_K_CACHE),vv=C(BUF_V_CACHE),kv=28ULL*2048*1024*4;
 field("Arena base: ",a);field("Arena bytes: ",z);field("K cache: ",k);field("V cache: ",vv);field("KV cache bytes: ",2*kv);
 if(C(MMAP_BASE)!=(U)m||C(MMAP_SIZE)!=n||C(MAX_SEQ)!=2048||C(DIM)!=2048||C(N_LAYERS)!=28||C(KV_DIM)!=1024||C(EMB_PTR)!=(U)m+e||C(LAYERS_PTR)!=(U)m+l||C(FINAL_NORM_PTR)!=(U)m+f)return 0;
 if(a<HIGH||(a&63)||a>=LIMIT||z>LIMIT-a||z!=471272192ULL||k<a||vv<k||vv-k!=kv||vv>a+z||kv>a+z-vv||before-free_bytes()!=z)return 0;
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
 const U vocab=C(VOCAB_SIZE),seq=C(MAX_SEQ);float *logits=(float*)C(BUF_LOGITS);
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
static U ticks(void){unsigned a,d;__asm__ volatile("lfence; rdtsc":"=a"(a),"=d"(d)::"memory");return ((U)d<<32)|a;}
static U timer_hz(void){
 unsigned a,b,c,d;cpuid(0,0,&a,&b,&c,&d);unsigned max=a;
 if(max>=0x15){cpuid(0x15,0,&a,&b,&c,&d);if(a&&b&&c){U hz=(U)c*b/a;if(hz>=100000000&&hz<=10000000000ULL)return hz;}}
 unsigned char old=rd(0x61);wr(0x61,old&0xfc);wr(0x43,0xb0);wr(0x42,23864&255);wr(0x42,23864>>8);
 U start=ticks();wr(0x61,(old&0xfc)|1);int low=0,done=0;
 for(unsigned i=0;i<10000000;i++){unsigned char v=rd(0x61);if(!(v&32))low=1;else if(low){done=1;break;}}
 U delta=ticks()-start;wr(0x61,old);if(!done||delta<2000000||delta>200000000)return 0;return delta*1193182/23864;
}
static void stats(const char *label,U n,U passes,U elapsed,U hz){msg(label);dec(n);msg(" tok");if(hz&&elapsed){U ms=(U)((double)elapsed*1000.0/(double)hz);U rate=(U)((double)passes*(double)hz*100.0/(double)elapsed);msg(" in ");dec(ms);msg(" ms (");dec(rate/100);put('.');put('0'+(rate/10)%10);put('0'+rate%10);msg(" tok/s)");}else msg(" (timer unavailable)");}
static void profile_ms(const char *label,U t,U hz){msg(label);dec(hz?(U)((double)t*1000.0/(double)hz):0);msg(" ms\r\n");}
static void profile_report(U hz){
 if(!hz){msg("[profile] timer unavailable\r\n");return;}
 for(unsigned i=0;i<2;i++){Profile *p=&profiles[i];msg(i?"[profile] attention\r\n":"[profile] matmul\r\n");msg(" jobs: ");dec(p->jobs);msg("\r\n");profile_ms(" publish: ",p->publish,hz);profile_ms(" BSP compute: ",p->compute,hz);profile_ms(" BSP wait/check: ",p->wait,hz);profile_ms(" dispatch total: ",p->total,hz);}
}
static char line[4096];
static int readline(void){static int skip_lf;U n=0;int overflow=0;for(;;){if(!(rd(0x3fd)&1)){idle();continue;}unsigned char c=rd(0x3f8);if(skip_lf){skip_lf=0;if(c==10)continue;}if(c==13||c==10){skip_lf=c==13;line[n]=0;msg("\r\n");return !overflow;}if(c==8||c==127){if(n){do{n--;}while(n&&((unsigned char)line[n]&0xc0)==0x80);}continue;}if(c<32)continue;if(n+1>=sizeof(line)){overflow=1;continue;}line[n++]=(char)c;}}
static int utf8_ok(const unsigned char *s){while(*s){unsigned c=*s++;if(c<128)continue;unsigned n,min=128,max=191;if(c>=194&&c<=223)n=1;else if(c>=224&&c<=239){n=2;if(c==224)min=160;if(c==237)max=159;}else if(c>=240&&c<=244){n=3;if(c==240)min=144;if(c==244)max=143;}else return 0;if(*s<min||*s>max)return 0;s++;while(--n){if(*s<128||*s>191)return 0;s++;}}return 1;}
static void chat_loop(void){
 U pos=0,seq=C(MAX_SEQ),vocab=C(VOCAB_SIZE),hz=timer_hz();int think=0,trace=0;
 unsigned *prompt=(unsigned*)C(BUF_PROMPT);float *logits=(float*)C(BUF_LOGITS);
 unsigned *generated=(unsigned*)C(BUF_GEN);
 field("TSC Hz: ",hz);msg("asm-llm OS Extended v1.0.0 | UEFI | selectable cores (default 1)\r\nInteractive Bare-Metal Chat (/clear, /think, /nothink, /mem, /trace, /notrace, /profile, /noprofile, /cores, /halt, /help)\r\n");
 for(;;){__atomic_store_n(&active_cores,1,__ATOMIC_RELEASE);msg("\r\nasm-llm> ");if(!readline()){msg("[chat] input too long\r\n");continue;}if(!line[0])continue;
 if(eq(line,"/clear")||eq(line,"/new")||eq(line,"/reset")){pos=0;msg("[chat] history cleared (ctx=0/2048)\r\n");continue;}
 if(eq(line,"/think")||eq(line,"/nothink")){think=eq(line,"/think");msg(think?"[mode] think=1\r\n":"[mode] think=0\r\n");continue;}
 if(eq(line,"/trace")||eq(line,"/notrace")){trace=eq(line,"/trace");msg(trace?"[trace] enabled\r\n":"[trace] disabled\r\n");continue;}
 if(eq(line,"/cores")||eq(line,"/cores 1")||eq(line,"/cores 2")||eq(line,"/cores 3")||eq(line,"/cores 4")){
  if(!eq(line,"/cores")){unsigned requested=line[7]-'0';if(requested>online_cores){msg("[cores] CPU unavailable\r\n");continue;}inference_cores=requested;publish_cores();}
  msg("[cores] inference cores=");dec(inference_cores);msg(" online=");dec(online_cores);msg("\r\n");ap_counts();continue;
 }
 if(eq(line,"/profile")||eq(line,"/noprofile")){profiling=eq(line,"/profile");msg(profiling?"[profile] enabled\r\n":"[profile] disabled\r\n");continue;}
 if(eq(line,"/mem")){field("Model bytes: ",C(MMAP_SIZE));field("Arena bytes: ",C(ARENA_SIZE));field("Allocator free bytes: ",free_bytes());msg("ctx=");dec(pos);put('/');dec(seq);msg("\r\n");continue;}
 if(eq(line,"/halt")||eq(line,"/quit")||eq(line,"exit")){msg("[DONE] Power off VM.\r\n");return;}
 if(eq(line,"/help")){msg("/clear /think /nothink /mem /trace /notrace /profile /noprofile /cores /halt /help\r\n");continue;}
 if(!utf8_ok((unsigned char*)line)){msg("[chat] invalid UTF-8\r\n");continue;}
 U n=tok_build_chat_prompt(line,prompt,8192,0,think);if(!n||n+3>seq){msg("[chat] prompt too long\r\n");continue;}int valid=1;for(U i=0;i<n;i++)if(prompt[i]>=vocab)valid=0;if(!valid){msg("[chat] invalid token\r\n");continue;}
 if(pos&&pos+n+64>=seq){pos=0;msg("[chat] context full, resetting KV-cache\r\n");}
 if(trace){field("TRACE_START_POS: ",pos);field("TRACE_THINK: ",think);token_csv("PROMPT_TOKENS:",prompt,n);}
 profiles[0]=(Profile){0};profiles[1]=(Profile){0};
 U jobs_before=parallel_jobs,att_before=attention_jobs;U start=ticks();for(U i=0;i<n;i++)transformer_forward(prompt[i],pos++,i+1==n);U pre=ticks()-start;
 if(trace)field("PREFILL_LOGITS_FNV1A64: ",checksum((const unsigned char*)logits,vocab*4));
 U next=argmax_f32(logits,vocab),gen=0,passes=0;start=ticks();
 while(gen<1024&&pos+2<seq&&next<vocab&&next!=C(EOS_1)&&next!=C(EOS_2)){
  if(trace)generated[gen]=(unsigned)next;
  tok_write_stdout((unsigned)next);gen++;int more=gen<1024&&pos+3<seq;transformer_forward((unsigned)next,pos++,more);if(!more)break;passes++;next=argmax_f32(logits,vocab);
 }
 U elapsed=ticks()-start;msg("\r\n");if(pos+2<seq){transformer_forward(151645,pos++,0);transformer_forward(198,pos++,0);}
 if(trace)token_csv("GEN_TOKENS:",generated,gen);
 stats("[asm-llm-os] prefill: ",n,n,pre,hz);msg("\r\n");stats("[asm-llm-os] decode : ",gen,passes,elapsed,hz);msg(" cores=");dec(inference_cores);msg(" ctx=");dec(pos);put('/');dec(seq);msg("\r\n");msg("[smp] parallel matmul jobs: ");dec(parallel_jobs-jobs_before);msg("\r\n[smp] parallel attention jobs: ");dec(attention_jobs-att_before);msg("\r\n");if(profiling)profile_report(hz);
 }
}

#include "smp_probe.inc"
/* 新しいスタック上で実行する診断カーネル。 */
void EFIAPI kernel_main(BOOTINFO *bi){
 U cr3,rsp;__asm__ volatile("mov %%cr3,%0; mov %%rsp,%1":"=r"(cr3),"=r"(rsp));
 msg("[6] Independent kernel entered\r\n");field("Kernel CR3: ",cr3);field("Kernel RSP: ",rsp);
 if(cr3!=bi->kernel_cr3||rsp<bi->stack_base||rsp>=bi->stack_base+65536||bi->magic!=0x4c4c4d424f4f5431ULL||bi->version!=4||bi->size!=sizeof(*bi)){msg("[FAIL] Kernel handoff\r\n");goto halt;}
 msg("[PASS] Independent CR3 and stack\r\n");
 if(!exception_init()){msg("[FAIL] Exception self-test\r\n");goto halt;}
 if(bi->descriptor_bytes<sizeof(DESC)||bi->map_bytes>262144||bi->map_bytes%bi->descriptor_bytes||bi->map_address>=0x400000000ULL||bi->map_bytes>0x400000000ULL-bi->map_address){msg("[FAIL] BootInfo map\r\n");goto halt;}
 U high=0;for(U i=0;i<bi->map_bytes;i+=bi->descriptor_bytes){DESC *d=(DESC*)(bi->map_address+i);if(d->type==7){U end=d->phys+d->pages*4096;if(end>0x100000000ULL)high+=end-(d->phys>0x100000000ULL?d->phys:0x100000000ULL);}}
 field("Conventional RAM above 4 GiB (bytes): ",high);msg("[PASS] Kernel BootInfo map\r\n");
 if(!allocator_init(bi)||!allocator_test()){msg("[FAIL] Allocator self-test\r\n");goto halt;}
 msg("[PASS] Multi-region allocator\r\n");
 if(!cpu_init()||!runtime_test()){msg("[FAIL] CPU/runtime self-test\r\n");goto halt;}
 if(!smp_probe(bi)){msg("[FAIL] SMP probe; power off VM.\r\n");goto halt;}
 if(!mailbox_test()){msg("[FAIL] AP mailbox; power off VM.\r\n");goto halt;}
 if(!parallel_test()){msg("[FAIL] Parallel matmul; power off VM.\r\n");goto halt;}
 if(!model_test(bi)){msg("[FAIL] Model initialization\r\n");goto halt;}
 if(!forward_test()){msg("[FAIL] Transformer forward self-test\r\n");goto halt;}
 if(ap_available()){
  parallel_hz=timer_hz();if(!parallel_hz)goto halt;
  for(inference_cores=2;inference_cores<=online_cores;inference_cores++){
   U j=parallel_jobs,t=attention_jobs;field("Forward regression cores: ",inference_cores);
   if(!forward_test()||parallel_jobs-j!=452||attention_jobs-t!=112){msg("[FAIL] Multicore forward regression\r\n");goto halt;}
   field("Multicore forward jobs: ",parallel_jobs-j);field("Multicore attention jobs: ",attention_jobs-t);msg("[PASS] Multicore forward logits bitwise checksum comparison\r\n");
  }ap_counts();
  inference_cores=1;
 }
 field("Kernel model address: ",bi->model_address);field("Kernel model bytes: ",bi->model_bytes);
 U hash=checksum((const unsigned char*)bi->model_address,bi->model_bytes);field("Kernel model FNV1a64: ",hash);
 if(hash!=bi->model_checksum){msg("[FAIL] Kernel model checksum\r\n");goto halt;}
 msg("[PASS] Kernel model checksum\r\n");
 chat_loop();
 halt: for(;;)idle();
}
