#ifndef BM_FIRMWARE_H
#define BM_FIRMWARE_H
#include "mdt_stage.h"
#define BM_FW_CDSP_DEST UINT64_C(0x8b900000)
#define BM_FW_DTB_DEST UINT64_C(0x8d900000)
#define BM_FW_CDSP_CAP UINT64_C(0x02000000)
#define BM_FW_DTB_CAP UINT64_C(0x00080000)
#define BM_FW_META_CAP UINT64_C(0x2000)
#define BM_FW_DTB_OFF BM_FW_CDSP_CAP
#define BM_FW_CDSP_META_OFF (BM_FW_DTB_OFF+BM_FW_DTB_CAP)
#define BM_FW_DTB_META_OFF (BM_FW_CDSP_META_OFF+BM_FW_META_CAP)
#define BM_FW_BYTES (BM_FW_DTB_META_OFF+BM_FW_META_CAP)
struct bm_firmware {
 uint64_t owned_base,owned_bytes;
 struct bm_mdt_info cdsp,dtb;
};
/* Only caller-owned RAM; actual remote destination is used for MDT planning
 * but never dereferenced. The firmware blobs are authenticated by local
 * digest check at build time and ultimately by PAS, not by this function. */
int bm_fw_prepare(void *owned,size_t bytes,const void *cdsp,size_t cn,
                  const void *dtb,size_t dn,struct bm_firmware *out);
int bm_fw_valid(const struct bm_firmware *);
#endif
