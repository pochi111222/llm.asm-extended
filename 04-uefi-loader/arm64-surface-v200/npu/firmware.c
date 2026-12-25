#include "firmware.h"
#include "admission.h"
int bm_fw_valid(const struct bm_firmware *f){
 if(!f||!f->owned_base||(f->owned_base&4095)||f->owned_bytes!=BM_FW_BYTES||
    !bm_npu_alloc_disjoint(f->owned_base,BM_FW_BYTES/4096))return 0;
 return f->cdsp.span==33554432&&f->cdsp.metadata==5084&&f->cdsp.reloc==1&&f->cdsp.segments==14&&
        f->dtb.span==36864&&f->dtb.metadata==4044&&f->dtb.reloc==1&&f->dtb.segments==1;
}
int bm_fw_prepare(void *owned,size_t bytes,const void *cdsp,size_t cn,
                  const void *dtb,size_t dn,struct bm_firmware *out){
 if(!owned||!out||!cdsp||!dtb||bytes!=BM_FW_BYTES||cn!=3195304||dn!=40760)return 0;
 uintptr_t a=(uintptr_t)owned,o=(uintptr_t)out;
 if((a&4095)||bytes>UINTPTR_MAX-a||sizeof(*out)>UINTPTR_MAX-o||
    (o<a+bytes&&a<o+sizeof(*out))||!bm_npu_alloc_disjoint(a,bytes/4096))return 0;
 /* Prevent second source from being overwritten by first stage. */
 uintptr_t c=(uintptr_t)cdsp,d=(uintptr_t)dtb;
 if(cn>UINTPTR_MAX-c||dn>UINTPTR_MAX-d||(c<a+bytes&&a<c+cn)||(d<a+bytes&&a<d+dn)||
    (o<c+cn&&c<o+sizeof(*out))||(o<d+dn&&d<o+sizeof(*out)))return 0;
 *out=(struct bm_firmware){0};
 unsigned char *b=owned;
 struct bm_firmware f={.owned_base=a,.owned_bytes=bytes};
 if(bm_mdt_stage_info(cdsp,cn,BM_FW_CDSP_DEST,b,BM_FW_CDSP_CAP,b+BM_FW_CDSP_META_OFF,BM_FW_META_CAP,&f.cdsp)||
    bm_mdt_stage_info(dtb,dn,BM_FW_DTB_DEST,b+BM_FW_DTB_OFF,BM_FW_DTB_CAP,b+BM_FW_DTB_META_OFF,BM_FW_META_CAP,&f.dtb)||
    !bm_fw_valid(&f))return 0;
 *out=f;return 1;
}
