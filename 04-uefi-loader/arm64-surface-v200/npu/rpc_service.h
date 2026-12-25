#ifndef BM_RPC_SERVICE_H
#define BM_RPC_SERVICE_H
#include "htp_compute.h"
#include "dma_pool.h"
#define BM_REVERSE_FIRST (64u*1024u)
#define BM_REVERSE_IN (256u*1024u)
#define BM_REVERSE_OUT (2u*1024u*1024u+4096u)
#define BM_HTP_DSP_SIZE 2042536u
#define BM_UNSIGNED_SHELL_SIZE 1283364u
/* Same client/PD for every call. DMA provider returns a fresh exact-sized
 * slice; it must reject reuse while the slot is active. */
struct bm_service_io {
 void *ctx;
 int (*dma)(void *,enum bm_pool_slice,uint64_t,struct bm_rpc_dma *);
 int (*admit)(void *,const void *,size_t); /* exactly the pinned shell & HTP image */
 int (*log)(void *,uint32_t phase,uint32_t handle,uint32_t scalar,int status,uint64_t detail);
};
#define BM_REVERSE_MAPS 16u
struct bm_reverse_map {uint64_t remote,requested,bytes;unsigned live;};
struct bm_reverse {
 unsigned started,failed,opened_std,opened_mem,files[8],eof[8];
 char last_path[33],last_print[33];
 uint32_t position[8],client,thread,previous,result,reply_len;
 uint32_t input_header[4],output_header[4];
 struct bm_rpc_dma dma,data,growth;
 struct bm_reverse_map maps[BM_REVERSE_MAPS];
 uint64_t growth_used,mem_vin,mem_len,mem_va;
 uint32_t mem_heap,mem_local_flags,mem_flags,mem_pending,mem_calls,mem_success;
 int32_t mem_transport,mem_remote;
 uint32_t mapped_replies,mapped_bytes,last_read_offset,last_read_bytes;
 struct bm_rpc_packet packet;
 struct bm_rpc_arg arg[4];
 const struct bm_service_io *io;
 const unsigned char *module;
 size_t module_bytes;
 unsigned char input[BM_REVERSE_IN],reply[BM_REVERSE_OUT];
};
/* A bounded, read-only virtual file service, no filesystem access. Returns
 * Qualcomm application error in result; BM_* for malformed local protocol. */
int bm_reverse_dispatch(struct bm_reverse *,uint32_t,uint32_t,size_t);
/* Fetch remaining input through listener method 7 on reserved slot 1. */
/* Only the admitted PD may request local, preallocated ADD_PAGES.
 * Nested request uses slot 1 while the original call stays pinned. */
int bm_reverse_mem_service(struct bm_reverse *,struct bm_link *,const struct bm_link_io *);
int bm_reverse_fetch(struct bm_reverse *,struct bm_link *,const struct bm_link_io *,uint32_t);
int bm_reverse_start(struct bm_reverse *,const struct bm_service_io *,struct bm_link *,
 const struct bm_link_io *,uint32_t,uint32_t,const void *,size_t);
struct bm_service_session {
 struct bm_rpc_process pd;
 struct bm_reverse reverse;
 struct bm_htp_binding binding;
 struct bm_htp_session htp;
 unsigned attempted,failed,completed;
 uint32_t dlerror;
 int open_transport,open_remote;
 char error[255];
};
int bm_service_run(struct bm_service_session *,const struct bm_service_io *,
 struct bm_link *,const struct bm_link_io *,const void *shell,size_t,
 const void *module,size_t,uint32_t client,uint32_t thread,uint32_t fd,
 const struct bm_htp_hooks *);
#endif
