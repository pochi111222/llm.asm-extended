#ifndef E1000_RING_H
#define E1000_RING_H
/* Legacy descriptors, hardware little endian. DMA memory must be coherent.
 * No hardware ownership is transferred by these helpers. */
#include "nic.h"
#define E1000_RING_COUNT 32U
#define E1000_BUFFER_BYTES 2048U
struct e1000_rx { unsigned long long addr; unsigned short length,checksum; unsigned char status,errors; unsigned short special; };
struct e1000_tx { unsigned long long addr; unsigned short length; unsigned char cso,cmd,status,css; unsigned short special; };
_Static_assert(sizeof(struct e1000_rx)==16,"RX descriptor ABI");
_Static_assert(sizeof(struct e1000_tx)==16,"TX descriptor ABI");
static inline int e1000_ring_init(struct e1000_rx *rx,struct e1000_tx *tx,unsigned long long rbase,unsigned long long tbase){
 const unsigned long long bytes=E1000_RING_COUNT*E1000_BUFFER_BYTES;
 if(!rx||!tx||!rbase||!tbase||(rbase&4095)||(tbase&4095)||rbase>0x100000000ULL-bytes||tbase>0x100000000ULL-bytes|| (rbase<tbase+bytes&&tbase<rbase+bytes))return 0;
 for(unsigned i=0;i<E1000_RING_COUNT;i++){
  rx[i]=(struct e1000_rx){.addr=rbase+i*E1000_BUFFER_BYTES};
  tx[i]=(struct e1000_tx){.addr=tbase+i*E1000_BUFFER_BYTES,.status=1};
 }return 1;
}
static inline int e1000_rx_valid(const struct e1000_rx *r){return (r->status&3)==3&&!r->errors&&r->length>=14&&r->length<=NET_FRAME_MAX;}
static inline int e1000_tx_prepare(struct e1000_tx *t,unsigned len){if(!(t->status&1)||len<14||len>NET_FRAME_MAX)return 0;t->length=(unsigned short)len;t->cmd=0x0b;t->status=0;return 1;}
#endif
