/* Native BSP network runtime. No firmware services after ExitBootServices.
 * Explicit Network.Enabled opts into a dedicated, isolated VM NIC. Fail closed
 * if PCI ownership, BAR, cache attributes, clock or entropy cannot be admitted. */
#include "hal/x86_64/pci.h"
#include "hal/x86_64/cache_read.h"
#include "hal/x86_64/entropy.h"
#include "net/pci_bar.h"
#include "net/lifecycle.h"
#include "net/tcp_endpoint.h"
#include "net/http_runtime.h"
#include "net/http_pull.h"
static struct http_pull pull;
static struct net_arp_cache pull_arp;
static unsigned pull_active,pull_epoch;
static struct net_lifecycle netlife;
static struct pci_control netpci;
static struct net_session netsession;
static struct tcp_endpoint endpoint;
static struct http_slot http_slots[TCP_CONN_COUNT];
static struct cache_snapshot netcache;
static U net_hz,net_origin,net_check_at;
static int net_arch,net_announced;
static const char *net_diag="disabled";
static unsigned net_rx_dropped,net_tx_failed,net_epoch;
static int active_http_slot=-1;
static void busy_poll(void);
static unsigned char rxframe[NET_FRAME_MAX],txframe[NET_FRAME_MAX];
static char request_text[16384],answer_text[65536],response_body[393728];
static unsigned mmio_read(void *p,unsigned r){return *(volatile unsigned*)((U)p+r);}
static void mmio_write(void *p,unsigned r,unsigned v){*(volatile unsigned*)((U)p+r)=v;}
static void mmio_delay(void *p,unsigned us){(void)p;U start=ticks(),delta=(net_hz/1000000)*us;while(ticks()-start<delta)idle();}
static U net_now(void){U d=ticks()-net_origin;return (d/net_hz)*1000+(d%net_hz)*1000/net_hz;}
static void network_stop(void){if(netlife.active){
 if(pci_runtime_mapping(&netpci))(void)net_lifecycle_stop(&netlife,&netpci);
 else net_lifecycle_abandon(&netlife,&netpci);
}}
static void net_fail(void){net_diag="runtime stopped";net_session_tx_failed(&netsession);network_stop();msg("[net] stopped; serial remains available\r\n");}
static int net_send(unsigned n){if(!n)return 1;U until=net_now()+100;int z;do{z=netlife.nic.send(netlife.nic.ctx,txframe,n);if(z==1)return 1;if(z<0)break;idle();}while(net_now()<until);net_tx_failed++;net_fail();return 0;}
static void network_start(BOOTINFO *bi,const char *model,int is_gemma){
 shared_api.model=model;shared_api.max_tokens=runtime_config.max_tokens;net_arch=is_gemma;backend=(struct inference_backend){&net_arch,run_model};
 if(!runtime_config.network)return;
 net_diag="clock/entropy";
 U k0,k1;net_hz=timer_hz();net_origin=ticks();
 if(!net_hz||!hal_entropy128(&k0,&k1)||!te_init(&endpoint,k0,k1))goto rejected;
 net_diag="firmware NIC handoff";
 field("[net] firmware stage: ",bi->nic.stage);
 if(bi->nic.stage!=FW_NIC_READY)goto rejected;
 netpci=(struct pci_control){.read=hal_pci_read,.write16=hal_pci_write16};
 unsigned bdf=bi->nic.bdf;
 if(bdf>65535)goto rejected;
 netpci.nic=(struct pci_nic){bdf>>8,(bdf>>3)&31,bdf&7,bi->nic.device,bi->nic.base};
 struct pci_nic d=netpci.nic;
 net_diag="PCI handoff identity/command";
 if(!fw_nic_verify(&netpci,&bi->nic))goto rejected;
 field("[net] PCI BDF: ",bdf);field("[net] PCI command: ",hal_pci_read(0,d.bus,d.dev,d.fn,4)&65535U);
 field("[net] BAR0: ",d.bar);field("[net] BAR bytes: ",bi->nic.size);
 net_diag="BAR aperture revalidation";
 struct pci_aperture aperture;
 if(pci_bar0_probe(&netpci,hal_pci_write32,1,&aperture)!=1||aperture.base!=bi->nic.base||aperture.size!=bi->nic.size)goto rejected;
 net_diag="MMIO map/RAM overlap";
 /* The firmware changes cache attributes on whole 2 MiB pages. Check
  * those same pages against allocator, identity mapping and cache policy. */
 U mmio_lo=aperture.base&~0x1fffffULL;
 U mmio_hi=(aperture.base+aperture.size+0x1fffffULL)&~0x1fffffULL;
 if(!fw_nic_map_range(&bi->nic,(void*)bi->map_address,bi->map_bytes,bi->descriptor_bytes)||
    !mmu_identity_device(&vm_test_mmu,mmio_lo,mmio_hi-mmio_lo))goto rejected;
 net_diag="MMIO cache policy";
 if(!hal_cache_read_snapshot(&netcache)){
  unsigned a,b,c,d;hal_cpuid(0,0,&a,&b,&c,&d);field("[cache] basic max: ",a);
  if(a>=1){hal_cpuid(1,0,&a,&b,&c,&d);field("[cache] CPUID.1 EDX: ",d);}
  hal_cpuid(0x80000000U,0,&a,&b,&c,&d);field("[cache] extended max: ",a);
  if(a>=0x80000008U){hal_cpuid(0x80000008U,0,&a,&b,&c,&d);field("[cache] physical bits: ",a&255);}
  net_diag="MMIO cache snapshot unavailable";goto rejected;
 }
 field("[cache] PAT: ",netcache.pat);field("[cache] PAT index3: ",(netcache.pat>>24)&255);
 field("[cache] MTRR_DEF_TYPE: ",netcache.def);field("[cache] physical bits: ",netcache.bits);
 field("[cache] variable count: ",netcache.count);
 enum cache_uc_result cache_result=cache_uc_check(&netcache,3,mmio_lo,mmio_hi-mmio_lo);
 field("[cache] UC admission result: ",cache_result);
 if(cache_result!=CACHE_UC_OK){
  for(unsigned i=0;i<netcache.count;i++)if(netcache.mask[i]&0x800){
   field("[cache] range index: ",i);field("[cache] range base: ",netcache.base[i]);field("[cache] range mask: ",netcache.mask[i]);
  }
  goto rejected;
 }
 msg("[net] firmware handoff verified; UC MMIO admitted\r\n");
 net_diag="NIC/DMA initialization";
 if(!net_lifecycle_start(&netlife,&netpci,&vm_test_pm,x86_identity_access,(struct e1000_io){(void*)aperture.base,mmio_read,mmio_write,mmio_delay},1))goto rejected;
 field("[net] DMA base: ",netlife.dma.pa);
 field("[net] DMA bytes: ",E1000_DMA_BYTES);
 net_diag="address initialization";
 if(!net_session_start(&netsession,&runtime_config,netlife.nic.mac,((unsigned)k0?(unsigned)k0:1),net_now())){network_stop();goto rejected;}
 net_diag="admitted";
 msg("[net] NIC admitted; acquiring address\r\n");return;
 rejected: msg("[net] admission failed: ");msg(net_diag);msg("; serial only\r\n");
}
/* Pump only protocol state, never call inference recursively. All calls run on BSP. */
static void network_pump(void){
 serial_capture();
 if(!netlife.active)return;
 /* Periodic ownership/readback check; synthetic test NIC has no PCI callback. */
 U now=net_now();if(netpci.read&&now>=net_check_at){
  net_check_at=now+1000;
  if(!net_lifecycle_healthy(&netlife,&netpci)){
   net_diag="NIC ownership/readback lost";net_session_tx_failed(&netsession);
   net_lifecycle_abandon(&netlife,&netpci);msg("[net] NIC unavailable; serial remains available\r\n");return;
  }
 }
 for(unsigned i=0;i<32;i++){unsigned n=0;int z=netlife.nic.receive(netlife.nic.ctx,rxframe,sizeof rxframe,&n);if(!z)break;if(z<0){net_rx_dropped++;continue;}
  if(pull_active&&netsession.state==NET_READY&&netsession.epoch==pull_epoch){
   if(net_arp_accept(&pull_arp,netsession.mac,netsession.address.ip,net_now(),rxframe,n))continue;
   unsigned reply;if(hp_rx(&pull,rxframe,n,net_now(),txframe,sizeof txframe,&reply)){
    if(!net_send(reply))return;continue;
   }
  }
  if(!net_send(te_receive(&endpoint,&netsession,net_now(),rxframe,n,txframe,sizeof txframe)))return;
 }
 if(!net_send(te_poll(&endpoint,&netsession,net_now(),txframe,sizeof txframe)))return;
 if(net_epoch!=netsession.epoch){net_epoch=netsession.epoch;net_announced=0;msg("[net] DHCP address lost; reacquiring\r\n");}
 if(netsession.state==NET_FAILED){net_fail();return;}
 if(runtime_config.web&&netsession.state==NET_READY)busy_poll();
 if(netsession.state==NET_READY&&!net_announced){net_announced=1;msg("[net] IPv4 ");for(unsigned i=0;i<4;i++){if(i)put('.');dec(netsession.address.ip[i]);}msg(" port ");dec(runtime_config.port);msg("\r\n");}
}

