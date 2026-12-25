#include "publish.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint64_t tables[AK_MMU_PAGES*512] __attribute__((aligned(4096)));
static struct handoff h;
static struct bm_cdsp s;
static uint32_t gates;
static struct bm_publish_ctx c;
#define MAIR UINT64_C(0x4400ff)
static void setup(int destinations){
 memset(&h,0,sizeof h);memset(&s,0,sizeof s);memset(&c,0,sizeof c);
 h.magic=BM_MAGIC;h.oldroot=0x40000000;
 h.firmware=(struct bm_firmware){.owned_base=0xcb379000,.owned_bytes=BM_FW_BYTES,
 .cdsp={33554432,5084,1,14},.dtb={36864,4044,1,1}};
 assert(ak_mmu_init(&h.mmu,(uintptr_t)tables,AK_MMU_PAGES,24,MAIR));
 assert(ak_map(&h.mmu,h.firmware.owned_base,BM_FW_BYTES,AK_READ));
 if(destinations){
  h.mmu.device=2;h.mmu.device_sh=2;
  assert(ak_map(&h.mmu,BM_FW_CDSP_DEST,BM_FW_CDSP_CAP,AK_READ|(destinations==1?AK_WRITE:0)|AK_DEVICE));
  assert(ak_map(&h.mmu,BM_FW_DTB_DEST,BM_FW_DTB_CAP,AK_READ|(destinations==1?AK_WRITE:0)|AK_DEVICE));
 }
 s.fw=&h.firmware;s.boot.next=BM_BOOT_DTB_STAGE;
 gates=BM_G_ALL;c.h=&h;c.state=&s;c.gates=&gates;
}
static int dtb(unsigned *bit){return bm_publish_plan(&c,h.firmware.owned_base+BM_FW_DTB_OFF,BM_FW_DTB_DEST,h.firmware.dtb.span,h.mmu.base,MAIR,bit);}
static int cdsp(unsigned *bit){return bm_publish_plan(&c,h.firmware.owned_base,BM_FW_CDSP_DEST,h.firmware.cdsp.span,h.mmu.base,MAIR,bit);}
int main(void){
 unsigned bit=0;
 setup(1);gates&=~BM_G_RESERVED;assert(dtb(&bit)==BM_DENIED);
 gates=BM_G_ALL;s.boot.next=BM_BOOT_DTB_INIT;assert(dtb(&bit)==BM_DENIED);
 s.boot.next=BM_BOOT_DTB_STAGE;assert(dtb(&bit)==BM_OK&&bit==1);
 assert(bm_publish_plan(&c,h.firmware.owned_base+BM_FW_DTB_OFF,BM_FW_DTB_DEST,4096,h.mmu.base,MAIR,&bit)==BM_DENIED);
 c.attempted=1;assert(dtb(&bit)==BM_DENIED);
 s.boot.next=BM_BOOT_IMAGE_STAGE;assert(cdsp(&bit)==BM_OK&&bit==2);
 c.attempted=0;assert(cdsp(&bit)==BM_DENIED);
 c.attempted=1;c.failed=1;assert(cdsp(&bit)==BM_DENIED);
 puts("PASS phase, full gate, exact spans, ordering, duplicate/quarantine rejection");
 setup(0);assert(dtb(&bit)==BM_DENIED);
 setup(2);assert(dtb(&bit)==BM_DENIED);
 setup(1);assert(bm_publish_plan(&c,h.firmware.owned_base+BM_FW_DTB_OFF,BM_FW_DTB_DEST,h.firmware.dtb.span,h.mmu.base+4096,MAIR,&bit)==BM_DENIED);
 assert(bm_publish_plan(&c,h.firmware.owned_base+BM_FW_DTB_OFF,BM_FW_DTB_DEST,h.firmware.dtb.span,h.mmu.base,UINT64_C(0xff00ff),&bit)==BM_DENIED);
 puts("PASS unmapped/read-only target, wrong root and wrong memory type denied");
 puts("PHYSICAL_COPY=NOT_RUN; PAS=NOT_RUN; OWNERSHIP=UNPROVEN");
}
