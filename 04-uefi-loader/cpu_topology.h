#ifndef CPU_TOPOLOGY_H
#define CPU_TOPOLOGY_H
#include "cpu_limits.h"
struct cpu_topology { unsigned detected, unsupported, count, targets[CPU_LIMIT-1]; };
static inline unsigned topo_u32(const unsigned char *p){return (unsigned)p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24;}
/* Caller validates ACPI checksum and table mapping. Enabled xAPIC unicast IDs only (255 is broadcast);
 * deduplicate legacy/x2APIC records. Disabled and online-capable-only excluded. */
static inline int cpu_topology_parse(const unsigned char *m,unsigned long long n,unsigned bsp,struct cpu_topology *out){
 if(!m||!out||n<44||n>1048576||bsp>=255||topo_u32(m+4)!=n)return 0;
 struct cpu_topology t={0};unsigned char seen[256]={0};
 for(unsigned long long i=44;i<n;){
  if(n-i<2||m[i+1]<2||m[i+1]>n-i)return 0;
  unsigned len=m[i+1],id=0,flags=0;
  if(m[i]==0){if(len<8)return 0;id=m[i+3];flags=topo_u32(m+i+4);}
  if(m[i]==9){if(len<16)return 0;id=topo_u32(m+i+4);flags=topo_u32(m+i+8);}
  if(flags&1){if(id>=255)t.unsupported++;else if(!seen[id]){seen[id]=1;t.detected++;if(id!=bsp&&t.count<CPU_LIMIT-1)t.targets[t.count++]=id;}}
  i+=len;
 }
 if(!seen[bsp])return 0;
 *out=t;return 1;
}
/* 0 not a cores command, -1 invalid, 1 valid; no partial updates. */
static inline int cpu_command(const char *s,unsigned current,unsigned online,unsigned *out){
 const char *p="/cores";while(*p&&*s==*p){p++;s++;}if(*p||(*s&&*s!=' '))return 0;
 if(!*s){*out=current;return 1;}while(*s==' ')s++;
 unsigned n=0;if(!*s)return -1;
 while(*s>='0'&&*s<='9'){if(n>CPU_LIMIT)return -1;n=n*10+(unsigned)(*s++-'0');}
 if(*s||!n||n>CPU_LIMIT||n>online)return -1;
 *out=n;return 1;
}
/* Overflow-free contiguous partition, identical floor(total*i/cores) policy. */
static inline unsigned long long cpu_range(unsigned long long total,unsigned i,unsigned cores){return (total/cores)*i+((total%cores)*i)/cores;}
#endif
