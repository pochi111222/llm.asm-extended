#ifndef BM_FASTRPC_WIRE_H
#define BM_FASTRPC_WIRE_H
#include <stdint.h>
#include <stddef.h>
#define BM_RPC_REQUEST 40u
#define BM_RPC_RESPONSE 16u
#define BM_RPC_RESPONSE_V2 24u
/* 0 normal, 1 early response, 2 early hint, 3 final complete. */
int bm_rpc_response_v2(const void *,size_t,uint64_t,int32_t *,uint32_t *,uint32_t *);
/* Linux v6.18 FastRPC wire ABI. This does not allocate/map DMA or select
 * a DSP process/handle. bus is a platform-issued DSP-visible DMA address,
 * never a cast of a CPU pointer. The caller retains the allocation until
 * a correlated response; may not release on timeout. */
struct bm_rpc_call {
 uint32_t client,thread,handle,scalars;
 uint64_t context,bus,bytes;
};
int bm_rpc_encode(const struct bm_rpc_call *,unsigned char out[BM_RPC_REQUEST]);
int bm_rpc_response(const void *,size_t,uint64_t expected,int32_t *retval);
/* Lease authority must validate CPU/DSP mapping, SID, ownership, capacity
 * and direction. sync functions implement DMA cache/visibility semantics.
 * Never release on failure/timeout. No default physical adapter. */
struct bm_rpc_dma {
 void *ctx;
 void *cpu;
 uint64_t bus,bytes;
 int (*valid)(void *,void *,uint64_t,uint64_t);
 int (*to_device)(void *);
 int (*from_device)(void *);
};
#define BM_RPC_CAPACITY 4096u
#define BM_RPC_CAP_WORDS 256u
/* Existing Linux v6.18 utilities handle 2/method0: 255 output words.
 * One owned coherent page, input count at 512; outputs at 640.
 * Query capabilities only; does not establish compute or new PD. */
int bm_rpc_capability_prepare(const struct bm_rpc_dma *,uint32_t thread,uint64_t context,struct bm_rpc_call *);
int bm_rpc_capability_result(const struct bm_rpc_dma *,uint32_t out[BM_RPC_CAP_WORDS]);
#endif
