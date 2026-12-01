/* v0.5.4: UEFI離脱試験。カーネルへの移行は次期。 */
typedef unsigned long long U;
typedef unsigned short C;
typedef void *P;
typedef U S;
#define EFIAPI __attribute__((ms_abi))
typedef struct { U sig; unsigned rev,size,crc,res; } HDR;
typedef struct OUT OUT;
struct OUT { P reset; S (EFIAPI *print)(OUT*,C*); };
typedef struct { HDR h; P vendor; unsigned revision; P cinhandle,cin,cout_handle; OUT *out; P errhandle,err,runtime; struct BS *bs; } ST;
typedef struct BS { HDR h; P raise,restore; S (EFIAPI *allocpages)(unsigned,unsigned,U,U*); S (EFIAPI *freepages)(U,U); S (EFIAPI *map)(U*,P,U*,U*,unsigned*); P allocpool; S (EFIAPI *freepool)(P); P before_handle[9]; S (EFIAPI *handle)(P,P,P*); P before_exit[9]; S (EFIAPI *exit_boot)(P,U); P after_exit[9]; S (EFIAPI *locate)(unsigned,P,P,U*,P**); } BS;
typedef struct { unsigned type,pad; U phys,virt,pages,attr; } DESC;
static unsigned char buf[262144] __attribute__((aligned(8)));
static OUT *out;
static void say(C *s){out->print(out,s);}
static void hex(U x){ C s[19]; s[0]='0';s[1]='x'; for(int i=0;i<16;i++){unsigned n=(x>>((15-i)*4))&15;s[i+2]=n<10?'0'+n:'A'+n-10;}s[18]=0;say(s);}
#include "bootinfo.h"
static BOOTINFO info;
_Static_assert(__builtin_offsetof(BS,exit_boot)==232,"UEFI ABI offset");
static void wr(unsigned short p,unsigned char v){__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p));}
static unsigned char rd(unsigned short p){unsigned char v;__asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p));return v;}
static void serial_init(void){wr(0x3f9,0);wr(0x3fb,0x80);wr(0x3f8,1);wr(0x3f9,0);wr(0x3fb,3);wr(0x3fa,0xc7);wr(0x3fc,0x0b);}
static void idle(void){__asm__ volatile("pause");}
static void put(char c){for(unsigned i=0;i<1000000;i++)if(rd(0x3fd)&0x20){wr(0x3f8,c);return;}}
static void msg(const char *s){while(*s)put(*s++);}
static void hx(U x){msg("0x");for(int i=60;i>=0;i-=4)put("0123456789ABCDEF"[(x>>i)&15]);}
static void field(const char *s,U x){msg(s);hx(x);msg("\r\n");}
/* UEFIファイルシステムを列挙し、専用モデルディスクを探す。 */
typedef struct { unsigned a; unsigned short b,c; unsigned char d[8]; } GUID;
static GUID fs_guid={0x964e5b22,0x6459,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
static GUID fi_guid={0x09576e92,0x6d3f,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
typedef struct FILE FILE;
struct FILE { U rev; S (EFIAPI *open)(FILE*,FILE**,C*,U,U); S (EFIAPI *close)(FILE*); P del; S (EFIAPI *read)(FILE*,U*,P); P write,getpos,setpos; S (EFIAPI *getinfo)(FILE*,P,U*,P); };
typedef struct FS FS;
struct FS { U rev; S (EFIAPI *root)(FS*,FILE**); };
_Static_assert(__builtin_offsetof(BS,handle)==152,"handle ABI");
_Static_assert(__builtin_offsetof(BS,locate)==312,"locate ABI");
static U fileinfo[512];
static U checksum(const unsigned char *p,U n){U h=14695981039346656037ULL;for(U i=0;i<n;i++)h=(h^p[i])*1099511628211ULL;return h;}
static int load_model(BS *bs){
 P *handles=0; U count=0; FILE *f=0; S rc=bs->locate(2,&fs_guid,0,&count,&handles);
 if(rc){field("Locate filesystem status: ",rc);return 0;}
 for(U i=0;i<count;i++){FS *fs=0;FILE *root=0;if(bs->handle(handles[i],&fs_guid,(P*)&fs)||fs->root(fs,&root))continue;rc=root->open(root,&f,L"\\MODEL.ASMBIN",1,0);root->close(root);if(!rc)break;f=0;}
 bs->freepool(handles);if(!f){msg("MODEL.ASMBIN not found\r\n");return 0;}
 U n=sizeof(fileinfo);rc=f->getinfo(f,&fi_guid,&n,fileinfo);if(rc||n<24){f->close(f);return 0;}
 U bytes=fileinfo[1];field("Model file bytes: ",bytes);if(bytes<128||bytes>0x300000000ULL){f->close(f);return 0;}
 U pages=(bytes+4095)/4096, need=pages*4096, size=sizeof(buf),key=0,stride=0;unsigned ver=0;
 rc=bs->map(&size,buf,&key,&stride,&ver);if(rc||stride<sizeof(DESC)||size>sizeof(buf)||size%stride){f->close(f);return 0;}
 U addr=0;for(U i=0;i<size;i+=stride){DESC *d=(DESC*)(buf+i);if(d->type!=7)continue;U start=d->phys,end=start+d->pages*4096;if(start<0x100000000ULL)start=0x100000000ULL;if(end>0x400000000ULL)end=0x400000000ULL;if(end>start&&end-start>=need){addr=start;break;}}
 if(!addr){msg("No contiguous high RAM for model\r\n");f->close(f);return 0;}
 rc=bs->allocpages(2,2,pages,&addr);if(rc){field("AllocatePages status: ",rc);f->close(f);return 0;}
 /* 低位RAMの中間バッファを使用し、ファームウェアへの高位ポインタ渡しを避ける。 */
 field("Model address: ",addr);
 U bounce=0xffffffffULL; const U chunk_max=0x100000ULL;
 rc=bs->allocpages(1,2,chunk_max/4096,&bounce);
 if(rc){field("Bounce AllocatePages status: ",rc);f->close(f);bs->freepages(addr,pages);return 0;}
 field("Bounce address: ",bounce);field("Read chunk bytes: ",chunk_max);
 U done=0, next=0x10000000ULL;
 while(done<bytes){
  U chunk=bytes-done;if(chunk>chunk_max)chunk=chunk_max;
  U got=chunk;rc=f->read(f,&got,(P)bounce);
  if(rc||!got||got>chunk){
   msg("[FAIL] File Read\r\n");field("EFI status: ",rc);field("File offset: ",done);
   field("Requested bytes: ",chunk);field("Actual bytes: ",got);
   field("Read buffer address: ",bounce);field("Destination address: ",addr+done);
   f->close(f);bs->freepages(bounce,chunk_max/4096);bs->freepages(addr,pages);return 0;
  }
  /* volatile により外部 memcpy ランタイムへの依存を避ける。 */
  volatile unsigned char *dst=(volatile unsigned char*)(addr+done);
  const unsigned char *src=(const unsigned char*)bounce;
  for(U j=0;j<got;j++)dst[j]=src[j];
  done+=got;
  if(done>=next||done==bytes){field("Loaded bytes: ",done);while(next<=done)next+=0x10000000ULL;}
 }
 rc=bs->freepages(bounce,chunk_max/4096);if(rc){field("Bounce FreePages status: ",rc);f->close(f);bs->freepages(addr,pages);return 0;}
 f->close(f);unsigned *h=(unsigned*)addr;U *q=(U*)addr;
 if(h[0]!=0x4c4d5341||(h[1]!=1&&h[1]!=2)||q[13]!=bytes||q[8]<128||q[8]>=q[9]||q[9]>=q[10]||q[10]>=q[12]||q[12]>=bytes){msg("Invalid ASMBIN header\r\n");return 0;}
 info.model_address=addr;info.model_bytes=bytes;info.model_checksum=checksum((const unsigned char*)addr,bytes);field("Model FNV1a64: ",info.model_checksum);msg("[PASS] Model loaded and header checked\r\n");return 1;
}
/* 独立ページテーブルとスタック。UEFI LoaderDataとして予約する。 */
extern void EFIAPI kernel_enter(U cr3,U stack,BOOTINFO *bi) __attribute__((noreturn));
static U tables, stack_base;
static int prepare_kernel(BS *bs){
 tables=0xffffffffULL; stack_base=0xffffffffULL;
 if(bs->allocpages(1,2,18,&tables))return 0;
 if(bs->allocpages(1,2,16,&stack_base))return 0;
 volatile U *t=(volatile U*)tables;
 for(U i=0;i<18*512;i++)t[i]=0;
 t[0]=(tables+4096)|3;
 for(U i=0;i<16;i++){
  t[512+i]=(tables+(2+i)*4096)|3;
  for(U j=0;j<512;j++)t[(2+i)*512+j]=((i*512+j)*0x200000ULL)|0x83;
 }
 field("Kernel CR3 prepared: ",tables);field("Kernel stack base: ",stack_base);
 return 1;
}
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
/* 新しいスタック上で実行する診断カーネル。 */
void EFIAPI kernel_main(BOOTINFO *bi){
 U cr3,rsp;__asm__ volatile("mov %%cr3,%0; mov %%rsp,%1":"=r"(cr3),"=r"(rsp));
 msg("[6] Independent kernel entered\r\n");field("Kernel CR3: ",cr3);field("Kernel RSP: ",rsp);
 if(cr3!=tables||rsp<stack_base||rsp>=stack_base+65536||bi!=&info||bi->magic!=0x4c4c4d424f4f5431ULL||bi->version!=2||bi->size!=sizeof(*bi)){msg("[FAIL] Kernel handoff\r\n");goto halt;}
 msg("[PASS] Independent CR3 and stack\r\n");
 if(!exception_init()){msg("[FAIL] Exception self-test\r\n");goto halt;}
 if(bi->descriptor_bytes<sizeof(DESC)||bi->map_bytes>sizeof(buf)||bi->map_bytes%bi->descriptor_bytes||bi->map_address!=(U)buf){msg("[FAIL] BootInfo map\r\n");goto halt;}
 U high=0;for(U i=0;i<bi->map_bytes;i+=bi->descriptor_bytes){DESC *d=(DESC*)(bi->map_address+i);if(d->type==7){U end=d->phys+d->pages*4096;if(end>0x100000000ULL)high+=end-(d->phys>0x100000000ULL?d->phys:0x100000000ULL);}}
 field("Conventional RAM above 4 GiB (bytes): ",high);msg("[PASS] Kernel BootInfo map\r\n");
 field("Kernel model address: ",bi->model_address);field("Kernel model bytes: ",bi->model_bytes);
 U hash=checksum((const unsigned char*)bi->model_address,bi->model_bytes);field("Kernel model FNV1a64: ",hash);
 if(hash!=bi->model_checksum){msg("[FAIL] Kernel model checksum\r\n");goto halt;}
 msg("[PASS] Kernel model checksum\r\n[DONE] Power off VM.\r\n");
 halt: for(;;)idle();
}
S EFIAPI efi_main(P image, ST *st){
 out=st->out; BS *bs=st->bs;
 say(L"asm-llm Extended v0.5.4 UEFI kernel handoff\r\n[1] Before COM1 initialization\r\n");
 unsigned char lsr=rd(0x3fd);
 say(L"COM1 initial LSR: ");hex(lsr);say(L"\r\n");
 if(lsr==0xff){say(L"[FAIL] COM1 absent or inaccessible. Power off VM.\r\n");for(;;)idle();}
 serial_init();
 say(L"[2] COM1 initialized\r\n");
 /* 古い受信データを有限回だけ破棄する。 */
 for(unsigned i=0;i<256;i++){lsr=rd(0x3fd);if(lsr==0xff||!(lsr&1))break;(void)rd(0x3f8);}
 say(L"[3] Waiting for lowercase a via COM1\r\n");
 msg("v0.5.4: send lowercase a to begin\r\n");
 for(;;){lsr=rd(0x3fd);if(lsr!=0xff&&(lsr&1)){unsigned char c=rd(0x3f8);if(c=='a'&&!(lsr&0x1e))break;}idle();}
 say(L"[4] Received a; loading model\r\n");
 msg("[4] Received a\r\n");
 if(!load_model(bs)){msg("[FAIL] Model load; power off VM.\r\n");goto stop;}
 /* 16GiB identity mapの範囲内にローダー全体があることを確認する。 */
 if((U)buf+sizeof(buf)>0x400000000ULL||(U)&info+sizeof(info)>0x400000000ULL||(U)kernel_main>=0x400000000ULL||(U)kernel_enter>=0x400000000ULL){msg("[FAIL] Loader outside identity map\r\n");goto stop;}
 U cr4;__asm__ volatile("mov %%cr4,%0":"=r"(cr4));
 if(cr4&(1ULL<<12)){msg("[FAIL] Five-level paging unsupported\r\n");goto stop;}
 if(!prepare_kernel(bs)){msg("[FAIL] Kernel allocation\r\n");goto stop;}
 S rc=0; unsigned ver=0; U size,key,stride;
 /* 最終マップ取得から離脱まで、他のUEFIサービスを呼ばない。 */
 for(unsigned attempt=0;attempt<8;attempt++){
  size=sizeof(buf);key=0;stride=0;
  rc=bs->map(&size,buf,&key,&stride,&ver);
  if(rc||stride<sizeof(DESC)||size>sizeof(buf)||size%stride){msg("GetMemoryMap failed\r\n");field("status: ",rc);goto stop;}
  info.magic=0x4c4c4d424f4f5431ULL;info.version=2;info.size=sizeof(info);info.map_address=(U)buf;info.map_bytes=size;info.descriptor_bytes=stride;info.descriptor_version=ver;info.map_key=key;
  msg("[5] Final map acquired; calling ExitBootServices\r\n");
  rc=bs->exit_boot(image,key);
  if(!rc)goto exited;
  if(rc!=0x8000000000000002ULL)break;
 }
 msg("ExitBootServices failed\r\n");field("status: ",rc);goto stop;
 exited:
 /* ここから先はUEFIサービスを一切使用しない。独自ページテーブル・スタックへ移行する。 */
 __asm__ volatile("cli" ::: "memory");
 msg("[PASS] ExitBootServices\r\n");
 field("BootInfo address: ",(U)&info);
 msg("Switching CR3 and stack\r\n");
 kernel_enter(tables,stack_base+65536,&info);
 stop: /* 診断終了後は意図的な HLT を避け、停止警告との混同を防ぐ。 */
 for(;;)idle();
}
