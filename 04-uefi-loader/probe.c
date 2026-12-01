/* v0.5.1a: UEFI離脱試験。カーネルへの移行は次期。 */
typedef unsigned long long U;
typedef unsigned short C;
typedef void *P;
typedef U S;
#define EFIAPI __attribute__((ms_abi))
typedef struct { U sig; unsigned rev,size,crc,res; } HDR;
typedef struct OUT OUT;
struct OUT { P reset; S (EFIAPI *print)(OUT*,C*); };
typedef struct { HDR h; P vendor; unsigned revision; P cinhandle,cin,cout_handle; OUT *out; P errhandle,err,runtime; struct BS *bs; } ST;
typedef struct BS { HDR h; P raise,restore,allocpages,freepages; S (EFIAPI *map)(U*,P,U*,U*,unsigned*); P allocpool,freepool; P before_exit[19]; S (EFIAPI *exit_boot)(P,U); } BS;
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
S EFIAPI efi_main(P image, ST *st){
 out=st->out; BS *bs=st->bs;
 say(L"asm-llm Extended v0.5.1a UEFI exit probe\r\n[1] Before COM1 initialization\r\n");
 unsigned char lsr=rd(0x3fd);
 say(L"COM1 initial LSR: ");hex(lsr);say(L"\r\n");
 if(lsr==0xff){say(L"[FAIL] COM1 absent or inaccessible. Power off VM.\r\n");for(;;)idle();}
 serial_init();
 say(L"[2] COM1 initialized\r\n");
 /* 古い受信データを有限回だけ破棄する。 */
 for(unsigned i=0;i<256;i++){lsr=rd(0x3fd);if(lsr==0xff||!(lsr&1))break;(void)rd(0x3f8);}
 say(L"[3] Waiting for lowercase a via COM1\r\n");
 msg("v0.5.1a: send lowercase a to begin\r\n");
 for(;;){lsr=rd(0x3fd);if(lsr!=0xff&&(lsr&1)){unsigned char c=rd(0x3f8);if(c=='a'&&!(lsr&0x1e))break;}idle();}
 say(L"[4] Received a; acquiring final map and exiting\r\n");
 msg("[4] Received a\r\n");
 S rc=0; unsigned ver=0; U size,key,stride;
 /* 最終マップ取得から離脱まで、他のUEFIサービスを呼ばない。 */
 for(unsigned attempt=0;attempt<8;attempt++){
  size=sizeof(buf);key=0;stride=0;
  rc=bs->map(&size,buf,&key,&stride,&ver);
  if(rc||stride<sizeof(DESC)||size>sizeof(buf)||size%stride){msg("GetMemoryMap failed\r\n");field("status: ",rc);goto stop;}
  info.magic=0x4c4c4d424f4f5431ULL;info.version=1;info.size=sizeof(info);info.map_address=(U)buf;info.map_bytes=size;info.descriptor_bytes=stride;info.descriptor_version=ver;info.map_key=key;
  msg("[5] Final map acquired; calling ExitBootServices\r\n");
  rc=bs->exit_boot(image,key);
  if(!rc)goto exited;
  if(rc!=0x8000000000000002ULL)break;
 }
 msg("ExitBootServices failed\r\n");field("status: ",rc);goto stop;
 exited:
 /* ここから先はUEFIサービスを一切使用しない。現行ページテーブル・スタックを維持。 */
 __asm__ volatile("cli" ::: "memory");
 msg("[PASS] ExitBootServices\r\n");
 field("BootInfo address: ",(U)&info);field("Magic: ",info.magic);field("Version: ",info.version);field("Map address: ",info.map_address);field("Map bytes: ",info.map_bytes);field("Descriptor bytes: ",info.descriptor_bytes);field("Descriptor version: ",info.descriptor_version);
 U high=0;for(U i=0;i<info.map_bytes;i+=info.descriptor_bytes){DESC *d=(DESC*)(info.map_address+i);if(d->type!=7)continue;U end=d->phys+d->pages*4096;if(end>0x100000000ULL){U start=d->phys>0x100000000ULL?d->phys:0x100000000ULL;high+=end-start;}msg("Conventional RAM: ");hx(d->phys);msg(" - ");hx(end);msg("\r\n");}
 field("Conventional RAM above 4 GiB (bytes): ",high);msg("[PASS] BootInfo map read after exit\r\n[DONE] Power off VM.\r\n");
 stop: /* 診断終了後は意図的な HLT を避け、停止警告との混同を防ぐ。 */
 for(;;)idle();
}
