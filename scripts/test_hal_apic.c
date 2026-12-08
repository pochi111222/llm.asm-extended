#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/hal/x86_64/apic.h"
int main(void){unsigned r[1024]={0};r[0x20/4]=0x12000000;assert(hal_apic_id(r)==18);r[0x30/4]=6<<16;hal_apic_irq_init(r);for(unsigned i=0;i<6;i++)assert(r[(0x320+i*16)/4]==0x10000);assert(r[0x2f0/4]==0x10000&&r[0xf0/4]==0x1ff);r[0xf0/4]=0x200;hal_apic_enable(r);assert(r[0xf0/4]==0x3ff);assert(hal_apic_ipi(r,3,0x4608));assert(r[0x310/4]==0x03000000&&r[0x300/4]==0x4608);r[0x300/4]=0x1000;assert(!hal_apic_ipi(r,4,0x4608));assert(r[0x310/4]==0x03000000);puts("PASS: APIC register mock, masks, IPI and busy timeout");}
