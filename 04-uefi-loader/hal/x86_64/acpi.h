#ifndef HAL_X86_ACPI_H
#define HAL_X86_ACPI_H
/* Identity-mapped ACPI discovery; caller supplies U and LIMIT. */
static unsigned acpi32(const unsigned char *p){return (unsigned)p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24;}
static U acpi64(const unsigned char *p){return acpi32(p)|((U)acpi32(p+4)<<32);}
static int span(U p,U n){return p && p<LIMIT && n<=LIMIT-p;}
static int sig(const unsigned char *p,const char *s,unsigned n){for(unsigned i=0;i<n;i++)if(p[i]!=(unsigned char)s[i])return 0;return 1;}
static int sum_ok(const unsigned char *p,U n){unsigned char s=0;for(U i=0;i<n;i++)s+=p[i];return !s;}
static unsigned char *table(U p){if(!span(p,36))return 0;unsigned char *t=(void*)p;U n=acpi32(t+4);return n>=36&&n<=1048576&&span(p,n)&&sum_ok(t,n)?t:0;}
static unsigned char *madt(U p){
 if(!span(p,20))return 0;unsigned char *r=(void*)p;if(!sig(r,"RSD PTR ",8)||!sum_ok(r,20))return 0;
 U root=acpi32(r+16);unsigned step=4;
 if(r[15]>=2&&span(p,36)){U n=acpi32(r+20);if(n>=36&&n<=4096&&span(p,n)&&sum_ok(r,n)&&acpi64(r+24)){root=acpi64(r+24);step=8;}}
 unsigned char *t=table(root);if(!t||!sig(t,step==8?"XSDT":"RSDT",4))return 0;
 U n=acpi32(t+4);for(U i=36;i+step<=n;i+=step){unsigned char *a=table(step==8?acpi64(t+i):acpi32(t+i));if(a&&sig(a,"APIC",4)&&acpi32(a+4)>=44)return a;}return 0;
}
#endif
