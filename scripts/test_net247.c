#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/config_address.h"
int main(void){
 BootConfig c=config_defaults();struct dhcp_lease a;struct dhcp_client d={0};
 assert(!net_config_candidate(&c,&d,&a));
 char good[]="[Network]\nEnabled=1\nDHCP=0\nIPAddress=192.168.1.250\nSubnetMask=255.255.255.0\nGateway=192.168.1.1\n";
 assert(config_parse(good,&c));assert(net_config_candidate(&c,0,&a)==2&&a.ip[3]==250);
 char bad[]="[Network]\nIPAddress=256.1.1.1\n";assert(!config_parse(bad,&c)&&c.ip[3]==250);
 char bad2[]="[Network]\nGateway=1.2.3.4.5\n";assert(!config_parse(bad2,&c));
 c.dhcp=1;assert(!net_config_candidate(&c,&d,&a));d.state=DHCP_FAILED;assert(net_config_candidate(&c,&d,&a)==2);
 d.state=DHCP_CANDIDATE;d.offer=a;d.offer.ip[3]=42;d.offer.lease=60;assert(net_config_candidate(&c,&d,&a)==1&&a.ip[3]==42&&a.lease==60);
 c.gateway[2]=2;d.state=DHCP_FAILED;assert(!net_config_candidate(&c,&d,&a));
 c=config_defaults();c.network=1;c.dhcp=0;assert(!net_config_candidate(&c,0,&a));
 puts("PASS: fixed IPv4 config, atomic parse, DHCP priority and explicit fallback");
}
