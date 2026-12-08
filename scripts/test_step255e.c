#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../04-uefi-loader/bootinfo.h"
#include "../04-uefi-loader/net/inference.h"
#include "../04-uefi-loader/gemma_chat.h"
#include "../04-uefi-loader/physical_memory.h"
#include "../04-uefi-loader/hal/hal_mmu.h"
typedef unsigned long long U;
typedef struct {unsigned type,pad;U phys,virt,pages,attr;} DESC;
static struct pm_state vm_test_pm;
static struct mmu vm_test_mmu;
static BootConfig runtime_config;
static struct web_api shared_api;
static struct inference_backend backend;
static U fake_ticks;
static U ticks(void){return ++fake_ticks*1000;}
static U timer_hz(void){return 1000000;}
static void idle(void){}
static void serial_capture(void){}
static void msg(const char *s){(void)s;}
static void dec(U n){(void)n;}
static void put(char c){(void)c;}
void *x86_identity_access(pm_addr p){return (void*)p;}
static void field(const char *s,U n){(void)s;(void)n;}
static int run_model(void *,const struct chat_history *,const char *,unsigned,inference_sink,void *,struct inference_result *);
#include "../04-uefi-loader/network_runtime.inc"
/* Actual runtime HTTP dispatch, TCP writes and incoming ACK parser; NIC is a
 * synthetic peer. This test cannot claim real NIC or model execution. */
static unsigned char client_mac[]={2,0,0,0,0,2},server_mac[]={2,0,0,0,0,1},client_ip[]={10,0,0,2};
static unsigned char ack_frames[16][NET_FRAME_MAX];static unsigned ack_len[16],head,tail;
static char wire[4][8192];static unsigned used[4],calls;
static int fake_tx(void *ctx,const void *buf,unsigned n){(void)ctx;struct net_tcp_view v;if(!net_tcp_parse(buf,n,&v))return 1;assert(v.dport>=1000&&v.dport<1004);unsigned i=v.dport-1000;
 if(v.length){assert(used[i]+v.length<sizeof wire[i]);memcpy(wire[i]+used[i],v.payload,v.length);used[i]+=v.length;wire[i][used[i]]=0;if(strstr(wire[i],"data: [DONE]"))assert(shared_api.busy==0);}
 if(v.length||(v.flags&1)){assert(tail-head<16);unsigned j=tail++%16;ack_len[j]=net_tcp_build(ack_frames[j],NET_FRAME_MAX,client_mac,server_mac,client_ip,netsession.address.ip,v.dport,v.sport,v.ack,v.seq+v.length+!!(v.flags&1),16,4096,0,0);assert(ack_len[j]);}return 1;}
static int fake_rx(void *ctx,void *out,unsigned cap,unsigned *n){(void)ctx;if(head==tail)return 0;unsigned i=head++%16;assert(cap>=ack_len[i]);memcpy(out,ack_frames[i],ack_len[i]);*n=ack_len[i];return 1;}
static void add_client(unsigned i){struct ts_slot *p=endpoint.server.slot+i;*p=(struct ts_slot){0};p->phase=TS_OPEN;p->c.state=TCP_ESTABLISHED;p->c.port=1000+i;p->c.iss=100+i;p->c.snd=101+i;p->c.rcv=200+i;p->mss=p->cwnd=536;p->s.peer_window=4096;p->timer=net_now()+120000;net_copy(p->c.peer,client_ip,4);net_copy(p->mac,client_mac,6);}
static void inject(unsigned i,const char *s,unsigned n){struct ts_slot *p=endpoint.server.slot+i;unsigned char f[NET_FRAME_MAX],out[NET_FRAME_MAX];assert(n<=536);unsigned z=net_tcp_build(f,sizeof f,client_mac,server_mac,client_ip,netsession.address.ip,p->c.port,8080,p->c.rcv,p->c.snd,24,4096,(const unsigned char*)s,n);assert(z);assert(te_receive(&endpoint,&netsession,net_now(),f,z,out,sizeof out));}
static int run_model(void *ctx,const struct chat_history *h,const char *text,unsigned limit,inference_sink sink,void *opaque,struct inference_result *r){(void)ctx;calls++;assert(h->count==3&&h->msg[1].role==1&&limit==8&&text[h->msg[2].offset]=='n');assert(!web_try_lock(&shared_api));
 int stream=((struct net_reply*)opaque)->stream;assert(sink(opaque,"あ",3));if(stream)assert(strstr(wire[0],"あ")&&!strstr(wire[0],"[DONE]"));
 if(stream){add_client(1);const char *req="GET /health HTTP/1.1\r\nHost: test\r\n\r\n";inject(1,req,strlen(req));add_client(2);const char *body="{\"model\":\"test\",\"messages\":[{\"role\":\"user\",\"content\":\"Hello\"}]}";char req2[256];snprintf(req2,sizeof req2,"POST /v1/chat/completions HTTP/1.1\r\nHost: test\r\nContent-Length: %zu\r\n\r\n%s",strlen(body),body);inject(2,req2,strlen(req2));add_client(3);const char *req3="POST /v1/chat/completions HTTP/1.1\r\nHost: test\r\nContent-Length: 2\r\n\r\n{}";inject(3,req3,strlen(req3));for(int i=0;i<8;i++)network_pump();assert(strstr(wire[1],"\"busy\"")&&strstr(wire[2],"503")&&strstr(wire[3],"400"));assert(text[h->msg[2].offset]=='n');used[3]=0;wire[3][0]=0;}
 assert(sink(opaque,"い",3));*r=(struct inference_result){5,2,0};return 1;}
