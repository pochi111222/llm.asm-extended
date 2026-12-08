#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/pci_nic.h"
#include "../04-uefi-loader/net/e1000_ring.h"
struct mock {unsigned id,bar,hi,cls,header;};
static unsigned rd(void *p,unsigned b,unsigned d,unsigned f,unsigned r){struct mock *m=p;if(b!=2||d!=3||f>1)return ~0U;if(!f)return r==0?0x12348086:r==12?0x800000:0;switch(r){case 0:return m->id;case 8:return m->cls;case 12:return m->header;case 16:return m->bar;case 20:return m->hi;default:return 0;}}
int main(void){struct mock m={0x100f8086,0xf0000000,0,0x02000000,0};struct pci_nic n;assert(pci_nic_scan(rd,&m,&n)&&n.bus==2&&n.dev==3&&n.fn==1&&n.bar==0xf0000000);m.bar|=1;assert(!pci_nic_scan(rd,&m,&n));m.bar=0x100004;m.hi=1;assert(pci_nic_scan(rd,&m,&n)&&n.bar==0x100100000ULL);m.hi=4;assert(!pci_nic_scan(rd,&m,&n));m.hi=0;m.cls=0x01000000;assert(!pci_nic_scan(rd,&m,&n));m.cls=0x02000000;m.id=0x12348086;assert(!pci_nic_scan(rd,&m,&n));puts("PASS: PCI multifunction, BAR32/64, invalid BAR/class/device");
 struct e1000_rx rx[32];struct e1000_tx tx[32];assert(e1000_ring_init(rx,tx,0x100000,0x200000));assert(rx[31].addr==0x10f800&&tx[31].addr==0x20f800);assert(!e1000_ring_init(rx,tx,0x100000,0x101000));assert(!e1000_ring_init(rx,tx,0xffff1000,0x200000));assert(e1000_tx_prepare(tx,1514)&&tx[0].cmd==11&&!e1000_tx_prepare(tx,14));assert(!e1000_tx_prepare(tx+1,1515));rx[0].status=3;rx[0].length=60;assert(e1000_rx_valid(rx));rx[0].errors=1;assert(!e1000_rx_valid(rx));rx[0].errors=0;rx[0].status=1;assert(!e1000_rx_valid(rx));puts("PASS: e1000 descriptor layout, DMA bounds, overlap, TX/RX validation");}
