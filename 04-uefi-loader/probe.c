/* v1.6.0: UEFIモデルロード、BootInfo構築、独立カーネルへの移行。 */
typedef unsigned long long U;
typedef unsigned short C;
typedef void *P;
typedef U S;
#define EFIAPI __attribute__((ms_abi))
typedef struct { U sig; unsigned rev,size,crc,res; } HDR;
typedef struct OUT OUT;
struct OUT { P reset; S (EFIAPI *print)(OUT*,C*); };
typedef struct { HDR h; P vendor; unsigned revision; P cinhandle,cin,cout_handle; OUT *out; P errhandle,err,runtime; struct BS *bs; U config_count; P config; } ST;
typedef struct BS { HDR h; P raise,restore; S (EFIAPI *allocpages)(unsigned,unsigned,U,U*); S (EFIAPI *freepages)(U,U); S (EFIAPI *map)(U*,P,U*,U*,unsigned*); P allocpool; S (EFIAPI *freepool)(P); P before_handle[9]; S (EFIAPI *handle)(P,P,P*); P before_exit[9]; S (EFIAPI *exit_boot)(P,U); P after_exit[9]; S (EFIAPI *locate)(unsigned,P,P,U*,P**); } BS;
typedef struct { unsigned type,pad; U phys,virt,pages,attr; } DESC;
static unsigned char buf[262144] __attribute__((aligned(8)));
static OUT *out;
static void say(C *s){out->print(out,s);}
static void hex(U x){ C s[19]; s[0]='0';s[1]='x'; for(int i=0;i<16;i++){unsigned n=(x>>((15-i)*4))&15;s[i+2]=n<10?'0'+n:'A'+n-10;}s[18]=0;say(s);}
#include "bootinfo.h"
static BOOTINFO info;
_Static_assert(__builtin_offsetof(ST,config)==112,"UEFI configuration table offset");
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
/* Split format: MODEL.SPL contains one little-endian uint64 total size.
 * M000.BIN ... M011.BIN hold consecutive 1 GiB chunks on the same volume. */
