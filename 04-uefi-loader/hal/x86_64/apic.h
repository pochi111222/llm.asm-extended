#ifndef HAL_X86_APIC_H
#define HAL_X86_APIC_H
#include "platform.h"
static inline int hal_apic_wait(volatile unsigned *p){for(unsigned i=0;i<10000000;i++){if(!(p[0x300/4]&0x1000))return 1;hal_idle();}return 0;}
static inline int hal_apic_ipi(volatile unsigned *p,unsigned id,unsigned cmd){if(!hal_apic_wait(p))return 0;p[0x310/4]=id<<24;p[0x300/4]=cmd;return hal_apic_wait(p);}
static inline unsigned hal_apic_id(volatile unsigned *p){return p[0x20/4]>>24;}
static inline void hal_apic_enable(volatile unsigned *p){p[0xf0/4]|=0x1ff;}
static inline void hal_apic_irq_init(volatile unsigned *p){unsigned max=(p[0x30/4]>>16)&255;for(unsigned i=0;i<6&&i<=max;i++)p[(0x320+i*16)/4]|=0x10000;if(max>=6)p[0x2f0/4]|=0x10000;p[0x80/4]=0;p[0xf0/4]=0x1ff;}
#endif
