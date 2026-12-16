/* v1.9.0: UEFIモデルロード、BootInfo構築、独立カーネルへの移行。 */
typedef unsigned long long U;
typedef unsigned short C;
typedef void *P;
typedef U S;
#define EFIAPI __attribute__((ms_abi))
typedef struct { U sig; unsigned rev,size,crc,res; } HDR;
typedef struct OUT OUT;
struct OUT { P reset; S (EFIAPI *print)(OUT*,C*); };
typedef struct { HDR h; P vendor; unsigned revision; P cinhandle,cin,cout_handle; OUT *out; P errhandle,err,runtime; struct BS *bs; U config_count; P config; } ST;
typedef struct BS { HDR h; P raise,restore; S (EFIAPI *allocpages)(unsigned,unsigned,U,U*); S (EFIAPI *freepages)(U,U); S (EFIAPI *map)(U*,P,U*,U*,unsigned*); P allocpool; S (EFIAPI *freepool)(P); S (EFIAPI *create_event)(unsigned,U,P,P,P*); P set_timer,wait_event,signal_event; S (EFIAPI *close_event)(P); S (EFIAPI *check_event)(P); P install_protocol,reinstall_protocol,uninstall_protocol; S (EFIAPI *handle)(P,P,P*); P before_exit[9]; S (EFIAPI *exit_boot)(P,U); P monotonic; S (EFIAPI *stall)(U); S (EFIAPI *watchdog)(U,U,U,C*); S (EFIAPI *connect)(P,P,P,unsigned char); S (EFIAPI *disconnect)(P,P,P); S (EFIAPI *open_protocol)(P,P,P*,P,P,unsigned); P close_protocol,open_info,protocols; S (EFIAPI *locate)(unsigned,P,P,U*,P**); } BS;
typedef struct { unsigned type,pad; U phys,virt,pages,attr; } DESC;
static unsigned char buf[262144] __attribute__((aligned(8)));
static OUT *out;
static void say(C *s){out->print(out,s);}
static void hex(U x){ C s[19]; s[0]='0';s[1]='x'; for(int i=0;i<16;i++){unsigned n=(x>>((15-i)*4))&15;s[i+2]=n<10?'0'+n:'A'+n-10;}s[18]=0;say(s);}
#include "bootinfo.h"
#include "model_memory.h"
static BOOTINFO info;
static U physical_cap;
_Static_assert(__builtin_offsetof(ST,config)==112,"UEFI configuration table offset");
_Static_assert(__builtin_offsetof(BS,exit_boot)==232,"UEFI ABI offset");
#include "hal/hal_platform.h"
static inline void idle(void){hal_idle();}
static inline void put(char c){hal_serial_put(c);}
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
_Static_assert(__builtin_offsetof(BS,create_event)==80 && __builtin_offsetof(BS,check_event)==120,"Event ABI");
_Static_assert(__builtin_offsetof(BS,handle)==152,"handle ABI");
_Static_assert(__builtin_offsetof(BS,locate)==312,"locate ABI");
_Static_assert(__builtin_offsetof(BS,watchdog)==256,"watchdog ABI");
_Static_assert(__builtin_offsetof(BS,disconnect)==272,"disconnect ABI");
_Static_assert(__builtin_offsetof(BS,open_protocol)==280,"open protocol ABI");
#include "hal/x86_64/pci.h"
#include "uefi_nic.inc"
_Static_assert(__builtin_offsetof(BS,connect)==264,"ConnectController ABI");
#define EFI_NOT_FOUND 0x800000000000000eULL
#ifdef BM19_NETBOOT
/* Experimental boot bundle: generated from a verified release ISO. The
 * model remains on a local disk in this step. No firmware HTTP client yet. */
#include "netboot_payload.h"
#ifdef BM19_REMOTE_MODEL
#include "netboot_remote.h"
#include "netboot_http.inc"
#endif
static GUID root_bridge_guid={0x2f707ebb,0x4a1a,0x11d4,{0x9a,0x38,0,0x90,0x27,0x3f,0xc1,0x4d}};
/* Network-first firmware may not have connected storage drivers. Connect
 * PCI root bridges non-recursively, then only mass-storage controllers.
 * Do not disconnect/reconnect the active network controller. */
