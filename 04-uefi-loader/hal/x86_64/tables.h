#ifndef HAL_X86_TABLES_H
#define HAL_X86_TABLES_H
typedef struct __attribute__((packed)) { unsigned short limit; U base; } DTR;
typedef struct __attribute__((packed)) { unsigned short lo,sel; unsigned char ist,attr; unsigned short mid; unsigned hi,zero; } GATE;
static U gdt[3]={0,0x00af9a000000ffffULL,0x00cf92000000ffffULL};
static GATE idt[256] __attribute__((aligned(16)));
extern U exception_vectors[256];
extern void EFIAPI install_tables(DTR*,DTR*);
static inline GATE hal_gate(U a){return (GATE){(unsigned short)a,8,0,0x8e,(unsigned short)(a>>16),(unsigned)(a>>32),0};}
static inline void hal_tables_install(void){DTR gd={sizeof(gdt)-1,(U)gdt},id={sizeof(idt)-1,(U)idt};install_tables(&gd,&id);}
static inline void hal_tables_read(DTR *gd,DTR *id,unsigned short *cs,unsigned short *ds,unsigned short *ss){__asm__ volatile("sgdt %0; sidt %1; mov %%cs,%2; mov %%ds,%3; mov %%ss,%4":"=m"(*gd),"=m"(*id),"=r"(*cs),"=r"(*ds),"=r"(*ss));}
#endif