#include "network_pull.inc"
struct net_reply {unsigned slot;struct http_slot *h;unsigned used;int stream,failed;U heartbeat;};
static int reply_alive(struct net_reply *r){return netlife.active&&http_slot_match(r->h,&endpoint.server.slot[r->slot]);}
/* Send with stop-and-wait ACK/retry and bounded backpressure. A disconnected
 * peer cancels generation at the next sink callback. */
static int reply_send(struct net_reply *r,const char *p,unsigned n){
 U deadline=net_now()+30000;unsigned sent=0;
 while(sent<n||(reply_alive(r)&&endpoint.server.slot[r->slot].s.pending)){
  if(!reply_alive(r)||net_now()>=deadline){r->failed=1;return 0;}
  if(sent<n){unsigned accepted=0;unsigned z=ts_write(&endpoint.server,r->slot,(const unsigned char*)p+sent,n-sent,net_now(),txframe,sizeof txframe,&accepted);if(!net_send(z)){r->failed=1;return 0;}sent+=accepted;}
  network_pump();idle();
 }
 if(!reply_alive(r)){r->failed=1;return 0;}return 1;
}
static const char *status_reason(unsigned s){switch(s){case 200:return "OK";case 400:return "Bad Request";case 404:return "Not Found";case 405:return "Method Not Allowed";case 408:return "Request Timeout";case 411:return "Length Required";case 413:return "Content Too Large";case 431:return "Request Header Fields Too Large";case 501:return "Not Implemented";case 503:return "Service Unavailable";default:return "Internal Server Error";}}
static int send_body(struct net_reply *r,unsigned status,const char *type,const char *body,unsigned n){char head[256];unsigned z=http_response(head,sizeof head,status,status_reason(status),type,n);return z&&reply_send(r,head,z)&&reply_send(r,body,n);}
static int answer_sink(void *v,const char *s,unsigned n){struct net_reply *r=v;if(!reply_alive(r))return 0;
 /* Inference is bounded by token limits, not the idle TCP timeout. Keep this
  * connection live while progress is being made, and send SSE comments during
  * long prefill (not completion events). */
 U now=net_now();endpoint.server.slot[r->slot].timer=now+120000;
 if(!n){if(r->stream&&now-r->heartbeat>=10000){r->heartbeat=now;return reply_send(r,": prefill/progress\n\n",sizeof(": prefill/progress\n\n")-1);}return 1;}
 if(!r->stream){if(n>sizeof(answer_text)-r->used)return 0;for(unsigned i=0;i<n;i++)answer_text[r->used++]=s[i];return 1;}
 struct http_writer w={response_body,sizeof response_body,0,0};inference_sse_event(&w,shared_api.model,s,n,0);return !w.failed&&reply_send(r,w.p,w.n);
}
static void send_error(struct net_reply *r,unsigned status){const char *s=status==503?"{\"error\":{\"message\":\"inference busy\"}}":"{\"error\":{\"message\":\"request or inference failed\"}}";(void)send_body(r,status,"application/json; charset=utf-8",s,web_len(s));}
static void handle_http(struct net_reply *r,int parsed,const struct http_request *q){
 if(parsed<0){send_error(r,(unsigned)-parsed);return;}
 const char *req=r->h->request,*path=req+q->target;
 if(net_arch&&!model_ready&&q->method==1&&web_equal(path,q->target_len,"/v1/models")){
  static const char none[]="{\"object\":\"list\",\"data\":[]}";
  (void)send_body(r,200,"application/json",none,sizeof(none)-1);return;
 }
 if(q->method!=2||!web_equal(path,q->target_len,"/v1/chat/completions")){
  unsigned used;const char *type;unsigned status=web_dispatch(&shared_api,req,q,response_body,sizeof response_body,&used,&type,request_text,sizeof request_text,answer_text,sizeof answer_text);(void)send_body(r,status,type,response_body,used);return;
 }
 if(net_arch&&!model_ready){send_error(r,503);return;}
 struct chat_history history;unsigned tokens;int stream;
 if(!web_history_request(req+q->body,q->length,&shared_api,request_text,sizeof request_text,&history,&tokens,&stream)){send_error(r,400);return;}
 if(!web_try_lock(&shared_api)){send_error(r,503);return;}
 r->stream=stream;r->heartbeat=net_now();
 if(stream){char head[256];unsigned n=http_sse_header(head,sizeof head);if(!n||!reply_send(r,head,n)){web_unlock(&shared_api);return;}}
 struct inference_result result;
 int ok=backend.run(backend.ctx,&history,request_text,tokens,answer_sink,r,&result);
 /* APs are parked and the model adapter is finished. Publish idle before the
  * terminal response, not after waiting for its TCP ACK. network_pump only
  * pumps transport/busy replies; no nested inference or serial dispatch. The
  * active slot and shared response scratch remain owned until service returns.
  * web_unlock preserves a latched hardware fault. */
 web_unlock(&shared_api);
 if(stream){
  if(ok){struct http_writer w={response_body,sizeof response_body,0,0};inference_sse_event(&w,shared_api.model,0,0,result.length_stop?"length":"stop");http_str(&w,"data: [DONE]\n\n");if(!w.failed)(void)reply_send(r,w.p,w.n);}
  else if(reply_alive(r)){const char *e="data: {\"error\":{\"message\":\"inference failed\"}}\n\n";(void)reply_send(r,e,web_len(e));}
 }else if(ok){struct http_writer w={response_body,sizeof response_body,0,0};http_str(&w,"{\"id\":\"chatcmpl-local\",\"object\":\"chat.completion\",\"model\":");json_quote(&w,shared_api.model,web_len(shared_api.model));http_str(&w,",\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":");json_quote(&w,answer_text,r->used);http_str(&w,"},\"finish_reason\":");http_str(&w,result.length_stop?"\"length\"":"\"stop\"");http_str(&w,"}],\"usage\":{\"prompt_tokens\":");http_uint(&w,result.prompt_tokens);http_str(&w,",\"completion_tokens\":");http_uint(&w,result.completion_tokens);http_str(&w,",\"total_tokens\":");http_uint(&w,result.prompt_tokens+result.completion_tokens);http_str(&w,"}}");if(w.failed)send_error(r,500);else (void)send_body(r,200,"application/json; charset=utf-8",w.p,w.n);
 }else send_error(r,500);
}
/* While inference owns the BSP, other completed requests receive a bounded
 * nonblocking busy reply; the active response and its scratch are untouched. */
