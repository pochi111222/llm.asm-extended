/* HTTP source is the DHCP server on port 8080, matching the isolated GW
 * configuration. Only allow a directly connected IPv4 peer. */
static int pull_file(const char *path,void *dst,U bytes,U *hash){
 if(!netlife.active||!dst||!bytes||!hash||netsession.state!=NET_READY||netsession.source!=1)return 0;
 unsigned char hop[4],mac[6],peer[4];net_copy(peer,netsession.address.server,4);
 if(!net_next_hop(&netsession.address,peer,hop)||!net_equal(peer,hop,4))return 0;
 pull=(struct http_pull){0};pull_arp=(struct net_arp_cache){0};pull_active=1;pull_epoch=netsession.epoch;
 U until=net_now()+5000;int ok=0,arp=0;
 while(netlife.active&&netsession.state==NET_READY&&netsession.epoch==pull_epoch&&net_now()<until){
  arp=net_arp_resolve(&pull_arp,hop,net_now(),mac);if(arp)break;
  if(!net_send(net_arp_poll(&pull_arp,netsession.mac,netsession.address.ip,net_now(),txframe,sizeof txframe)))goto end;
  network_pump();idle();
 }
 if(arp!=1)goto end;
 net_copy(pull.mac,netsession.mac,6);net_copy(pull.peer_mac,mac,6);net_copy(pull.ip,netsession.address.ip,4);net_copy(pull.peer_ip,peer,4);
 U k0,k1;if(!hal_entropy128(&k0,&k1))goto end;
 pull.iss=(unsigned)k0;pull.port=49152+(unsigned)(k1%16384);
 if(pull.port==runtime_config.port)pull.port=pull.port==65535?49152:pull.port+1;
 pull.peer_port=8080;pull.dst=dst;pull.bytes=bytes;pull.hash=14695981039346656037ULL;
 const char *head="GET ",*tail=" HTTP/1.0\r\nHost: model-server\r\nConnection: close\r\n\r\n";
 for(const char *p=head;*p;p++)pull.request[pull.request_n++]=(unsigned char)*p;
 for(const char *p=path;*p;p++){if(pull.request_n>=400)goto end;pull.request[pull.request_n++]=(unsigned char)*p;}
 for(const char *p=tail;*p;p++)pull.request[pull.request_n++]=(unsigned char)*p;
 pull.state=HP_SYN;pull.progress=pull.retry=net_now();until=net_now()+1800000;
 U next=0x10000000ULL;
 msg("[pull] ");msg(path);msg("\r\n");
 while(netlife.active&&netsession.state==NET_READY&&netsession.epoch==pull_epoch&&net_now()<until&&net_now()-pull.progress<30000){
  if(!net_send(hp_poll(&pull,net_now(),txframe,sizeof txframe)))break;
  network_pump();
  if(pull.got>=next){field("[pull] bytes: ",pull.got);next+=0x10000000ULL;}
  if(pull.state==HP_DONE){*hash=pull.hash;ok=1;break;}
  if(pull.state==HP_FAIL)break;
  idle();
 }
 /* End the single-use connection once the complete bounded body is received,
  * or on error. No reusable TCP client or persistent socket is retained. */
 if(netlife.active&&netsession.epoch==pull_epoch&&pull.request_acked)
  (void)net_send(hp_wire(&pull,txframe,sizeof txframe,pull.snd,pull.rcv,0x14,0,0));
 end:
 if(ok){field("[pull] complete bytes: ",pull.got);field("[pull] FNV1a64: ",pull.hash);}
 else {field("[pull] failed bytes: ",pull.got);field("[pull] state: ",pull.state);}
 pull_active=0;pull.state=HP_IDLE;return ok;
}
