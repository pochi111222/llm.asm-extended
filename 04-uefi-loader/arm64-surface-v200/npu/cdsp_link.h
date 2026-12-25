#ifndef BM_CDSP_LINK_H
#define BM_CDSP_LINK_H
#include "smem.h"
#include "control.h"
#include "fastrpc_wire.h"
/* SMP2P RX slave-kernel: X1E80100 DTS ready=bit1, fatal=bit0.
 * A fresh observation, never a cached boot-time bit. */
struct bm_ready { unsigned armed,seen,failed,peer_armed,peer_candidate; uint32_t peer_desc,peer_tx,peer_rx,peer_head,peer_word,peer_param; };
int bm_ready_arm(struct bm_ready *,bm_smem_read);
/* Native-only alternate transport bootstrap; not a SMP2P READY bit.
 * Capture idle layout before PAS, then prove fresh RX + CDSP notification. */
#define BM_READY_PEER 2
int bm_ready_arm_peer(struct bm_ready *,bm_smem_read);
int bm_ready_peer(struct bm_ready *,bm_smem_read,unsigned notified);
int bm_ready_check(struct bm_ready *,bm_smem_read);
int bm_ready_sample(bm_smem_read,uint32_t *state,int *present);
/* Post-reset observation only. Pending publication is not READY. */
#define BM_READY_PENDING 1
struct bm_ready_observation {uint32_t item_size,header_version,valid_entries,state,present,samples;};
int bm_ready_observe(bm_smem_read,struct bm_ready_observation *);
/* Only one dedicated APSS endpoint, one session. All callbacks must refer
 * to the SAME admitted SMEM mapping. rd/wr are offset-based byte copies;
 * sync is a platform-supplied visibility barrier/cache operation, kick
 * sends the CDSP GLINK signal. live independently proves retained ownership.
 * Return 1 on success. No allocation, reset or physical backend here. */
struct bm_link_io {
 void *ctx;
 bm_smem_read rd;
 int (*wr)(void *,uint32_t,const void *,size_t);
 int (*sync)(void *);
 int (*kick)(void *);
 int (*live)(void *);
 uint64_t (*now)(void *);
 uint64_t budget;
};
#define BM_LINK_INTENTS 128u
#define BM_LINK_UNBOUND 8u
#define BM_LINK_RX_INTENTS 4u
struct bm_link_intent {uint32_t id,bytes;};
/* Two correlated requests, one may be a held listener. A slot remains
 * occupied until take(), including after the response and TX completion. */
struct bm_link_slot {
 struct bm_rpc_call call;
 struct bm_rpc_dma dma,extra; /* optional pinned listener input data */
 uint64_t start,progress;
 uint32_t remote_id,remote_bytes;
 int32_t response;
 unsigned active,sent,txdone,reply,ready,held,early;
 unsigned char wire[BM_RPC_REQUEST];
};
struct bm_link {
 unsigned started,connected,failed,invoked,complete,peer_candidate,peer_ready_seen;
 uint16_t remote;
 /* Native alternative only: unbound OPENs never receive ACK or data. */
 uint16_t unbound[BM_LINK_UNBOUND];
 unsigned nunbound,channel_kind,neg_flags,open_count;
 uint32_t peer_features,open_id,open_param;
 char first_open[33],last_open[33];
 uint32_t desc,tx,rx;
 struct bm_link_intent intents[BM_LINK_INTENTS];
 unsigned nintents;
 uint32_t peer_rx_size,last_command,last_param;
 uint32_t completed_calls,last_context;
 uint32_t timeout_slot,timeout_context,progress_count;
 uint32_t fail_line,foreign_count,foreign_id,intent_size,intent_id;
 uint32_t response_size,response_left,response_context,rx_records,tx_requests;
 uint32_t issued_intents,response_flags,response_version,early_count,rx_req_size,rx_grants,rx_denials;
 unsigned requested,granted;
 uint32_t rx_intent[BM_LINK_RX_INTENTS];
 struct bm_link_slot slot[2];
 /* Optional reverse listener service; callback consumes ready slot 1,
  * handles its exact admitted ABI and rearms slot 1. No nested invoke. */
 void *service_ctx;
 int (*service)(void *,struct bm_link *,const struct bm_link_io *);
 unsigned servicing;
};
int bm_link_wait_peer(struct bm_link *,const struct bm_ready *,const struct bm_link_io *);
int bm_link_connect(struct bm_link *,const struct bm_ready *,const struct bm_link_io *);
/* One in flight for the compatibility wrapper, sequential requests with strictly increasing context IDs.
 * A completed transfer permits a new local intent, never a reused context.
 * No recovery or buffer reclamation after uncertainty. */
int bm_link_invoke(struct bm_link *,const struct bm_link_io *,const struct bm_rpc_call *,
                   const struct bm_rpc_dma *,int32_t *retval);
/* Single APSS scheduler, no concurrent CPU callers. held=1 is only for
 * the admitted listener's blocking request; normal sends still time out.
 * pump processes one peer record and posts at most one new request.
 * A held slot has a bounded send/ACK phase but may await a response.
 * take returns 1 ready, 0 pending, negative status on failure. */
int bm_link_begin(struct bm_link *,const struct bm_link_io *,unsigned slot,
 const struct bm_rpc_call *,const struct bm_rpc_dma *,unsigned held);
/* Open1 only: 4 idle budgets, 24 absolute budgets; no overflow. */
static inline int bm_link_open_expired(uint64_t now,uint64_t start,uint64_t progress,uint64_t budget){
 return !budget||progress<start||now<progress||(now-start)/budget>=24||(now-progress)/budget>=4;
}
int bm_link_begin_mapped(struct bm_link *,const struct bm_link_io *,
 const struct bm_rpc_call *,const struct bm_rpc_dma *,const struct bm_rpc_dma *);
int bm_link_pump(struct bm_link *,const struct bm_link_io *);
int bm_link_take(struct bm_link *,const struct bm_link_io *,unsigned slot,int32_t *);
#endif
