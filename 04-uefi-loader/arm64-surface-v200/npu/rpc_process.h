#ifndef BM_RPC_PROCESS_H
#define BM_RPC_PROCESS_H
#include "fastrpc_wire.h"
#include "cdsp_link.h"
#define BM_RPC_ARGS 16u
#define BM_RPC_PACKET_MAX (8u*1024u*1024u)
struct bm_rpc_arg {const void *in; void *out; uint32_t len;};
/* All argument data passed inline: no fd handles, no arbitrary remote pointer.
 * Only a live DMA mapping can authorize the packet. */
struct bm_rpc_packet {
 struct bm_rpc_call call;
 uint32_t count,inputs,offset[BM_RPC_ARGS],length[BM_RPC_ARGS];
 unsigned prepared,mapped;
 uint64_t map_cpu,map_bus,map_bytes;
};
uint64_t bm_rpc_packet_bytes(unsigned ni,unsigned no,const struct bm_rpc_arg *);
int bm_rpc_pack(const struct bm_rpc_dma *,uint32_t client,uint32_t thread,uint64_t context,
 uint32_t handle,uint32_t method,unsigned inputs,unsigned outputs,
 const struct bm_rpc_arg *,struct bm_rpc_packet *);
/* Exact listener1 next2, argument 1 only: input data in a separate pinned
 * DMA region, just like Linux mapped-buffer ABI. Caller retains both leases. */
int bm_rpc_pack_listener_mapped(const struct bm_rpc_dma *,const struct bm_rpc_dma *,
 uint32_t,uint32_t,uint64_t,const struct bm_rpc_arg *,struct bm_rpc_packet *);
int bm_rpc_unpack(const struct bm_rpc_dma *,const struct bm_rpc_packet *,
 const struct bm_rpc_arg *);
/* Exact init image must be admitted by caller's CDSP service contract.
 * The nonsecure CDSP unsigned PD mode is explicit, not a privileged mode. */
struct bm_rpc_process {
 unsigned state; /* 0 new, 1 pending, 2 created, 3 quarantined */
 uint32_t client;
 uint64_t heap_bus,heap_bytes,context;
};
int bm_rpc_process_prepare(struct bm_rpc_process *,const struct bm_rpc_dma *packet,
 const struct bm_rpc_dma *heap,const void *image,uint32_t image_bytes,
 int (*image_admitted)(void *,const void *,size_t),void *authority,
 uint32_t client,uint32_t thread,uint64_t sequence,struct bm_rpc_packet *);
int bm_rpc_process_prepare_mode(struct bm_rpc_process *,const struct bm_rpc_dma *,
 const struct bm_rpc_dma *,const void *,uint32_t,int (*)(void *,const void *,size_t),
 void *,uint32_t,uint32_t,uint64_t,unsigned nonsecure_unsigned,struct bm_rpc_packet *);
int bm_rpc_process_finish(struct bm_rpc_process *,const struct bm_rpc_dma *heap,
 int transport,int32_t remote);
/* Failed or uncertain create keeps both allocations pinned. This module does
 * not supply an image, assign an SMMU lease, or invent a DSP service handle. */
/* Uses existing sequential FastRPC transport. Only a correlated successful
 * response permits copying outputs; any malformed response quarantines link. */
int bm_rpc_exchange(struct bm_link *,const struct bm_link_io *,
 const struct bm_rpc_dma *,uint32_t client,uint32_t thread,uint64_t context,
 uint32_t handle,uint32_t method,unsigned inputs,unsigned outputs,
 const struct bm_rpc_arg *,int32_t *remote);
int bm_rpc_create_pd(struct bm_rpc_process *,struct bm_link *,const struct bm_link_io *,
 const struct bm_rpc_dma *packet,const struct bm_rpc_dma *heap,
 const void *image,uint32_t image_bytes,int (*admitted)(void *,const void *,size_t),
 void *authority,uint32_t client,uint32_t thread,uint64_t sequence,int32_t *remote);
int bm_rpc_create_pd_mode(struct bm_rpc_process *,struct bm_link *,const struct bm_link_io *,
 const struct bm_rpc_dma *,const struct bm_rpc_dma *,const void *,uint32_t,
 int (*)(void *,const void *,size_t),void *,uint32_t,uint32_t,uint64_t,unsigned nonsecure_unsigned,int32_t *);
#endif
