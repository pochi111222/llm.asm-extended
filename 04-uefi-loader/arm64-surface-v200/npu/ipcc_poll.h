#ifndef BM_IPCC_POLL_H
#define BM_IPCC_POLL_H
#include "control.h"
#define BM_IPCC_BASE UINT64_C(0x00408000)
#define BM_IPCC_AOP_QMP 0u
#define BM_IPCC_READY 0x60002u
#define BM_IPCC_GLINK 0x60000u
#define BM_IPCC_CONFIG (BM_IPCC_BASE+8)
#define BM_IPCC_CLEAR_ON_READ 1u
struct bm_ipcc_poll {unsigned attempted,enabled,failed,configured;uint32_t events,last_id,foreign_id,foreign_samples,qmp_acks,qmp_last_after;};
/* Native APSS takeover only: normalize observed CONFIG=0/1 before any
 * RECV_ID access. No reset, no pending event consumption. */
int bm_ipcc_native_configure(struct bm_ipcc_poll *,const struct bm_io *,int owned);
/* Only called by established platform owner. No global reset / config changes.
 * Ready and GLINK are the two admitted CDSP receive signals. */
int bm_ipcc_prepare(struct bm_ipcc_poll *,const struct bm_io *,int owned);
int bm_ipcc_poll_one(struct bm_ipcc_poll *,const struct bm_io *,int owned,uint32_t *id);
/* Native after reset only: notifications are hints. Foreign head is
 * preserved; progress must be proven by independent shared-memory state. */
int bm_ipcc_poll_progress(struct bm_ipcc_poll *,const struct bm_io *,int owned,uint32_t *id);
/* Explicit completed local QMP transaction only; no generic ID 0 clear. */
int bm_ipcc_finish_qmp(struct bm_ipcc_poll *,const struct bm_io *,int owned,const struct bm_qmp *);
#endif