static void netboot_connect_storage(BS *bs){
 P *handles=0;U count=0;S rc=bs->locate(2,&root_bridge_guid,0,&count,&handles);
 field("[netboot] root bridge locate status: ",rc);
 if(!rc){
  for(U i=0;i<count;i++)field("[netboot] root bridge connect: ",bs->connect(handles[i],0,0,0));
  bs->freepool(handles);
 }
 handles=0;count=0;rc=bs->locate(2,&pci_io_guid,0,&count,&handles);
 field("[netboot] PCI locate status: ",rc);
 if(rc)return;
 U found=0;
 for(U i=0;i<count;i++){
  EFI_PCI_IO *io=0;U seg,b,d,f;
  if(bs->handle(handles[i],&pci_io_guid,(P*)&io)||!io||!io->location||io->location(io,&seg,&b,&d,&f)||seg||b>255||d>31||f>7)continue;
  unsigned cls=hal_pci_read(0,(unsigned)b,(unsigned)d,(unsigned)f,8)>>24;
  if(cls!=1)continue;
  found++;field("[netboot] storage BDF: ",(b<<8)|(d<<3)|f);
  field("[netboot] storage connect status: ",bs->connect(handles[i],0,0,1));
 }
 bs->freepool(handles);field("[netboot] storage controllers: ",found);
}
#endif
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
/* Discovery reads only the manifest and first 128 bytes, never model weights. */
#include "gemma_profile.h"
#define MODEL_CAP 16
static struct { P handle; U bytes; unsigned split,dim,layers,version; } candidates[MODEL_CAP];
static unsigned candidate_count;
static U header[16];
static int header_ok(U bytes){
 unsigned *h=(unsigned*)header;
 return bytes>=128 && bytes<=0x300000000ULL && h[0]==0x4c4d5341 &&
 (h[1]==1||h[1]==2||(h[1]==3&&h[28]==2)||(gemma_v4_prefix(h)&&header[8]==192)) && header[13]==bytes &&
 header[8]>=128 && header[8]<header[9] && header[9]<header[10] &&
 header[10]<header[12] && header[12]<bytes;
}
static int inspect_volume(FILE *root,U *bytes,unsigned *split){
 FILE *f=0; U n=0,got=8; *split=0; *bytes=0;
 if(!root->open(root,&f,L"\\MODEL.SPL",1,0)){
  int ok=file_size(f,&n)&&n==8&&!f->read(f,&got,bytes)&&got==8;
  f->close(f); f=0; if(!ok||*bytes<128||*bytes>MODEL_MAX_BYTES)return 0;
  *split=1;
  for(U i=0,left=*bytes;left;i++){
   C name[]=L"\\M000.BIN"; name[2]='0'+i/100;name[3]='0'+i/10%10;name[4]='0'+i%10;
   U expected=left<PART_BYTES?left:PART_BYTES;
   if(root->open(root,&f,name,1,0))return 0;
   int ok=file_size(f,&n)&&n==expected;
   if(ok&&i==0){got=128;ok=!f->read(f,&got,header)&&got==128;}
   f->close(f);f=0;if(!ok)return 0;left-=expected;
  }
 }else{
  if(root->open(root,&f,L"\\MODEL.ASMBIN",1,0))return 0;
  got=128;int ok=file_size(f,bytes)&&*bytes>=128&&!f->read(f,&got,header)&&got==128;
  f->close(f);if(!ok)return 0;
 }
 return header_ok(*bytes);
}
static int discover_models(BS *bs){
 P *handles=0;U count=0;candidate_count=0;
 S rc=bs->locate(2,&fs_guid,0,&count,&handles);
 if(rc){field("Locate filesystem status: ",rc);return 0;}
 for(U i=0;i<count;i++){
  FS *fs=0;FILE *root=0;U bytes;unsigned split;
  if(bs->handle(handles[i],&fs_guid,(P*)&fs)||fs->root(fs,&root))continue;
  int ok=inspect_volume(root,&bytes,&split);root->close(root);
  if(!ok)continue;
  if(candidate_count==MODEL_CAP){bs->freepool(handles);msg("Too many model volumes\r\n");return 0;}
  unsigned j=candidate_count++, *h=(unsigned*)header;
  candidates[j].handle=handles[i];candidates[j].bytes=bytes;candidates[j].split=split;
  candidates[j].version=h[1];candidates[j].dim=h[2];candidates[j].layers=h[4];
 }
 bs->freepool(handles);field("Model candidates: ",candidate_count);return candidate_count!=0;
}
static void decimal(unsigned n){if(n>=10)decimal(n/10);put('0'+n%10);}
/* CONFIG.INI on a non-model, non-kernel volume overrides ISO defaults.
 * Reject ambiguous duplicate configuration volumes. */