static U mock_bpe(const char *p,U n,unsigned *out,U cap){assert(n<=cap);for(U i=0;i<n;i++)out[i]=(unsigned char)p[i];return n;}
static int collect(void *ctx,const char *s,unsigned n){struct http_writer *w=ctx;http_write(w,s,n);return !w->failed;}
int main(void){
 char text[256],utf[32];struct chat_history h;const char *j="[{\"role\":\"user\",\"content\":\"A\"},{\"role\":\"assistant\",\"content\":\"B\"},{\"role\":\"user\",\"content\":\"next\"}]";assert(chat_history_parse(j,strlen(j),text,sizeof text,&h));
 unsigned ids[64];int n=qwen_history_tokens(&h,text,ids,64,mock_bpe);assert(n==28&&ids[0]==151644&&ids[1]==872&&ids[3]=='A'&&ids[7]==77091&&ids[8]==198&&ids[9]=='B'&&ids[n-4]==151667);assert(qwen_history_tokens(&h,text,ids,8,mock_bpe)<0);
 GTMessage gm[3];for(unsigned i=0;i<h.count;i++)gm[i]=(GTMessage){h.msg[i].role,(unsigned char*)text+h.msg[i].offset,h.msg[i].length};unsigned char rendered[256];n=gt_chat_render(gm,3,1,rendered,sizeof rendered);assert(n>0);rendered[n]=0;assert(!strcmp((char*)rendered,"<bos><start_of_turn>user\nA<end_of_turn>\n<start_of_turn>model\nB<end_of_turn>\n<start_of_turn>user\nnext<end_of_turn>\n<start_of_turn>model\n"));
 struct http_writer w={utf,sizeof utf,0,0};struct inference_utf8 u={.sink=collect,.ctx=&w};assert(inference_bytes(&u,(unsigned char*)"\xe3",1)&&w.n==0);assert(inference_bytes(&u,(unsigned char*)"\x81\x82",2)&&w.n==3);assert(inference_bytes(&u,(unsigned char*)"\xf0",1)&&w.n==3);assert(inference_flush(&u,1)&&w.n==6&&!memcmp(utf,"あ\xef\xbf\xbd",6));
 puts("PASS: Qwen history framing (mock BPE), Gemma actual renderer, UTF-8 split and replacement");
 runtime_config=config_defaults();runtime_config.network=runtime_config.web=1;shared_api=(struct web_api){.model="test",.max_tokens=16};backend=(struct inference_backend){0,run_model};net_hz=1000000;net_origin=0;netlife.active=1;netlife.nic=(struct net_nic){.send=fake_tx,.receive=fake_rx};netsession.cfg=runtime_config;netsession.state=NET_READY;netsession.source=2;netsession.address=(struct dhcp_lease){.ip={10,0,0,1},.mask={255,255,255,0}};net_copy(netsession.mac,server_mac,6);assert(te_init(&endpoint,1,2));endpoint.route=netsession.address;ts_init(&endpoint.server,netsession.address.ip,server_mac,8080);
 char req[1024],body[512];for(unsigned stream=1;;stream--){unsigned i=stream?0:3;add_client(i);int len=snprintf(body,sizeof body,"{\"model\":\"test\",\"messages\":%s,\"max_tokens\":8,\"stream\":%s}",j,stream?"true":"false");int bytes=snprintf(req,sizeof req,"POST /v1/chat/completions HTTP/1.1\r\nHost: test\r\nContent-Length: %d\r\n\r\n%s",len,body);inject(i,req,20);network_service();assert(!used[i]);inject(i,req+20,bytes-20);network_service();assert(!shared_api.busy);assert(strstr(wire[i],"HTTP/1.1 200 OK"));if(stream){assert(strstr(wire[i],"text/event-stream")&&strstr(wire[i],"[DONE]")&&strstr(wire[i],"\"finish_reason\":\"stop\""));}else{char *p=strstr(wire[i],"\r\n\r\n");assert(p&&json_validate(p+4,strlen(p+4))&&strstr(p,"あい")&&strstr(p,"\"total_tokens\":7"));break;}}
 assert(calls==2);puts("PASS: actual BSP HTTP dispatch + TCP ACK pump using synthetic NIC and mock model; live SSE before next callback, health/busy, nonstream JSON usage");
 struct http_slot slot={0};struct http_request r;add_client(0);assert(!http_slot_read(&slot,&endpoint.server,0,1,&r));assert(http_slot_read(&slot,&endpoint.server,0,30001,&r)==-408);slot.live=0;add_client(0);const char *two="GET / HTTP/1.1\r\nHost:x\r\n\r\nextra";inject(0,two,strlen(two));assert(http_slot_read(&slot,&endpoint.server,0,2,&r)==-400);
 puts("PASS: HTTP request deadline and trailing bytes rejection");return 0;
}
