#ifndef NET_CONFIG_ADDRESS_H
#define NET_CONFIG_ADDRESS_H
#include "../boot_config.h"
#include "address.h"
/* No implicit fixed address. Invalid network settings disable address selection,
 * not inference. Caller must probe every returned candidate before use. */
static inline int net_config_candidate(const BootConfig *cfg,const struct dhcp_client *client,struct dhcp_lease *out){
 if(!cfg||!cfg->network||!out)return 0;
 struct dhcp_lease fixed={0};net_copy(fixed.ip,cfg->ip,4);net_copy(fixed.mask,cfg->mask,4);net_copy(fixed.gateway,cfg->gateway,4);
 return net_address_candidate(client,&fixed,cfg->dhcp,out);
}
#endif
