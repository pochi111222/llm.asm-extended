#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/dma_pool.h"
#include "../04-uefi-loader/net/ethernet.h"
static struct pm_state pm;
static _Alignas(4096) unsigned char mem[E1000_DMA_BYTES];
static void *access(pm_addr p){return p==0x100000?mem:0;}
int main(void){
 pm_init(&pm);assert(pm_add(&pm,0x100000,0x200000));assert(pm_add(&pm,0x100000000ULL,0x200000000ULL));pm_addr before=pm_free_bytes(&pm),p;struct net_dma d={0};
 assert(pm_alloc(&pm,1,4096,&p)&&p>=0x100000000ULL);assert(pm_release(&pm,p,1));
 assert(net_dma_acquire(&pm,access,&d)&&d.pa==0x100000);assert(!net_dma_acquire(&pm,access,&d));assert(!net_dma_release(&pm,&d,0));assert(net_dma_release(&pm,&d,1));assert(pm_free_bytes(&pm)==before);assert(!net_dma_release(&pm,&d,1));
 assert(!pm_alloc_below(&pm,257,4096,0x100000000ULL,&p));assert(pm_free_bytes(&pm)==before);
 unsigned char in[60]={0},out[60],mac[6]={2,1,2,3,4,5},peer[6]={2,6,7,8,9,10},ip[4]={192,168,1,2},pip[4]={192,168,1,3};
 for(int i=0;i<6;i++){in[i]=255;}net_copy(in+6,peer,6);net_put16(in+12,0x806);net_put16(in+14,1);net_put16(in+16,0x800);in[18]=6;in[19]=4;net_put16(in+20,1);net_copy(in+22,peer,6);net_copy(in+28,pip,4);net_copy(in+38,ip,4);
 assert(net_arp_reply(in,60,mac,ip,out,60));assert(net_equal(out,peer,6)&&net_equal(out+6,mac,6)&&net_be16(out+20)==2&&net_equal(out+38,pip,4));assert(!net_arp_reply(in,41,mac,ip,out,60));assert(!net_arp_reply(in,60,mac,ip,out,59));in[38]^=1;assert(!net_arp_reply(in,60,mac,ip,out,60));in[38]^=1;in[22]^=1;assert(!net_arp_reply(in,60,mac,ip,out,60));puts("PASS: bounded DMA ownership and ARP reply/rejection");
}
