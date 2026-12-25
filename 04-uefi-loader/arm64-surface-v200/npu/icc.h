#ifndef BM_ICC_H
#define BM_ICC_H
#include <stdint.h>
#include <stddef.h>
#define BM_ICC_COUNT 5u
#define BM_ICC_DB_SIZE 131072u
struct bm_icc_resource {
 uint32_t addr,unit;
 uint16_t width,version;
 uint8_t vcd;
};
struct bm_icc_demand {
 uint16_t x,y; /* Isolated path demand; NOT an effective system vote. */
};
extern const char bm_icc_ids[BM_ICC_COUNT][4];
struct bm_icc_snapshot {
 uint64_t db_hash;
 struct bm_icc_resource resources[BM_ICC_COUNT];
 struct bm_icc_demand demand[BM_ICC_COUNT];
};
int bm_icc_metadata(const void *db,size_t n,struct bm_icc_resource out[BM_ICC_COUNT]);
int bm_icc_peak(const struct bm_icc_resource r[BM_ICC_COUNT],uint32_t peak,
                struct bm_icc_demand out[BM_ICC_COUNT]);
typedef int (*bm_icc_read)(void *,size_t,void *,size_t);
typedef int (*bm_icc_field)(void *,const char *,uint64_t);
/* Host or guarded firmware adapter supplies an admitted, reserved DB.
 * Both independent caller-owned buffers must be >= BM_ICC_DB_SIZE.
 * No device address or write capability is supplied here. */
int bm_icc_capture(void *ctx,bm_icc_read rd,bm_icc_field report,
                   int admitted,unsigned char *a,unsigned char *b);
int bm_icc_capture_snapshot(void *ctx,bm_icc_read rd,bm_icc_field report,
                   int admitted,unsigned char *a,unsigned char *b,
                   struct bm_icc_snapshot *out);
int bm_icc_decode_snapshot(void *ctx,bm_icc_field report,
                    const unsigned char *db,size_t n,struct bm_icc_snapshot *out);
int bm_icc_snapshot_valid(const struct bm_icc_snapshot *s);
/* Native board profile: compare relevant resources, not unrelated DB bytes. */
int bm_icc_native_profile_valid(const struct bm_icc_snapshot *s);
/* Effective per-voter baseline must be independently established, not
 * reconstructed from old programmed TCS history. Outputs never submit. */
struct bm_icc_floor {uint32_t addr;uint16_t x,y;};
struct bm_icc_command {uint32_t addr,data;uint8_t vcd,wait;};
int bm_icc_commands(const struct bm_icc_snapshot *,uint32_t peak,
                    const struct bm_icc_floor [BM_ICC_COUNT],int verified,
                    struct bm_icc_command [BM_ICC_COUNT]);
/* Linux q6v5 startup demand (new OS APSS ledger), not a retained vote floor.
 * This potentially replaces firmware votes; only explicit native takeover. */
int bm_icc_boot_commands(const struct bm_icc_snapshot *,struct bm_icc_command [BM_ICC_COUNT]);
#endif
