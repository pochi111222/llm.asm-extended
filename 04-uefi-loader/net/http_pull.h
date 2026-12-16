#ifndef BM19_HTTP_PULL_H
#define BM19_HTTP_PULL_H
#include "tcp.h"
/* BSP-owned, one HTTP/1.0 connection at a time. Fixed Content-Length,
 * no redirects, chunking, DNS or off-path packets. TCP replays are not copied. */
enum hp_state { HP_IDLE, HP_SYN, HP_RECV, HP_DONE, HP_FAIL };
struct http_pull {
 enum hp_state state;
 unsigned char mac[6],peer_mac[6],ip[4],peer_ip[4];
 unsigned port,peer_port,iss,snd,rcv,request_n,request_acked,tries,hn,header_ok;
 unsigned long long retry,progress,bytes,got,hash;
 unsigned char *dst;
 unsigned char request[512],header[4096];
};
static inline int hp_lit(const unsigned char *p,unsigned n,const char *s){
 unsigned k=0;while(s[k]){if(k==n)return 0;unsigned a=p[k],b=(unsigned char)s[k];if(a>='A'&&a<='Z')a+=32;if(b>='A'&&b<='Z')b+=32;if(a!=b)return 0;k++;}return k==n;
}
static inline int hp_header(struct http_pull *c){
 unsigned n=c->hn,i=0;const unsigned char *p=c->header;
 while(i+1<n&&!(p[i]=='\r'&&p[i+1]=='\n'))i++;
 if(i<12||i+1>=n||(!hp_lit(p,8,"HTTP/1.0")&&!hp_lit(p,8,"HTTP/1.1"))||p[8]!=' '||p[9]!='2'||p[10]!='0'||p[11]!='0'||(i>12&&p[12]!=' '))return 0;
 unsigned length_seen=0;i+=2;
 while(i+1<n){
  unsigned a=i;while(i+1<n&&!(p[i]=='\r'&&p[i+1]=='\n'))i++;
  if(i+1>=n)return 0;
  if(i==a)return i+2==n&&length_seen;
  unsigned k=a;while(k<i&&p[k]!=':')k++;if(k==a||k==i)return 0;
  if(hp_lit(p+a,k-a,"transfer-encoding"))return 0;
  if(hp_lit(p+a,k-a,"content-length")){
   if(length_seen++)return 0;
   unsigned j=k+1;while(j<i&&(p[j]==' '||p[j]=='\t'))j++;
   unsigned long long v=0;unsigned digits=0;
   while(j<i&&p[j]>='0'&&p[j]<='9'){
    if(v>(~0ULL-(p[j]-'0'))/10)return 0;
    v=v*10+(p[j++]-'0');digits++;
   }
   while(j<i&&(p[j]==' '||p[j]=='\t'))j++;
   if(!digits||j!=i||v!=c->bytes)return 0;
  }
  i+=2;
 }
 return 0;
}
static inline int hp_feed(struct http_pull *c,const unsigned char *p,unsigned n){
 while(n&&!c->header_ok){
  if(c->hn==sizeof(c->header))return 0;
  c->header[c->hn++]=*p++;n--;
  unsigned i=c->hn;
  if(i>=4&&c->header[i-4]=='\r'&&c->header[i-3]=='\n'&&c->header[i-2]=='\r'&&c->header[i-1]=='\n'){
   if(!hp_header(c))return 0;
   c->header_ok=1;
  }
 }
 if(n>c->bytes-c->got)return 0;
 for(unsigned i=0;i<n;i++){unsigned char b=p[i];c->dst[c->got++]=b;c->hash=(c->hash^b)*1099511628211ULL;}
 return 1;
}
static inline unsigned hp_wire(struct http_pull *c,unsigned char *out,unsigned cap,unsigned seq,unsigned ack,unsigned flags,const unsigned char *data,unsigned n){
 return net_tcp_build(out,cap,c->mac,c->peer_mac,c->ip,c->peer_ip,c->port,c->peer_port,seq,ack,flags,16384,data,n);
}
static inline unsigned hp_syn(struct http_pull *c,unsigned char *out,unsigned cap){
 unsigned n=hp_wire(c,out,cap,c->iss,0,2,0,0);if(n<60)return 0;
 /* Advertise standard Ethernet MSS without adding options to ordinary packets. */
 unsigned char *ip=out+14,*t=ip+20;
 t[12]=0x60;t[20]=2;t[21]=4;net_put16(t+22,1460);
 net_put16(ip+2,44);net_put16(ip+10,0);net_put16(ip+10,net_checksum(ip,20));
 net_put16(t+16,0);net_put16(t+16,net_tcp_sum(ip,t,24));return n;
}
static inline unsigned hp_request(struct http_pull *c,unsigned char *out,unsigned cap){
 return hp_wire(c,out,cap,c->iss+1,c->rcv,0x18,c->request,c->request_n);
}
static inline unsigned hp_poll(struct http_pull *c,unsigned long long now,unsigned char *out,unsigned cap){
 if((c->state!=HP_SYN&&(c->state!=HP_RECV||c->request_acked))||now<c->retry)return 0;
 if(c->tries++>=8){c->state=HP_FAIL;return 0;}
 c->retry=now+1000;
 return c->state==HP_SYN?hp_syn(c,out,cap):hp_request(c,out,cap);
}
/* Return 1 if this frame belongs to the active client, including invalid
 * sequence numbers that are dropped or duplicate-acked. */
static inline int hp_rx(struct http_pull *c,const unsigned char *in,unsigned n,unsigned long long now,unsigned char *out,unsigned cap,unsigned *reply){
 struct net_tcp_view v;*reply=0;
 if((c->state!=HP_SYN&&c->state!=HP_RECV)||!net_tcp_parse(in,n,&v)||v.sport!=c->peer_port||v.dport!=c->port||
    !net_equal(in,c->mac,6)||!net_equal(in+6,c->peer_mac,6)||!net_equal(v.src,c->peer_ip,4)||!net_equal(v.dst,c->ip,4))return 0;
 if(c->state==HP_SYN){
  if((v.flags&4)&&v.ack==c->iss+1){c->state=HP_FAIL;return 1;}
  if(v.flags!=0x12||v.length||v.ack!=c->iss+1)return 1;
  c->rcv=v.seq+1;c->state=HP_RECV;c->snd=c->iss+1+c->request_n;c->tries=0;c->retry=now+1000;c->progress=now;
  *reply=hp_request(c,out,cap);return 1;
 }
 if(v.flags&4){if(v.seq==c->rcv)c->state=HP_FAIL;return 1;}
 if(v.flags==0x12&&v.seq+1==c->rcv&&!c->request_acked){*reply=hp_request(c,out,cap);return 1;}
 if(!(v.flags&16)||(v.flags&2)||v.ack!=c->snd)return 1;
 c->request_acked=1;
 if(v.seq!=c->rcv){if(v.length||(v.flags&1))*reply=hp_wire(c,out,cap,c->snd,c->rcv,16,0,0);return 1;}
 if(v.length){
  if(!hp_feed(c,v.payload,v.length)){c->state=HP_FAIL;return 1;}
  c->rcv+=v.length;c->progress=now;
 }
 if(v.flags&1)c->rcv++;
 if(c->header_ok&&c->got==c->bytes)c->state=HP_DONE;
 else if(v.flags&1)c->state=HP_FAIL;
 if(v.length||(v.flags&1))*reply=hp_wire(c,out,cap,c->snd,c->rcv,16,0,0);
 return 1;
}
#endif
