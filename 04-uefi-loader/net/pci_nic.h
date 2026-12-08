#ifndef PCI_NIC_H
#define PCI_NIC_H
/* Read-only PCI discovery. No BAR sizing writes or bus mastering here. */
typedef unsigned (*pci_read_fn)(void *,unsigned,unsigned,unsigned,unsigned);
struct pci_nic { unsigned bus,dev,fn,device; unsigned long long bar; };
static inline int pci_nic_supported(unsigned id){return id==0x100e || id==0x100f || id==0x10d3;}
static inline int pci_nic_scan(pci_read_fn read,void *ctx,struct pci_nic *out){
 if(!read||!out)return 0;
 for(unsigned b=0;b<256;b++){
  for(unsigned d=0;d<32;d++){
   unsigned first=read(ctx,b,d,0,0); if((first&65535)==65535)continue;
   unsigned n=(read(ctx,b,d,0,12)&0x800000)?8:1;
   for(unsigned f=0;f<n;f++){
    unsigned id=read(ctx,b,d,f,0); if((id&65535)!=0x8086||!pci_nic_supported(id>>16))continue;
    if((read(ctx,b,d,f,8)>>16)!=0x0200)continue;
    if((read(ctx,b,d,f,12)&0x7f0000)!=0)continue;
    unsigned lo=read(ctx,b,d,f,16); if(lo==0xffffffffU||(lo&1)||((lo&6)!=0&&(lo&6)!=4))continue;
    unsigned long long bar=lo&~15U;
    if((lo&6)==4)bar|=(unsigned long long)read(ctx,b,d,f,20)<<32;
    if(!bar||bar>0x400000000ULL-0x20000ULL)continue;
    *out=(struct pci_nic){b,d,f,id>>16,bar};return 1;
   }
  }
 }
 return 0;
}
#endif
