#ifndef BM_DEVICE_IO_H
#define BM_DEVICE_IO_H
#include "handoff.h"
#include "probe.h"
#include "smmu_attach.h"
/* The grant is a live, independently trusted platform callback, not a bitmask
 * supplied by USB, command line, an idle check, or the user. */
struct bm_device_io {
 const struct handoff *h;
 void *authority;
 int (*allowed)(void *,uint64_t,size_t,int);
 struct fault fault;
 unsigned failed;
 uint64_t last_address;
 uint32_t last_write;
 uint64_t last_wr_address,last_wr_value,last_rd_value;
};
int bm_device_read(void *,uint64_t,uint32_t *);
int bm_device_write(void *,uint64_t,uint32_t);
int bm_device_write64(void *,uint64_t,uint64_t);
int bm_device_sync(void *);
uint64_t bm_device_ticks(void *);
#endif
