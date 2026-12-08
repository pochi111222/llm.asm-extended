#ifndef HAL_X86_PLATFORM_H
#define HAL_X86_PLATFORM_H
/* Existing COM1, CPUID, TSC/PIT algorithms; no behavioral changes. */
static inline void hal_io_write8(unsigned short p,unsigned char v){__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p));}
static inline unsigned char hal_io_read8(unsigned short p){unsigned char v;__asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p));return v;}
static inline void hal_serial_init(void){hal_io_write8(0x3f9,0);hal_io_write8(0x3fb,0x80);hal_io_write8(0x3f8,1);hal_io_write8(0x3f9,0);hal_io_write8(0x3fb,3);hal_io_write8(0x3fa,0xc7);hal_io_write8(0x3fc,0x0b);}
static inline void hal_idle(void){__asm__ volatile("pause");}
static inline void hal_serial_put(char c){for(unsigned i=0;i<1000000;i++)if(hal_io_read8(0x3fd)&0x20){hal_io_write8(0x3f8,c);return;}}
static inline void hal_cpuid(unsigned leaf,unsigned sub,unsigned *a,unsigned *b,unsigned *c,unsigned *d){__asm__ volatile("cpuid":"=a"(*a),"=b"(*b),"=c"(*c),"=d"(*d):"a"(leaf),"c"(sub));}
static inline unsigned long long hal_ticks(void){unsigned a,d;__asm__ volatile("lfence; rdtsc":"=a"(a),"=d"(d)::"memory");return ((unsigned long long)d<<32)|a;}
static inline unsigned long long hal_timer_hz(void){
 unsigned a,b,c,d;hal_cpuid(0,0,&a,&b,&c,&d);unsigned max=a;
 if(max>=0x15){hal_cpuid(0x15,0,&a,&b,&c,&d);if(a&&b&&c){unsigned long long hz=(unsigned long long)c*b/a;if(hz>=100000000&&hz<=10000000000ULL)return hz;}}
 unsigned char old=hal_io_read8(0x61);hal_io_write8(0x61,old&0xfc);hal_io_write8(0x43,0xb0);hal_io_write8(0x42,23864&255);hal_io_write8(0x42,23864>>8);
 unsigned long long start=hal_ticks();hal_io_write8(0x61,(old&0xfc)|1);int low=0,done=0;
 for(unsigned i=0;i<10000000;i++){unsigned char v=hal_io_read8(0x61);if(!(v&32))low=1;else if(low){done=1;break;}}
 unsigned long long delta=hal_ticks()-start;hal_io_write8(0x61,old);if(!done||delta<2000000||delta>200000000)return 0;return delta*1193182/23864;
}
static inline unsigned char hal_serial_status(void){return hal_io_read8(0x3fd);}
static inline unsigned char hal_serial_read(void){return hal_io_read8(0x3f8);}
#endif