static char config_text[4097];
static unsigned char config_saved[2][4096];
static U config_saved_bytes[2];
static void config_snapshot_offer(ConfigSources *s,unsigned priority,char *text,U n,int ok){
 if(ok&&n<=sizeof(config_saved[0])){
  config_saved_bytes[priority]=n;
  for(U i=0;i<n;i++)((volatile unsigned char*)config_saved[priority])[i]=(unsigned char)text[i];
 }
 config_offer(s,priority,text,n,ok);
}
static void config_snapshot_select(unsigned source){
 static const unsigned char defaults[]=
 "[Runtime]\nContextSize=2048\nCores=1\nMaxTokens=1024\nNumericBackend=FAST\n"
 "[Boot]\nModelSelect=MENU\nDefaultModel=AUTO\n"
 "[Network]\nEnabled=0\nDHCP=1\nIPAddress=0.0.0.0\nSubnetMask=0.0.0.0\nGateway=0.0.0.0\n"
 "[Web]\nEnabled=0\nPort=8080\n";
 const unsigned char *p=defaults;U n=sizeof(defaults)-1;
 if(source==CONFIG_ISO||source==CONFIG_EXTERNAL){
  unsigned j=source==CONFIG_EXTERNAL?1:0;p=config_saved[j];n=config_saved_bytes[j];
 }
 for(U i=0;i<n;i++)((volatile unsigned char*)info.config_data)[i]=p[i];
 info.config_bytes=n;info.config_checksum=checksum(p,n);
}
static int read_config(BS *bs){
#ifdef BM19_REMOTE_MODEL
 BM_REMOTE remote;
 if(!bm_remote_open(bs,&remote,BM19_CONFIG_URL,4096))return 0;
 U n=remote.size;int ok=bm_remote_read(&remote,config_text,n);bm_remote_close(&remote);
 ConfigSources remote_sources;config_sources_init(&remote_sources);
 config_snapshot_offer(&remote_sources,0,config_text,n,ok);
 if(remote_sources.bad[0]||config_resolve(&remote_sources,&info.config)!=CONFIG_ISO)return 0;
 config_snapshot_select(CONFIG_ISO);msg("[config] HTTP CONFIG.INI\r\n");return 1;
#else
 P *handles=0;U count=0;ConfigSources sources;
 config_sources_init(&sources);info.config=config_defaults();
#ifdef BM19_NETBOOT
 if(sizeof(bm19_config)>4096)return 0;
 for(U i=0;i<sizeof(bm19_config);i++)config_text[i]=(char)bm19_config[i];
 config_snapshot_offer(&sources,0,config_text,sizeof(bm19_config),1);
#endif
 S locate_rc=bs->locate(2,&fs_guid,0,&count,&handles);
 field("[config] filesystem locate status: ",locate_rc);
 field("[config] filesystem count: ",count);
#ifdef BM19_NETBOOT
 if(locate_rc&&locate_rc!=EFI_NOT_FOUND)return 0;
 if(locate_rc==EFI_NOT_FOUND){count=0;handles=0;}
#else
 if(locate_rc)return 0;
#endif
 for(U i=0;i<count;i++){
  FS *fs=0;FILE *root=0,*f=0,*k=0;U bytes=0;unsigned split=0;
  if(bs->handle(handles[i],&fs_guid,(P*)&fs)||fs->root(fs,&root))continue;
  if(inspect_volume(root,&bytes,&split)){root->close(root);continue;}
  unsigned priority=1;
  if(!root->open(root,&k,L"\\KERNEL.ELF",1,0)){k->close(k);priority=0;}
#ifdef BM19_NETBOOT
  /* Embedded boot bundle replaces the ISO tier; external config still wins. */
  if(!priority){root->close(root);continue;}
#endif
  if(!root->open(root,&f,L"\\CONFIG.INI",1,0)){
   U n=0;int ok=file_size(f,&n)&&n<=4096;U got=n;
   if(ok)ok=!f->read(f,&got,config_text)&&got==n;
   f->close(f);config_snapshot_offer(&sources,priority,config_text,n,ok);
  }root->close(root);
 }if(handles)bs->freepool(handles);
 if(sources.bad[0])msg("[WARN] Invalid or duplicate ISO CONFIG.INI; ignored\r\n");
 if(sources.bad[1])msg("[WARN] Invalid or duplicate external CONFIG.INI; ignored\r\n");
 unsigned source=config_resolve(&sources,&info.config);config_snapshot_select(source);
#ifdef BM19_NETBOOT
 msg(source==CONFIG_EXTERNAL?"[config] external\r\n":source==CONFIG_ISO?"[config] embedded\r\n":"[config] defaults\r\n");
#else
 msg(source==CONFIG_EXTERNAL?"[config] external\r\n":source==CONFIG_ISO?"[config] ISO\r\n":"[config] defaults\r\n");
#endif
 return 1;
#endif
}
static unsigned select_model(void){
 for(unsigned i=0;i<candidate_count;i++){
  decimal(i+1);msg(". ");
  if(candidates[i].version==3||candidates[i].version==4){msg("Gemma3");if(candidates[i].version==4)msg(" 4B text");else if(candidates[i].dim==640&&candidates[i].layers==18)msg(" 270M");else if(candidates[i].dim==1152&&candidates[i].layers==26)msg(" 1B");}
  else {msg("Qwen-format");if(candidates[i].dim==2048&&candidates[i].layers==28)msg(" 1.7B shape");}
  msg(" bytes=");hx(candidates[i].bytes);msg(candidates[i].split?" split\r\n":" single\r\n");
 }
 if(info.config.auto_select){
  unsigned match=0,chosen=0;
  for(unsigned i=0;i<candidate_count;i++){
   unsigned id=model_profile(candidates[i].version,candidates[i].dim,candidates[i].layers);
   if(info.config.model&&id==info.config.model){match++;chosen=i;}
  }if(match==1)return chosen;
  if(info.config.model)msg("[config] DefaultModel unavailable or ambiguous; manual selection\r\n");
 }
 if(candidate_count==1)return 0;
 /* GUI V0.2.3 unlocks input only on a standalone asm-llm> prompt. */
 msg("Select model number, then Enter:\r\nasm-llm> ");
 unsigned n=0,digits=0,invalid=0;
 for(;;){
  unsigned char l=hal_serial_status();if(l==0xff||!(l&1)){idle();continue;}
  unsigned char c=hal_serial_read();if(l&0x1e){invalid=1;continue;}
  if(c=='\r'||c=='\n'){
   /* Ignore empty CR/LF (including a queued terminal newline). */
   if(!invalid&&!digits)continue;
   if(!invalid&&digits&&n>=1&&n<=candidate_count){msg("\r\n");return n-1;}
   msg("\r\nInvalid selection; retry:\r\nasm-llm> ");n=digits=invalid=0;
  }else if(c>='0'&&c<='9'){
   if(digits<2){n=n*10+c-'0';digits++;put(c);}else invalid=1;
  }else if(c==8||c==127){if(digits){n/=10;digits--;msg("\b \b");}}
  else invalid=1;
 }
}
#ifdef BM19_REMOTE_MODEL
/* Read into the same high physical model allocation as the FAT path.
 * Only the 1 MiB low-memory bounce buffer is additional model storage. */
