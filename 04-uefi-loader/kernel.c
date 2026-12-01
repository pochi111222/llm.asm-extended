/* v0.5.4: UEFI離脱試験。カーネルへの移行は次期。 */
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
/* 新しいスタック上で実行する診断カーネル。 */
void EFIAPI kernel_main(BOOTINFO *bi){
 U cr3,rsp;__asm__ volatile("mov %%cr3,%0; mov %%rsp,%1":"=r"(cr3),"=r"(rsp));
 msg("[6] Independent kernel entered\r\n");field("Kernel CR3: ",cr3);field("Kernel RSP: ",rsp);
 if(cr3!=bi->kernel_cr3||rsp<bi->stack_base||rsp>=bi->stack_base+65536||bi->magic!=0x4c4c4d424f4f5431ULL||bi->version!=3||bi->size!=sizeof(*bi)){msg("[FAIL] Kernel handoff\r\n");goto halt;}
 msg("[PASS] Independent CR3 and stack\r\n");
 if(!exception_init()){msg("[FAIL] Exception self-test\r\n");goto halt;}
 if(bi->descriptor_bytes<sizeof(DESC)||bi->map_bytes>262144||bi->map_bytes%bi->descriptor_bytes||bi->map_address>=0x400000000ULL||bi->map_bytes>0x400000000ULL-bi->map_address){msg("[FAIL] BootInfo map\r\n");goto halt;}
 U high=0;for(U i=0;i<bi->map_bytes;i+=bi->descriptor_bytes){DESC *d=(DESC*)(bi->map_address+i);if(d->type==7){U end=d->phys+d->pages*4096;if(end>0x100000000ULL)high+=end-(d->phys>0x100000000ULL?d->phys:0x100000000ULL);}}
 field("Conventional RAM above 4 GiB (bytes): ",high);msg("[PASS] Kernel BootInfo map\r\n");
 field("Kernel model address: ",bi->model_address);field("Kernel model bytes: ",bi->model_bytes);
 U hash=checksum((const unsigned char*)bi->model_address,bi->model_bytes);field("Kernel model FNV1a64: ",hash);
 if(hash!=bi->model_checksum){msg("[FAIL] Kernel model checksum\r\n");goto halt;}
 msg("[PASS] Kernel model checksum\r\n[DONE] Power off VM.\r\n");
 halt: for(;;)idle();
}
