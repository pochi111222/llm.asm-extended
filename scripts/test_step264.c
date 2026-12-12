#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include "../04-uefi-loader/cpu_topology.h"
#include "../04-uefi-loader/boot_config.h"
static void put32(unsigned char *p,unsigned n){for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(n>>(i*8));}
static unsigned add(unsigned char *m,unsigned off,unsigned id,unsigned flags,int extended){unsigned len=extended?16:8;memset(m+off,0,len);m[off]=extended?9:0;m[off+1]=len;if(extended){put32(m+off+4,id);put32(m+off+8,flags);}else{m[off+3]=(unsigned char)id;put32(m+off+4,flags);}return off+len;}
int main(void){
 unsigned char m[8192]={0}; struct cpu_topology t;
 const unsigned counts[]={1,2,4,8,12,16,32,64,255};
 for(unsigned k=0;k<sizeof counts/sizeof *counts;k++){
  unsigned n=counts[k],off=44,bsp=250;
  for(unsigned i=0;i<n;i++)off=add(m,off,(bsp+i)%255,1,i%2);
  off=add(m,off,bsp,1,1);off=add(m,off,300,1,1);off=add(m,off,255,1,0);off=add(m,off,123,0,0);off=add(m,off,124,2,0);put32(m+4,off);
  assert(cpu_topology_parse(m,off,bsp,&t));assert(t.detected==n&&t.unsupported==2&&t.count==(n>CPU_LIMIT?CPU_LIMIT:n)-1);
  for(unsigned i=0;i<t.count;i++)assert(t.targets[i]==(bsp+i+1)%255);
  printf("PASS: %u CPUs detected, %u admitted by policy (BSP included)\n",n,t.count+1);
 }
 unsigned n=add(m,44,7,1,0);put32(m+4,n);assert(!cpu_topology_parse(m,n,8,&t));assert(cpu_topology_parse(m,n,7,&t));m[45]=0;assert(!cpu_topology_parse(m,n,7,&t));m[45]=7;assert(!cpu_topology_parse(m,n,7,&t));m[45]=9;assert(!cpu_topology_parse(m,n,7,&t));assert(!cpu_topology_parse(m,43,7,&t));
 puts("PASS: duplicate IDs, disabled CPUs, unsupported IDs, missing BSP and malformed MADT");
 for(unsigned c=1;c<=CPU_LIMIT;c++){char text[64],cmd[32];BootConfig conf=config_defaults();snprintf(text,sizeof text,"[Runtime]\nCores=%u\n",c);assert(config_parse(text,&conf)&&conf.cores==c);snprintf(cmd,sizeof cmd,"/cores %u",c);unsigned out=0;assert(cpu_command(cmd,1,CPU_LIMIT,&out)==1&&out==c);if(c>1)assert(cpu_command(cmd,1,c-1,&out)==-1);}
 unsigned out=99;const char *bad[]={"/cores 0","/cores 33","/cores -1","/cores 9999999999999999999999","/cores 12junk","/cores ","/cores 2 3"};for(unsigned i=0;i<sizeof bad/sizeof *bad;i++)assert(cpu_command(bad[i],1,32,&out)==-1&&out==99);
 assert(cpu_command("/cores",12,12,&out)==1&&out==12);assert(!cpu_command("/coresxyz",1,32,&out));
 BootConfig conf=config_defaults();char b[]="[Runtime]\nCores=33\n";assert(!config_parse(b,&conf)&&conf.cores==1);
 puts("PASS: CONFIG and /cores 1..32, invalid/out-of-range rejection and unchanged state");
 for(unsigned c=1;c<=CPU_LIMIT;c++)for(unsigned long long total=c;total<1024;total++){
  unsigned long long prev=0;for(unsigned i=1;i<=c;i++){unsigned long long v=cpu_range(total,i,c);assert(v==total*i/c&&v>prev);prev=v;}assert(prev==total);
 }
 for(unsigned c=1;c<=CPU_LIMIT;c++){assert(cpu_range(ULLONG_MAX,c,c)==ULLONG_MAX);assert(cpu_range(ULLONG_MAX,0,c)==0);}
 puts("PASS: contiguous disjoint work partitions 1..32 workers, including 64-bit boundary");
 return 0;
}
