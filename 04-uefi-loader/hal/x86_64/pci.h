#ifndef HAL_X86_PCI_H
#define HAL_X86_PCI_H
/* PCI configuration mechanism 1; BSP only, caller serializes CF8/CFC. */
static inline unsigned hal_pci_read(void *ctx,unsigned b,unsigned d,unsigned f,unsigned reg){
 (void)ctx;unsigned a=0x80000000U|(b<<16)|(d<<11)|(f<<8)|(reg&252),v;
 __asm__ volatile("outl %0,%1"::"a"(a),"Nd"((unsigned short)0xcf8):"memory");
 __asm__ volatile("inl %1,%0":"=a"(v):"Nd"((unsigned short)0xcfc):"memory");return v;
}
static inline void hal_pci_write16(void *ctx,unsigned b,unsigned d,unsigned f,unsigned reg,unsigned short v){
 (void)ctx;unsigned a=0x80000000U|(b<<16)|(d<<11)|(f<<8)|(reg&252);
 __asm__ volatile("outl %0,%1"::"a"(a),"Nd"((unsigned short)0xcf8):"memory");
 __asm__ volatile("outw %0,%1"::"a"(v),"Nd"((unsigned short)(0xcfc+(reg&2))):"memory");
}
static inline void hal_pci_write32(void *ctx,unsigned b,unsigned d,unsigned f,unsigned reg,unsigned v){
 (void)ctx;unsigned a=0x80000000U|(b<<16)|(d<<11)|(f<<8)|(reg&252);
 __asm__ volatile("outl %0,%1"::"a"(a),"Nd"((unsigned short)0xcf8):"memory");
 __asm__ volatile("outl %0,%1"::"a"(v),"Nd"((unsigned short)0xcfc):"memory");
}
#endif
