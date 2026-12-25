#ifndef BM_ARM_KERNEL_BOOTINFO_H
#define BM_ARM_KERNEL_BOOTINFO_H
#include <stdint.h>
#ifndef BM_ARM_REAL_MODEL
#define BM_ARM_REAL_MODEL 0
#endif
#define AK_BOOT_VERSION (BM_ARM_REAL_MODEL ? 2 : 1)
#define AK_MAGIC 0x424d41524d4b3031ULL /* BMARMK01 */
#define AK_MAP_CAP (512ULL*1024)
#define AK_STACK_BYTES (64ULL*1024)
#define AK_UART 0x09000000ULL /* QEMU virt only */
struct ak_bootinfo {
 uint64_t magic,version,size;
 uint64_t oldroot,root,tcr,mair;
 uint64_t table_pages,table_used;
 uint64_t image_base,image_bytes,entry;
 uint64_t stack_base,stack_bytes;
 uint64_t map_base,map_bytes,desc_bytes,map_key,desc_version;
 uint64_t scratch,high_scratch;
#if BM_ARM_REAL_MODEL
 uint64_t model_base,model_bytes,model_pages,model_hash;
 uint64_t runtime_base,runtime_bytes,tokenizer_base,tokenizer_bytes;
#endif
};
#endif