static int load_remote_model(BS *bs){
 BM_REMOTE r;U addr=0,pages=0,bounce=0xffffffffULL;int allocated=0,bounced=0,ok=0;
 const U chunk_max=0x100000ULL;
 if(!bm_remote_open(bs,&r,BM19_MODEL_URL,MODEL_MAX_BYTES))return 0;
 U bytes=r.size;
 if(bytes<128||!bm_remote_read(&r,header,128)||!header_ok(bytes)){msg("[FAIL] HTTP ASMBIN header\r\n");goto end;}
 field("Model file bytes: ",bytes);
 U size=sizeof(buf),key=0,stride=0;unsigned ver=0;struct model_memory_plan plan;
 S rc=bs->map(&size,buf,&key,&stride,&ver);
 if(rc||!model_memory_plan_bounded(buf,size,stride,bytes,physical_cap,&plan)||!plan.address){msg("[FAIL] HTTP model memory plan\r\n");goto end;}
 addr=plan.address;pages=plan.pages;
 rc=bs->allocpages(2,2,pages,&addr);if(rc){field("[http] AllocatePages: ",rc);goto end;}allocated=1;
 if(addr!=plan.address)goto end;
 rc=bs->allocpages(1,2,chunk_max/4096,&bounce);if(rc){field("[http] Bounce allocation: ",rc);goto end;}bounced=1;
 field("Model address: ",addr);field("Bounce address: ",bounce);
 for(U i=0;i<128;i++)((volatile unsigned char*)addr)[i]=((unsigned char*)header)[i];
 U done=128,next=0x10000000ULL;
 while(done<bytes){
  U chunk=bytes-done;if(chunk>chunk_max)chunk=chunk_max;
  if(!bm_remote_read(&r,(P)bounce,chunk)){field("[http] failed offset: ",done);goto end;}
  for(U i=0;i<chunk;i++)((volatile unsigned char*)(addr+done))[i]=((unsigned char*)bounce)[i];
  done+=chunk;if(done>=next||done==bytes){field("Loaded bytes: ",done);while(next<=done)next+=0x10000000ULL;}
 }
 if(r.left)goto end;
 U hash=checksum((const unsigned char*)addr,bytes);
 field("Model FNV1a64: ",hash);
 if(hash!=BM19_MODEL_EXPECTED_FNV){msg("[FAIL] HTTP model expected checksum mismatch\r\n");goto end;}
 info.model_address=addr;info.model_bytes=bytes;info.model_checksum=hash;ok=1;
 end:bm_remote_close(&r);
 if(bounced&&bs->freepages(bounce,chunk_max/4096))bm_http_fatal();
 if(!ok&&allocated&&bs->freepages(addr,pages))bm_http_fatal();
 if(ok){msg("[PASS] HTTP model stream complete\r\n");msg("[PASS] Model loaded and header checked\r\n");}
 return ok;
}
#endif
static int load_model(BS *bs){
#ifdef BM19_REMOTE_MODEL
 return load_remote_model(bs);
#else
 FILE *f=0;S rc;U bytes=0;FS *fs=0;
 if(!discover_models(bs)){msg("Model not found\r\n");return 0;}
 unsigned j=select_model();field("Selected model: ",j+1);
 if(bs->handle(candidates[j].handle,&fs_guid,(P*)&fs)||fs->root(fs,&model_root))return 0;
 unsigned split=0;
 if(!inspect_volume(model_root,&bytes,&split)||bytes!=candidates[j].bytes||split!=candidates[j].split){model_root->close(model_root);return 0;}
 split_mode=split;part_index=part_left=0;
 if(!split_mode&&model_root->open(model_root,&f,L"\\MODEL.ASMBIN",1,0)){model_root->close(model_root);return 0;}
 field("Model file bytes: ",bytes);if(bytes<128||bytes>MODEL_MAX_BYTES){if(f)f->close(f);model_root->close(model_root);return 0;}
 if(split_mode){msg("[model] Split FAT32 input\r\n");if(!open_part(&f,bytes)){model_root->close(model_root);return 0;}}
 U size=sizeof(buf),key=0,stride=0;unsigned ver=0;
 struct model_memory_plan plan;
 rc=bs->map(&size,buf,&key,&stride,&ver);
 if(rc||!model_memory_plan_bounded(buf,size,stride,bytes,physical_cap,&plan)){msg("[FAIL] Model memory map\r\n");goto close_model;}
 field("[mem] Model required bytes: ",plan.pages*4096);
 field("[mem] High conventional total: ",plan.total);
 field("[mem] High largest extent: ",plan.largest);
 U pages=plan.pages,addr=plan.address;
 if(!addr){msg("No contiguous high RAM for model\r\n");goto close_model;}
 rc=bs->allocpages(2,2,pages,&addr);if(rc){field("AllocatePages status: ",rc);goto close_model;}
 if(addr!=plan.address){msg("[FAIL] AllocateAddress mismatch\r\n");bs->freepages(addr,pages);goto close_model;}
 /* 低位RAMの中間バッファを使用し、ファームウェアへの高位ポインタ渡しを避ける。 */
 field("Model address: ",addr);
 U bounce=0xffffffffULL; const U chunk_max=0x100000ULL;
 rc=bs->allocpages(1,2,chunk_max/4096,&bounce);
 if(rc){field("Bounce AllocatePages status: ",rc);bs->freepages(addr,pages);goto close_model;}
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
   bs->freepages(bounce,chunk_max/4096);bs->freepages(addr,pages);goto close_model;
  }
  /* volatile により外部 memcpy ランタイムへの依存を避ける。 */
  volatile unsigned char *dst=(volatile unsigned char*)(addr+done);
  const unsigned char *src=(const unsigned char*)bounce;
  for(U j=0;j<got;j++)dst[j]=src[j];
  done+=got;if(split_mode)part_left-=got;
  if(done>=next||done==bytes){field("Loaded bytes: ",done);while(next<=done)next+=0x10000000ULL;}
 }
 rc=bs->freepages(bounce,chunk_max/4096);if(rc){field("Bounce FreePages status: ",rc);bs->freepages(addr,pages);goto close_model;}
 f->close(f);model_root->close(model_root);if(split_mode)msg("[PASS] Split model reassembled\r\n");unsigned *h=(unsigned*)addr;U *q=(U*)addr;
 if(h[0]!=0x4c4d5341||(h[1]!=1&&h[1]!=2&&h[1]!=3&&h[1]!=4)||(h[1]==3&&h[28]!=2)||(h[1]==4&&(!gemma_v4_prefix(h)||q[8]!=192))||q[13]!=bytes||q[8]<128||q[8]>=q[9]||q[9]>=q[10]||q[10]>=q[12]||q[12]>=bytes){msg("Invalid ASMBIN header\r\n");bs->freepages(addr,pages);return 0;}
 info.model_address=addr;info.model_bytes=bytes;info.model_checksum=checksum((const unsigned char*)addr,bytes);field("Model FNV1a64: ",info.model_checksum);msg("[PASS] Model loaded and header checked\r\n");return 1;
