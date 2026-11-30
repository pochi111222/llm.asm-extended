/* 独立した UEFI 診断アプリ。Boot Services は終了しない。 */
typedef unsigned long long U;
typedef unsigned short C;
typedef void *P;
typedef U S;
#define EFIAPI __attribute__((ms_abi))
typedef struct { U sig; unsigned rev,size,crc,res; } HDR;
typedef struct OUT OUT;
struct OUT { P reset; S (EFIAPI *print)(OUT*,C*); };
typedef struct { HDR h; P vendor; unsigned revision; P cinhandle,cin,cout_handle; OUT *out; P errhandle,err,runtime; struct BS *bs; } ST;
typedef struct BS { HDR h; P raise,restore,allocpages,freepages; S (EFIAPI *map)(U*,P,U*,U*,unsigned*); P allocpool,freepool; } BS;
typedef struct { unsigned type,pad; U phys,virt,pages,attr; } DESC;
static unsigned char buf[262144] __attribute__((aligned(8)));
static OUT *out;
static void say(C *s){out->print(out,s);}
static void hex(U x){ C s[19]; s[0]='0';s[1]='x'; for(int i=0;i<16;i++){unsigned n=(x>>((15-i)*4))&15;s[i+2]=n<10?'0'+n:'A'+n-10;}s[18]=0;say(s);}
S EFIAPI efi_main(P image, ST *st){ (void)image; out=st->out; say(L"asm-llm Extended v0.5.0 UEFI probe\r\n"); U size=sizeof(buf),key=0,stride=0; unsigned ver=0; S rc=st->bs->map(&size,buf,&key,&stride,&ver); if(rc || stride<sizeof(DESC) || size>sizeof(buf) || size%stride){say(L"GetMemoryMap failed: ");hex(rc);say(L"\r\n");return rc?rc:1;} U high=0; for(U i=0;i<size;i+=stride){DESC *d=(DESC*)(buf+i); if(d->type!=7)continue; U end=d->phys+d->pages*4096; say(L"Conventional RAM: ");hex(d->phys);say(L" - ");hex(end);say(L"\r\n"); if(end>0x100000000ULL){U start=d->phys>0x100000000ULL?d->phys:0x100000000ULL;high+=end-start;}} say(L"Conventional RAM above 4 GiB (bytes): ");hex(high);say(L"\r\nProbe complete; Boot Services retained.\r\n"); /* 診断結果を画面に残す。VMを停止して終了する。 */ for(;;)__asm__ volatile("pause"); }