#define PART_BYTES 0x40000000ULL
static FILE *model_root;
static U part_index,part_left;
static int split_mode;
static int file_size(FILE *f,U *bytes){U n=sizeof(fileinfo);S rc=f->getinfo(f,&fi_guid,&n,fileinfo);if(rc||n<24)return 0;*bytes=fileinfo[1];return 1;}
static int open_part(FILE **f,U remaining){
 C name[]=L"\\M000.BIN";U i=part_index;
 if(i>=12)return 0;
 name[2]='0'+i/100;name[3]='0'+(i/10)%10;name[4]='0'+i%10;
 if(model_root->open(model_root,f,name,1,0))return 0;
 U expected=remaining<PART_BYTES?remaining:PART_BYTES,n=0;
 if(!file_size(*f,&n)||n!=expected){(*f)->close(*f);*f=0;return 0;}
 part_left=n;field("Split part index: ",part_index++);field("Split part bytes: ",n);return 1;
}
static int load_model(BS *bs){
 P *handles=0; U count=0; FILE *f=0; S rc=bs->locate(2,&fs_guid,0,&count,&handles);U bytes=0;
 if(rc){field("Locate filesystem status: ",rc);return 0;}
 for(U i=0;i<count;i++){
  FS *fs=0;FILE *root=0;if(bs->handle(handles[i],&fs_guid,(P*)&fs)||fs->root(fs,&root))continue;
  if(!root->open(root,&f,L"\\MODEL.SPL",1,0)){
   U n=0,got=8;int ok=file_size(f,&n)&&n==8&&!f->read(f,&got,&bytes)&&got==8;f->close(f);f=0;
   if(!ok){root->close(root);bs->freepool(handles);msg("Invalid MODEL.SPL\r\n");return 0;}
   split_mode=1;model_root=root;break;
  }
  if(!root->open(root,&f,L"\\MODEL.ASMBIN",1,0)){model_root=root;break;}
  root->close(root);f=0;
 }
 bs->freepool(handles);if(!model_root){msg("Model not found\r\n");return 0;}
 if(!split_mode&&!file_size(f,&bytes)){f->close(f);model_root->close(model_root);return 0;}
 field("Model file bytes: ",bytes);if(bytes<128||bytes>0x300000000ULL){if(f)f->close(f);model_root->close(model_root);return 0;}
 if(split_mode){msg("[model] Split FAT32 input\r\n");if(!open_part(&f,bytes)){model_root->close(model_root);return 0;}}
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
  if(split_mode&&!part_left){f->close(f);f=0;if(!open_part(&f,bytes-done)){msg("[FAIL] Split part missing or wrong size\r\n");model_root->close(model_root);bs->freepages(bounce,chunk_max/4096);bs->freepages(addr,pages);return 0;}}
  U chunk=bytes-done;if(chunk>chunk_max)chunk=chunk_max;if(split_mode&&chunk>part_left)chunk=part_left;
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
  done+=got;if(split_mode)part_left-=got;
  if(done>=next||done==bytes){field("Loaded bytes: ",done);while(next<=done)next+=0x10000000ULL;}
 }
 rc=bs->freepages(bounce,chunk_max/4096);if(rc){field("Bounce FreePages status: ",rc);f->close(f);bs->freepages(addr,pages);return 0;}
 f->close(f);model_root->close(model_root);if(split_mode)msg("[PASS] Split model reassembled\r\n");unsigned *h=(unsigned*)addr;U *q=(U*)addr;
 if(h[0]!=0x4c4d5341||(h[1]!=1&&h[1]!=2&&h[1]!=3)||(h[1]==3&&h[28]!=2)||q[13]!=bytes||q[8]<128||q[8]>=q[9]||q[9]>=q[10]||q[10]>=q[12]||q[12]>=bytes){msg("Invalid ASMBIN header\r\n");return 0;}
 info.model_address=addr;info.model_bytes=bytes;info.model_checksum=checksum((const unsigned char*)addr,bytes);field("Model FNV1a64: ",info.model_checksum);msg("[PASS] Model loaded and header checked\r\n");return 1;
}
/* 独立ページテーブルとスタック。UEFI LoaderDataとして予約する。 */
extern void EFIAPI kernel_enter(U cr3,U stack,BOOTINFO *bi,U entry) __attribute__((noreturn));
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
  for(U j=0;j<512;j++)t[(2+i)*512+j]=((i*512+j)*0x200000ULL)|0x83|((i==3 && j>=496)?0x18:0);
 }
 field("Kernel CR3 prepared: ",tables);field("Kernel stack base: ",stack_base);
 return 1;
}
/* 固定物理アドレスの ELF64 ET_EXEC。単一 PT_LOAD のみ許可。 */
typedef struct { unsigned char ident[16]; unsigned short type,machine; unsigned version; U entry,phoff,shoff; unsigned flags; unsigned short ehsize,phentsize,phnum,shentsize,shnum,shstrndx; } EH;
typedef struct { unsigned type,flags; U offset,vaddr,paddr,filesz,memsz,align; } PH;
static unsigned char elf[262144] __attribute__((aligned(8)));
static U load_kernel(BS *bs){
 P *handles=0; U count=0; FILE *f=0;
 if(bs->locate(2,&fs_guid,0,&count,&handles))return 0;
 for(U i=0;i<count;i++){FS *fs=0;FILE *root=0;if(bs->handle(handles[i],&fs_guid,(P*)&fs)||fs->root(fs,&root))continue; S rc=root->open(root,&f,L"\\KERNEL.ELF",1,0);root->close(root);if(!rc)break;f=0;}
 bs->freepool(handles);if(!f)return 0;
 U n=sizeof(fileinfo);if(f->getinfo(f,&fi_guid,&n,fileinfo)||n<24){f->close(f);return 0;}
 U bytes=fileinfo[1];if(bytes<sizeof(EH)||bytes>sizeof(elf)){f->close(f);return 0;}
 U done=0;while(done<bytes){U got=bytes-done;if(f->read(f,&got,elf+done)||!got||got>bytes-done){f->close(f);return 0;}done+=got;}f->close(f);
 EH *h=(EH*)elf;if(*(unsigned*)elf!=0x464c457f||h->ident[4]!=2||h->ident[5]!=1||h->ident[6]!=1||h->type!=2||h->machine!=62||h->version!=1||h->ehsize!=sizeof(EH)||h->phentsize!=sizeof(PH)||h->phnum!=1||h->phoff>bytes-sizeof(PH))return 0;
 PH *p=(PH*)(elf+h->phoff);if(p->type!=1||!(p->flags&1)||p->vaddr!=p->paddr||p->paddr!=0x2000000||!p->memsz||p->memsz>0x200000||p->filesz>p->memsz||p->offset>bytes||p->filesz>bytes-p->offset||h->entry<p->vaddr||h->entry-p->vaddr>=p->filesz)return 0;
 U addr=p->paddr,pages=(p->memsz+4095)/4096; S rc=bs->allocpages(2,2,pages,&addr);if(rc){field("ELF AllocatePages status: ",rc);return 0;}
 volatile unsigned char *dst=(volatile unsigned char*)addr;for(U i=0;i<pages*4096;i++)dst[i]=0;for(U i=0;i<p->filesz;i++)dst[i]=elf[p->offset+i];
 field("ELF load address: ",addr);field("ELF entry: ",h->entry);msg("[PASS] ELF kernel loaded\r\n");return h->entry;
}
S EFIAPI efi_main(P image, ST *st){
 out=st->out; BS *bs=st->bs;
 say(L"asm-llm Extended v1.6.0 UEFI kernel handoff\r\n[1] Before COM1 initialization\r\n");
 unsigned char lsr=rd(0x3fd);
 say(L"COM1 initial LSR: ");hex(lsr);say(L"\r\n");
 if(lsr==0xff){say(L"[FAIL] COM1 absent or inaccessible. Power off VM.\r\n");for(;;)idle();}
 serial_init();
 say(L"[2] COM1 initialized\r\n");
 /* 古い受信データを有限回だけ破棄する。 */
 for(unsigned i=0;i<256;i++){lsr=rd(0x3fd);if(lsr==0xff||!(lsr&1))break;(void)rd(0x3f8);}
 say(L"[3] Waiting for lowercase a via COM1\r\n");
 msg("v1.6.0: send lowercase a to begin\r\n");
 for(;;){lsr=rd(0x3fd);if(lsr!=0xff&&(lsr&1)){unsigned char c=rd(0x3f8);if(c=='a'&&!(lsr&0x1e))break;}idle();}
 say(L"[4] Received a; loading model\r\n");
 msg("[4] Received a\r\n");
 if(!load_model(bs)){msg("[FAIL] Model load; power off VM.\r\n");goto stop;}
 /* 16GiB identity mapの範囲内にローダー全体があることを確認する。 */
 if((U)buf+sizeof(buf)>0x400000000ULL||(U)&info+sizeof(info)>0x400000000ULL||(U)kernel_enter>=0x400000000ULL){msg("[FAIL] Loader outside identity map\r\n");goto stop;}
 U cr4;__asm__ volatile("mov %%cr4,%0":"=r"(cr4));
 if(cr4&(1ULL<<12)){msg("[FAIL] Five-level paging unsupported\r\n");goto stop;}
 if(!prepare_kernel(bs)){msg("[FAIL] Kernel allocation\r\n");goto stop;}
 U entry=load_kernel(bs); if(!entry){msg("[FAIL] ELF load\r\n");goto stop;}
 info.kernel_cr3=tables;info.stack_base=stack_base;
 /* ACPI 2.0 configuration table preferred, ACPI 1.0 fallback. */
 typedef struct { GUID guid; P table; } CONFIG;
 CONFIG *cfg=st->config;
 for(U i=0;i<st->config_count && i<4096;i++){
  GUID *g=&cfg[i].guid;
  if(g->b==0xe4f1 && g->c==0x11d3 && g->a==0x8868e871){
   const unsigned char tail[]={0xbc,0x22,0,0x80,0xc7,0x3c,0x88,0x81};int ok=1;for(int j=0;j<8;j++)if(g->d[j]!=tail[j])ok=0;if(ok){info.rsdp=(U)cfg[i].table;break;}
  }
  if(g->a==0xeb9d2d30 && g->b==0x2d88 && g->c==0x11d3){const unsigned char tail[]={0x9a,0x16,0,0x90,0x27,0x3f,0xc1,0x4d};int ok=1;for(int j=0;j<8;j++)if(g->d[j]!=tail[j])ok=0;if(ok)info.rsdp=(U)cfg[i].table;}
 }
 U ap=0x8000;if(!bs->allocpages(2,2,1,&ap))info.ap_page=ap;
 field("ACPI RSDP: ",info.rsdp);field("Reserved AP page: ",info.ap_page);
 S rc=0; unsigned ver=0; U size,key,stride;
 /* 最終マップ取得から離脱まで、他のUEFIサービスを呼ばない。 */
 for(unsigned attempt=0;attempt<8;attempt++){
  size=sizeof(buf);key=0;stride=0;
  rc=bs->map(&size,buf,&key,&stride,&ver);
  if(rc||stride<sizeof(DESC)||size>sizeof(buf)||size%stride){msg("GetMemoryMap failed\r\n");field("status: ",rc);goto stop;}
  info.magic=0x4c4c4d424f4f5431ULL;info.version=4;info.size=sizeof(info);info.map_address=(U)buf;info.map_bytes=size;info.descriptor_bytes=stride;info.descriptor_version=ver;info.map_key=key;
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
 kernel_enter(tables,stack_base+65536,&info,entry);
 stop: /* 診断終了後は意図的な HLT を避け、停止警告との混同を防ぐ。 */
 for(;;)idle();
}
