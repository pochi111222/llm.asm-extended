#include <assert.h>
#include <stdio.h>
typedef unsigned long long U;
#define EFIAPI __attribute__((ms_abi))
#include "../04-uefi-loader/hal/x86_64/tables.h"
int main(void){GATE g=hal_gate(0x123456789abcdef0ULL);assert(sizeof(GATE)==16 && sizeof(DTR)==10);assert(g.lo==0xdef0 && g.mid==0x9abc && g.hi==0x12345678 && g.sel==8 && g.attr==0x8e && !g.ist && !g.zero);puts("PASS: x86 descriptor layout and gate encoding");}