struct busy_reply {unsigned n,off;char data[384];};
static struct busy_reply busy_replies[TCP_CONN_COUNT];
/* Separate scratch: validating a competing request must not overwrite the
 * active model's decoded transcript or output. BSP only, no nested parsing. */
static char busy_request_text[sizeof request_text];
static void busy_poll(void){
 for(unsigned i=0;i<TCP_CONN_COUNT;i++){
  if((int)i==active_http_slot)continue;
  struct http_slot *h=http_slots+i;struct ts_slot *p=endpoint.server.slot+i;struct busy_reply *b=busy_replies+i;
  if(b->n&&!http_slot_match(h,p)){b->n=b->off=0;h->live=0;}
  if(!b->n&&__atomic_load_n(&shared_api.busy,__ATOMIC_ACQUIRE)){
   struct http_request q;int z=http_slot_read(h,&endpoint.server,i,net_now(),&q);if(!z)continue;
   int health=z==1&&q.method==1&&web_equal(h->request+q.target,q.target_len,"/health");
   int fault=__atomic_load_n(&shared_api.busy,__ATOMIC_ACQUIRE)==2;
   unsigned status=health&&!fault?200:z<0?(unsigned)-z:503;
   if(z==1&&q.method==2&&web_equal(h->request+q.target,q.target_len,"/v1/chat/completions")){
    status=web_busy_chat_status(&shared_api,h->request+q.body,q.length,busy_request_text,sizeof busy_request_text);
   }
   const char *body=health?(fault?"{\"status\":\"fault\"}":"{\"status\":\"busy\"}"):status==400?"{\"error\":{\"message\":\"invalid request\"}}":"{\"error\":{\"message\":\"inference busy\"}}";
   unsigned len=web_len(body);b->n=http_response(b->data,sizeof b->data,status,status_reason(status),"application/json; charset=utf-8",len);
   if(!b->n||len>sizeof b->data-b->n){b->n=0;continue;}
   for(unsigned j=0;j<len;j++)b->data[b->n+j]=body[j];b->n+=len;b->off=0;h->dispatched=1;
  }
  if(!b->n)continue;
  if(b->off<b->n){unsigned accepted=0;unsigned z=ts_write(&endpoint.server,i,(const unsigned char*)b->data+b->off,b->n-b->off,net_now(),txframe,sizeof txframe,&accepted);if(!net_send(z))return;b->off+=accepted;}
  else if(!p->s.pending){if(!net_send(ts_close(&endpoint.server,i,net_now(),txframe,sizeof txframe)))return;b->n=b->off=0;}
 }
}
static void network_service(void){
 network_pump();if(!netlife.active||!runtime_config.web||netsession.state!=NET_READY)return;
 for(unsigned i=0;i<TCP_CONN_COUNT;i++){struct http_request q;struct http_slot *h=http_slots+i;int z=http_slot_read(h,&endpoint.server,i,net_now(),&q);if(!z)continue;
  h->dispatched=1;struct net_reply r={.slot=i,.h=h};active_http_slot=(int)i;handle_http(&r,z,&q);
  if(reply_alive(&r)){if(r.failed||endpoint.server.slot[i].s.pending)(void)net_send(ts_abort(&endpoint.server,i,txframe,sizeof txframe));else (void)net_send(ts_close(&endpoint.server,i,net_now(),txframe,sizeof txframe));}
  active_http_slot=-1;
  break; /* yield to serial */
 }
}

/* Diagnostic is serial-only and read-only. Numeric state follows enum in session.h. */
static void network_report(void){msg("[net] ");msg(net_diag);msg(" state=");dec(netsession.state);msg(" source=");dec(netsession.source);msg(" epoch=");dec(netsession.epoch);msg(" rx_drop=");dec(net_rx_dropped);msg(" tx_fail=");dec(net_tx_failed);msg(" DMA_quarantine=");dec(netlife.quarantined);msg(" tcp_admission_full=");dec(endpoint.server.admission_full);msg("\r\n");}
