#ifndef BM_HTP_COMPUTE_H
#define BM_HTP_COMPUTE_H
#include "rpc_process.h"
#define BM_HTP_POOL_BYTES (64u*1024u*1024u)
#define BM_HTP_BATCH_OFF 0x1000u
#define BM_HTP_WEIGHT_OFF 0x10000u
#define BM_HTP_ACT_OFF 0x50000u
#define BM_HTP_DST_OFF 0x70000u
#define BM_HTP_TILE_BASE 0x100000u
#define BM_HTP_FLAT_BASE 0x200000u
#define BM_HTP_K 512u
#define BM_HTP_M 256u
#define BM_HTP_BATCH_BYTES 720u
/* Exact STEP589 dsp-ctx.h ABI (IDL 0.0.2). No native pointer on wire. */
struct bm_htp_tensor {
 int32_t type,ne[4],nb[4],op_params[16];
 uint32_t flags,data_offset,data_len;
};
struct bm_htp_op {
 int32_t opcode,params[16],kernel_params[32],src_idx[10],dst_idx[4],htp_opcode;
};
struct bm_htp_header {uint32_t n_ops,n_tensors,ops_offset,tensors_offset,total_size,reserved;};
/* Exact absolute bound 2^-10; max_error_q20 is a conservative ceil
 * in 2^-20 units, UINT32_MAX means nonfinite or outside diagnostic range. */
#define BM_HTP_TOL_Q20 1024u
struct bm_htp_score {
 uint32_t checked,bad,first_bad,expected,observed;
 uint32_t nonexact,nonfinite,guard_bad,max_error_q20;
};
int bm_htp_prepare(void *pool,size_t bytes,unsigned n,unsigned variant);
int bm_htp_verify(const void *pool,size_t bytes,unsigned n,unsigned variant,struct bm_htp_score *);
/* These are wire IDs extracted from the actual generated host stubs, not IDL
 * declaration indices. Handle comes from the authenticated module resolver.
 * Existing 64 MiB service slice must be mapped in the SAME PD. */
struct bm_htp_binding {uint32_t handle,fd,setclocks,register_pool,execute;};
enum bm_htp_stage {BM_HTP_MAP=1,BM_HTP_CLOCKS,BM_HTP_REGISTER,BM_HTP_CACHE_MODE,
 BM_HTP_WARMUP,BM_HTP_MATVEC,BM_HTP_MATMUL,BM_HTP_MATMUL_FLAT};
struct bm_htp_event {uint32_t stage,begin;int32_t status,remote;uint64_t detail;struct bm_htp_score score;};
struct bm_htp_hooks {
 void *ctx;
 /* Must prove service hash/handle, stub method IDs, FD lifetime and PD identity.
  * No default provider; returns 1 only from live trusted resolver. */
 int (*binding_valid)(void *,const struct bm_rpc_process *,const struct bm_htp_binding *);
 int (*log)(void *,const struct bm_htp_event *);
};
struct bm_htp_session {unsigned started,completed,quarantined;uint64_t remote_va;uint32_t threads;};
int bm_htp_run(struct bm_htp_session *,struct bm_rpc_process *,
 struct bm_link *,const struct bm_link_io *,const struct bm_rpc_dma *packet,
 const struct bm_rpc_dma *pool,const struct bm_htp_binding *,
 const struct bm_htp_hooks *,uint32_t thread);
int bm_htp_model_tile(struct bm_htp_session *,struct bm_rpc_process *,struct bm_link *,
 const struct bm_link_io *,const struct bm_rpc_dma *,const struct bm_rpc_dma *,
 const struct bm_htp_binding *,const struct bm_htp_hooks *,uint32_t,
 const uint16_t *,const uint32_t *,uint32_t *);
#endif
