#ifndef PIPELINE_H
#define PIPELINE_H
#include <stdint.h>
/* Abstract integration boundary, not a Qualcomm wire protocol. BSP only. */
enum stage { POWER, DTB_AUTH, IMAGE_AUTH, READY, SMEM, SMP2P, GLINK, DMA, RPC, COMPUTE, STAGES };
enum result { WAIT, OK, ERROR, UNAVAILABLE };
struct ops { enum result (*start)(void *, enum stage); enum result (*poll)(void *, enum stage); void *ctx; };
struct pipeline { unsigned stage, started, failed, done; uint64_t deadline, last; };
void pipeline_init(struct pipeline *p);
enum result pipeline_tick(struct pipeline *p, const struct ops *o, uint64_t now, uint64_t budget);
#endif
