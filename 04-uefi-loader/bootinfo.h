#include "boot_config.h"
#include "net/nic_handoff.h"
/* 64bit引き継ぎ形式。アドレスは現行UEFIのidentity mappingを前提とする。 */
typedef struct {
 unsigned long long magic, version, size, map_address, map_bytes, descriptor_bytes, descriptor_version, map_key;
 unsigned long long model_address, model_bytes, model_checksum;
 unsigned long long kernel_cr3, stack_base, rsdp, ap_page;
 BootConfig config;
 struct fw_nic_handoff nic;
 unsigned long long identity_limit, identity_table_pages;
 /* v9: byte-for-byte selected CONFIG.INI, retained across firmware exit. */
 unsigned long long config_bytes, config_checksum;
 unsigned char config_data[4096];
} BOOTINFO;
