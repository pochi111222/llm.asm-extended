#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../04-uefi-loader/net/tcp_server.h"
#include "../04-uefi-loader/net/web_api.h"
static struct tcp_server t;
static unsigned char mac[]={2,1,2,3,4,5},peer[]={2,6,7,8,9,10},ip[]={192,168,1,42},src[]={192,168,1,1};
static unsigned char f[NET_FRAME_MAX],out[NET_FRAME_MAX];
int main(void){
 ts_init(&t,ip,mac,8080);
 for(unsigned i=0;i<TS_WAIT_COUNT;i++){
  struct ts_slot *p=t.slot;*p=(struct ts_slot){.phase=TS_WAIT,.timer=120000};p->c.port=1000+i;p->c.snd=101;p->c.rcv=51;net_copy(p->c.peer,src,4);net_copy(p->mac,peer,6);
  ts_wait_collect(&t,10);assert(p->phase==TS_FREE);
 }
 assert(TS_WAIT_COUNT>=512);
 for(unsigned i=0;i<TCP_CONN_COUNT;i++)t.slot[i].phase=TS_WAIT,t.slot[i].timer=120000;
 ts_wait_collect(&t,11);for(unsigned i=0;i<TCP_CONN_COUNT;i++)assert(t.slot[i].phase==TS_WAIT);
 unsigned n=net_tcp_build(f,sizeof f,peer,mac,src,ip,6000,8080,60,0,2,4096,0,0);
 assert(!ts_receive(&t,f,n,99,12,out,sizeof out)&&t.admission_full==1);
 ts_wait_collect(&t,120000);assert(ts_receive(&t,f,n,99,120001,out,sizeof out));
 puts("PASS: 512 TCP tombstones, bounded saturation, admission counter, expiry and new SYN");
 struct web_api api={.model="qwen3-1.7b",.max_tokens=64};char scratch[256];
 const char *good="{\"model\":\"qwen3-1.7b\",\"messages\":[{\"role\":\"user\",\"content\":\"hello\"}]}";
 const char *bad="{\"model\":\"invalid\",\"messages\":[{\"role\":\"user\",\"content\":\"hello\"}]}";
 assert(web_try_lock(&api));assert(web_busy_chat_status(&api,good,strlen(good),scratch,sizeof scratch)==503);assert(web_busy_chat_status(&api,bad,strlen(bad),scratch,sizeof scratch)==400);assert(web_busy_chat_status(&api,"{",1,scratch,sizeof scratch)==400);assert(api.busy==1);web_unlock(&api);assert(!api.busy);assert(web_try_lock(&api));web_fault(&api);web_unlock(&api);assert(api.busy==2);
 puts("PASS: valid busy 503, invalid 400, lock preserved, fault latch preserved");return 0;
}