close_model:
 if(f)f->close(f);
 model_root->close(model_root);return 0;
#endif
}
/* 独立ページテーブルとスタック。UEFI LoaderDataとして予約する。 */
extern void EFIAPI kernel_enter(U cr3,U stack,BOOTINFO *bi,U entry) __attribute__((noreturn));
static U tables, stack_base;
static int prepare_kernel(BS *bs){
 U size=sizeof(buf),key=0,stride=0;unsigned ver=0;
 if(bs->map(&size,buf,&key,&stride,&ver)||!id_plan(buf,size,stride,physical_cap,&info.identity_limit))return 0;
 if(!id_span(info.identity_limit,info.model_address,info.model_bytes)||!id_span(info.identity_limit,(U)buf,sizeof(buf))||!id_span(info.identity_limit,(U)&info,sizeof(info))||!id_span(info.identity_limit,(U)kernel_enter,1))return 0;
 info.identity_table_pages=id_pages(info.identity_limit);
 tables=0xffffffffULL; stack_base=0xffffffffULL;
 if(bs->allocpages(1,2,info.identity_table_pages,&tables))return 0;
 if(bs->allocpages(1,2,16,&stack_base)){bs->freepages(tables,info.identity_table_pages);return 0;}
 if(!id_span(ID_MIN,stack_base,65536)||!id_build((volatile U*)tables,tables,info.identity_limit,(unsigned)info.identity_table_pages)){bs->freepages(stack_base,16);bs->freepages(tables,info.identity_table_pages);return 0;}
 field("[mem] Identity limit: ",info.identity_limit);field("[mem] Identity table pages: ",info.identity_table_pages);
 field("Kernel CR3 prepared: ",tables);field("Kernel stack base: ",stack_base);
 return 1;
}
/* 固定物理アドレスの ELF64 ET_EXEC。単一 PT_LOAD のみ許可。 */
typedef struct { unsigned char ident[16]; unsigned short type,machine; unsigned version; U entry,phoff,shoff; unsigned flags; unsigned short ehsize,phentsize,phnum,shentsize,shnum,shstrndx; } EH;
typedef struct { unsigned type,flags; U offset,vaddr,paddr,filesz,memsz,align; } PH;
static unsigned char elf[262144] __attribute__((aligned(8)));
static U load_kernel(BS *bs){
#ifdef BM19_NETBOOT
 U bytes=sizeof(bm19_kernel);
 if(bytes<sizeof(EH)||bytes>sizeof(elf))return 0;
 for(U i=0;i<bytes;i++)((volatile unsigned char*)elf)[i]=bm19_kernel[i];
 msg("[netboot] embedded KERNEL.ELF\r\n");
#else
 P *handles=0; U count=0; FILE *f=0;
 if(bs->locate(2,&fs_guid,0,&count,&handles))return 0;
 for(U i=0;i<count;i++){FS *fs=0;FILE *root=0;if(bs->handle(handles[i],&fs_guid,(P*)&fs)||fs->root(fs,&root))continue; S rc=root->open(root,&f,L"\\KERNEL.ELF",1,0);root->close(root);if(!rc)break;f=0;}
 bs->freepool(handles);if(!f)return 0;
 U n=sizeof(fileinfo);if(f->getinfo(f,&fi_guid,&n,fileinfo)||n<24){f->close(f);return 0;}
 U bytes=fileinfo[1];if(bytes<sizeof(EH)||bytes>sizeof(elf)){f->close(f);return 0;}
 U done=0;while(done<bytes){U got=bytes-done;if(f->read(f,&got,elf+done)||!got||got>bytes-done){f->close(f);return 0;}done+=got;}f->close(f);
#endif
 EH *h=(EH*)elf;if(*(unsigned*)elf!=0x464c457f||h->ident[4]!=2||h->ident[5]!=1||h->ident[6]!=1||h->type!=2||h->machine!=62||h->version!=1||h->ehsize!=sizeof(EH)||h->phentsize!=sizeof(PH)||h->phnum!=1||h->phoff>bytes-sizeof(PH))return 0;
 PH *p=(PH*)(elf+h->phoff);if(p->type!=1||!(p->flags&1)||p->vaddr!=p->paddr||p->paddr!=0x2000000||!p->memsz||p->memsz>0x200000||p->filesz>p->memsz||p->offset>bytes||p->filesz>bytes-p->offset||h->entry<p->vaddr||h->entry-p->vaddr>=p->filesz)return 0;
 U addr=p->paddr,pages=(p->memsz+4095)/4096; S rc=bs->allocpages(2,2,pages,&addr);if(rc){field("ELF AllocatePages status: ",rc);return 0;}
 volatile unsigned char *dst=(volatile unsigned char*)addr;for(U i=0;i<pages*4096;i++)dst[i]=0;for(U i=0;i<p->filesz;i++)dst[i]=elf[p->offset+i];
 field("ELF load address: ",addr);field("ELF entry: ",h->entry);msg("[PASS] ELF kernel loaded\r\n");return h->entry;
}
S EFIAPI efi_main(P image, ST *st){
 out=st->out; BS *bs=st->bs;
 say(L"asm-llm Extended v1.9.0 UEFI kernel handoff\r\n[1] Before COM1 initialization\r\n");
 unsigned char lsr=hal_serial_status();
 say(L"COM1 initial LSR: ");hex(lsr);say(L"\r\n");
 if(lsr==0xff){say(L"[FAIL] COM1 absent or inaccessible. Power off VM.\r\n");for(;;)idle();}
 hal_serial_init();
 /* Interactive boot and multi-GiB reads can exceed the firmware boot timer.
  * Disable only the UEFI boot-services watchdog; no runtime watchdog claim. */
 S watchdog_status=bs->watchdog(0,0,0,0);
 field("[fw] Watchdog disable status: ",watchdog_status);
 if(watchdog_status==0x8000000000000003ULL)msg("[fw] No firmware watchdog available\r\n");
 else if(watchdog_status){msg("[FAIL] Cannot disable firmware watchdog\r\n");goto stop;}

 say(L"[2] COM1 initialized\r\n");
 /* 古い受信データを有限回だけ破棄する。 */
 for(unsigned i=0;i<256;i++){lsr=hal_serial_status();if(lsr==0xff||!(lsr&1))break;(void)hal_serial_read();}
 say(L"[3] Waiting for lowercase a via COM1\r\n");
 msg("v1.9.0: send lowercase a to begin\r\n");
 for(;;){lsr=hal_serial_status();if(lsr!=0xff&&(lsr&1)){unsigned char c=hal_serial_read();if(c=='a'&&!(lsr&0x1e))break;}idle();}
 say(L"[4] Received a; loading model\r\n");
 msg("[4] Received a\r\n");
#ifdef BM19_NETBOOT
 msg("[netboot] v1.9.0 embedded boot bundle\r\n");
#ifndef BM19_REMOTE_MODEL
 netboot_connect_storage(bs);
#endif
#endif
 if(!read_config(bs)){msg("[FAIL] CONFIG discovery\r\n");goto stop;}
 unsigned ca,cb,cc,cd;hal_cpuid(0x80000000U,0,&ca,&cb,&cc,&cd);
 if(ca<0x80000008U){msg("[FAIL] Physical address width unavailable\r\n");goto stop;}
 hal_cpuid(0x80000008U,0,&ca,&cb,&cc,&cd);physical_cap=id_cpu_cap(ca&255);if(!physical_cap){msg("[FAIL] Physical address width invalid\r\n");goto stop;}
 if(!load_model(bs)){msg("[FAIL] Model load; power off VM.\r\n");goto stop;}
 U cr0,cr4;hal_control_read(&cr0,&cr4);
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
 if(info.config.network)uefi_nic_handoff(bs,image,&info.nic);
 S rc=0; unsigned ver=0; U size,key,stride;
 /* 最終マップ取得から離脱まで、他のUEFIサービスを呼ばない。 */
 for(unsigned attempt=0;attempt<8;attempt++){
  size=sizeof(buf);key=0;stride=0;
  rc=bs->map(&size,buf,&key,&stride,&ver);
  if(rc||stride<sizeof(DESC)||size>sizeof(buf)||size%stride){msg("GetMemoryMap failed\r\n");field("status: ",rc);goto stop;}
  U final_limit=0;if(!id_plan(buf,size,stride,physical_cap,&final_limit)||final_limit>info.identity_limit){msg("[FAIL] Final map exceeds identity plan\r\n");goto stop;}
  /* Reset per retry, then mark only the admitted PCI hole pages UC. */
  if(info.nic.stage==FW_NIC_MAP||info.nic.stage==FW_NIC_READY){
   info.nic.stage=FW_NIC_MAP;
   U lo=info.nic.base&~0x1fffffULL,hi=(info.nic.base+info.nic.size+0x1fffffULL)&~0x1fffffULL;
   volatile U *t=(volatile U*)tables;
   /* Undo any retry's added attributes, not the original FE window. */
   for(U a=lo;a<hi;a+=0x200000ULL)if(a<0xfe000000ULL)t[(2+a/0x40000000ULL)*512+(a/0x200000ULL)%512]&=~24ULL;
   if(fw_nic_map_range(&info.nic,buf,size,stride)){
    for(U a=lo;a<hi;a+=0x200000ULL)t[(2+a/0x40000000ULL)*512+(a/0x200000ULL)%512]|=24;
    info.nic.stage=FW_NIC_READY;
   }
   field("[fw-net] final map stage: ",info.nic.stage);
  }
  info.magic=0x4c4c4d424f4f5431ULL;info.version=9;info.size=sizeof(info);info.map_address=(U)buf;info.map_bytes=size;info.descriptor_bytes=stride;info.descriptor_version=ver;info.map_key=key;
  msg("[5] Final map acquired; calling ExitBootServices\r\n");
  rc=bs->exit_boot(image,key);
  if(!rc)goto exited;
  if(rc!=0x8000000000000002ULL)break;
 }
 msg("ExitBootServices failed\r\n");field("status: ",rc);goto stop;
 exited:
 /* ここから先はUEFIサービスを一切使用しない。独自ページテーブル・スタックへ移行する。 */
 hal_irq_disable();
 if(info.nic.stage==FW_NIC_READY||info.nic.stage==FW_NIC_MAP){
  unsigned bdf=info.nic.bdf;
  struct pci_control p={.read=hal_pci_read,.write16=hal_pci_write16,.nic={bdf>>8,(bdf>>3)&31,bdf&7,info.nic.device,info.nic.base}};
  if(!pci_handoff_identity(&p)||(hal_pci_read(0,p.nic.bus,p.nic.dev,p.nic.fn,4)&7)){
   info.nic.stage=FW_NIC_POST_EXIT;
   msg("[fw-net] changed at ExitBootServices; reject NIC\r\n");
   /* A previously claimed device must not DMA into the kernel allocator. */
   if(pci_handoff_identity(&p)&&!pci_handoff_command(&p,0,&info.nic.command_after)){
    msg("[FATAL] NIC could not be disabled after ExitBootServices\r\n");goto stop;
   }
  }
 }
 msg("[PASS] ExitBootServices\r\n");
 field("BootInfo address: ",(U)&info);
 msg("Switching CR3 and stack\r\n");
 kernel_enter(tables,stack_base+65536,&info,entry);
 stop: /* 診断終了後は意図的な HLT を避け、停止警告との混同を防ぐ。 */
 for(;;)idle();
}
