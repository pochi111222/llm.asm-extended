#include <assert.h>
#include <stdio.h>
#include "../04-uefi-loader/net/tcp_conn.h"
int main(void){struct tcp_table t={0};struct tcp_reply r;unsigned char ip[]={192,168,1,2};struct net_tcp_view v={.src=ip,.sport=1234,.dport=8080,.seq=~0U,.flags=2};
assert(tcp_control(&t,&v,8080,~0U,0,&r)&&r.flags==18&&r.ack==0);assert(tcp_control(&t,&v,8080,123,1,&r)&&r.seq==~0U);v.flags=16;v.seq=0;v.ack=1;assert(!tcp_control(&t,&v,8080,0,2,&r)&&t.slot[0].state==TCP_SYN_RCVD);v.ack=0;assert(!tcp_control(&t,&v,8080,0,3,&r)&&t.slot[0].state==TCP_ESTABLISHED);v.flags=17;assert(tcp_control(&t,&v,8080,0,4,&r)&&r.ack==1);assert(tcp_close(&t.slot[0],5,&r)&&r.flags==17);v.flags=16;v.seq=1;v.ack=1;assert(!tcp_control(&t,&v,8080,0,6,&r)&&!t.slot[0].state);
v.flags=2;for(unsigned i=0;i<4;i++){v.sport=100+i;assert(tcp_control(&t,&v,8080,10,7,&r));}v.sport=200;assert(!tcp_control(&t,&v,8080,10,8,&r));tcp_expire(&t,15007);assert(tcp_control(&t,&v,8080,10,15008,&r));v.flags=4;v.seq++;assert(!tcp_control(&t,&v,8080,0,15009,&r)&&!t.slot[0].state);puts("PASS: passive handshake, wrap, duplicate SYN, invalid ACK, close, capacity, expiry and RST");}
