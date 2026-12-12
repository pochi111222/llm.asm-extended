#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/nic_handoff.h"
#include "../04-uefi-loader/net/lifecycle.h"
struct mock {
 unsigned id,cmd,bar,bar_original,mask,r[0x6000/4];
 unsigned writes,mmio_writes,stall_calls,bar_writes,master_enabled;
 int stuck,fail_command,bad_read,bad_write,fail_restore,reset_engines;
};
static unsigned pr(void *v,unsigned b,unsigned d,unsigned f,unsigned r){
 (void)b;(void)d;(void)f;struct mock *m=v;
 switch(r){case 0:return m->id;case 4:return m->cmd|0xf9000000U;case 8:return 0x02000000;case 12:return 0;case 16:return m->bar==~0U?m->mask:m->bar;default:return 0;}
}
static void pw(void *v,unsigned b,unsigned d,unsigned f,unsigned r,unsigned short value){
 (void)b;(void)d;(void)f;struct mock *m=v;assert(r==4);m->writes++;
 if(value&4){assert(m->r[0x2808/4]==512&&m->r[0x3808/4]==512&&m->r[0x2800/4]&&m->r[0x3800/4]);m->master_enabled++;}
 if(!m->fail_command)m->cmd=value;
}
static void pb(void *v,unsigned b,unsigned d,unsigned f,unsigned r,unsigned value){
 (void)b;(void)d;(void)f;struct mock *m=v;assert(r==16&&!(m->cmd&7));m->bar_writes++;
 if(!m->fail_restore||value==~0U)m->bar=value;
}
static int rd(void *v,unsigned r,unsigned *out){struct mock *m=v;assert((m->cmd&7)==2);if(m->bad_read)return 0;*out=m->r[r/4];return 1;}
static int wr(void *v,unsigned r,unsigned x){struct mock *m=v;assert((m->cmd&7)==2);m->mmio_writes++;if(m->bad_write)return 0;m->r[r/4]=x;return 1;}
static int stall(void *v,unsigned us){struct mock *m=v;assert((m->cmd&7)==2);assert(us==100||us==10000);m->stall_calls++;if(!m->stuck){m->r[0]&=~(1U<<26);if(m->reset_engines)m->r[0x100/4]=2;}return 1;}
static struct mock fresh(void){struct mock m={0};m.id=0x100e8086;m.cmd=0x107;m.bar=m.bar_original=0xfd5c0000;m.mask=0xfffe0000;m.r[8/4]=2;return m;}
static struct pci_control control(struct mock *m){return (struct pci_control){m,pr,pw,{0,3,0,0x100e,m->bar_original}};}
static int prepare(struct mock *m,struct fw_nic_handoff *h){struct pci_control p=control(m);return fw_nic_prepare(&p,pb,(struct fw_nic_io){m,rd,wr,stall},h);}
struct desc {unsigned type,pad;unsigned long long phys,virt,pages,attr;};
static void handoff(void){
 struct mock m=fresh();struct fw_nic_handoff h={0};assert(prepare(&m,&h));
 assert(h.stage==FW_NIC_MAP&&h.command_before==0x107&&h.command_after==0x100&&h.base==0xfd5c0000&&h.size==0x20000&&h.bdf==24&&m.bar_writes==2&&!m.master_enabled);
 struct desc d[]={{7,0,0xc0000000,0,1,0},{11,0,0xfd400000,0,512,0}};
 assert(fw_nic_map_range(&h,d,sizeof d,sizeof d[0]));h.stage=FW_NIC_READY;struct pci_control p=control(&m);assert(fw_nic_verify(&p,&h));
 m.cmd|=4;assert(!fw_nic_verify(&p,&h));m.cmd&=~4U;m.bar+=0x20000;assert(!fw_nic_verify(&p,&h));m.bar-=0x20000;h.bdf++;assert(!fw_nic_verify(&p,&h));h.bdf--;m.id=~0U;assert(!fw_nic_verify(&p,&h));
 d[1].type=7;assert(!fw_nic_map_range(&h,d,sizeof d,sizeof d[0]));d[1].type=4;assert(!fw_nic_map_range(&h,d,sizeof d,sizeof d[0]));d[1].type=0;assert(fw_nic_map_range(&h,d,sizeof d,sizeof d[0]));
 d[1].type=7;d[1].phys=0xfd400000;d[1].pages=1;assert(!fw_nic_map_range(&h,d,sizeof d,sizeof d[0])); /* rounded page, outside actual BAR */
 assert(!fw_nic_map_range(&h,d,sizeof d-1,sizeof d[0]));d[1].pages=~0ULL;assert(!fw_nic_map_range(&h,d,sizeof d,sizeof d[0]));
 assert(!fw_nic_window(0x7ffe0000,0x20000)&&!fw_nic_window(0xfffe0000,0x40000)&&!fw_nic_window(0xfd5d0000,0x20000));
 /* Q35 BAR: same claim/reset rules, reject RAM even outside actual BAR. */
 struct mock q=fresh();q.bar=q.bar_original=0x81080000;
 struct fw_nic_handoff qh={0};assert(prepare(&q,&qh));
 assert(qh.stage==FW_NIC_MAP&&qh.base==0x81080000&&qh.size==0x20000&&!q.master_enabled);
 struct desc qd[]={{7,0,0x80000000,0,512,0},{11,0,0x81000000,0,512,0}};
 assert(fw_nic_map_range(&qh,qd,sizeof qd,sizeof qd[0]));
 qh.stage=FW_NIC_READY;struct pci_control qp=control(&q);assert(fw_nic_verify(&qp,&qh));
 qd[1].type=7;qd[1].pages=1;assert(!fw_nic_map_range(&qh,qd,sizeof qd,sizeof qd[0]));
 qd[1].type=4;assert(!fw_nic_map_range(&qh,qd,sizeof qd,sizeof qd[0]));
 qd[1].type=0;assert(fw_nic_map_range(&qh,qd,sizeof qd,sizeof qd[0]));
 assert(fw_nic_disconnect_allows_claim(0)&&fw_nic_disconnect_allows_claim(0x800000000000000eULL));
 assert(!fw_nic_disconnect_allows_claim(0x800000000000000fULL)&&!fw_nic_disconnect_allows_claim(0x8000000000000007ULL)&&!fw_nic_disconnect_allows_claim(1));
 puts("PASS: Q35 BAR candidate, rounded RAM rejection, disconnect claim policy");
 puts("PASS: active PCI command 0x107, reset with master disabled, BAR sizing, rounded-map RAM exclusion, post-exit identity/command recheck");
 for(unsigned fail=0;fail<7;fail++){
  m=fresh();h=(struct fw_nic_handoff){0};
  switch(fail){case 0:m.fail_command=1;break;case 1:m.stuck=1;break;case 2:m.bad_read=1;break;case 3:m.bad_write=1;break;case 4:m.fail_restore=1;break;case 5:m.reset_engines=1;break;case 6:m.r[8/4]=~0U;break;}
  assert(!prepare(&m,&h)&&h.stage!=FW_NIC_READY&&!m.master_enabled);
  if(!m.fail_command)assert(!(m.cmd&7));else assert(!m.mmio_writes&&!m.bar_writes);
  if(fail!=4)assert(!m.bar_writes);
 }
 puts("PASS: command write failure, reset timeout, MMIO read/write failure, BAR restore failure, engines still enabled, removed device all fail closed");
}
static struct pm_state pm;
static _Alignas(4096) unsigned char dma[E1000_DMA_BYTES];
static void *access(pm_addr p){return p==0x100000?dma:0;}
static unsigned mr(void *v,unsigned r){unsigned x=0;assert(rd(v,r,&x));return x;}
static void mw(void *v,unsigned r,unsigned x){assert(wr(v,r,x));}
static void md(void *v,unsigned us){assert(stall(v,us));}
static void lifecycle(void){struct mock m=fresh();m.cmd=0x100;m.r[0x5400/4]=2;m.r[0x5404/4]=0x80000100;
 struct pci_control p=control(&m);struct net_lifecycle l={0};pm_init(&pm);assert(pm_add(&pm,0x100000,0x200000));
 assert(net_lifecycle_start(&l,&p,&pm,access,(struct e1000_io){&m,mr,mw,md},1));
 assert(m.master_enabled==1&&(m.cmd&7)==6&&l.active&&l.dma.pa==0x100000);
 puts("PASS: kernel programs both DMA rings before the first bus-master enable");}
int main(void){handoff();lifecycle();return 0;}
