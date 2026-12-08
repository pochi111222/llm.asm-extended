#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uintptr_t U;
static unsigned char mem[8192];
#define LIMIT ((U)(mem+sizeof mem))
#include "../04-uefi-loader/hal/x86_64/acpi.h"
static void w32(unsigned char*p,uint32_t v){for(int i=0;i<4;i++)p[i]=v>>(8*i);}
static void w64(unsigned char*p,uint64_t v){for(int i=0;i<8;i++)p[i]=v>>(8*i);}
static void checksum(unsigned char*p,unsigned n,unsigned off){p[off]=0;for(unsigned i=0;i<n;i++)if(i!=off)p[off]-=p[i];}
static void header(unsigned char*p,const char*s,unsigned n){memcpy(p,s,4);w32(p+4,n);}
static unsigned char *r=mem+64,*x=mem+256,*a=mem+512,*s=mem+1024;
static void fixture(void){memset(mem,0,sizeof mem);memcpy(r,"RSD PTR ",8);r[15]=2;w32(r+16,(U)s);w32(r+20,36);w64(r+24,(U)x);checksum(r,20,8);checksum(r,36,32);header(x,"XSDT",44);w64(x+36,(U)a);checksum(x,44,9);header(s,"RSDT",40);w32(s+36,(U)a);checksum(s,40,9);header(a,"APIC",44);checksum(a,44,9);}
int main(void){assert((U)mem<=UINT32_MAX);fixture();assert(madt((U)r)==a);r[32]^=1;assert(madt((U)r)==a);fixture();r[15]=0;checksum(r,20,8);assert(madt((U)r)==a);fixture();r[8]^=1;assert(!madt((U)r));fixture();x[9]^=1;assert(!madt((U)r));fixture();a[9]^=1;assert(!madt((U)r));fixture();header(a,"APIC",40);checksum(a,40,9);assert(!madt((U)r));fixture();w32(x+4,1048577);assert(!madt((U)r));fixture();w64(x+36,LIMIT-10);checksum(x,44,9);assert(!madt((U)r));assert(!madt(0));assert(!madt(LIMIT-10));puts("PASS: ACPI XSDT/RSDT, checksum, bounds, MADT length (11 cases)");}
