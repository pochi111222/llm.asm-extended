#define main old_main
#include "test_net253.c"
#undef main
#include "../04-uefi-loader/hal/x86_64/entropy.h"
int main(void){unsigned a;unsigned char x=42;struct net_tcp_view v;ts_init(&t,ip,mac,8080);assert(rx(10,0,2,0,0,0,0));assert(!rx(11,101,16,0,0,0,1));assert(!ts_write(&t,0,&x,1,2,out,sizeof out,&a)&&a==1);assert(!ts_write(&t,0,&x,1,3,out,sizeof out,&a)&&!a&&t.slot[0].persist);assert(ts_poll(&t,1002,out,sizeof out));assert(!rx(11,101,16,20,0,0,1003));assert(ts_poll(&t,1003,out,sizeof out));assert(net_tcp_parse(out,60,&v)&&v.length==1&&v.seq==101);unsigned long long k0,k1;int ok=hal_entropy128(&k0,&k1);assert(ok?!!(k0|k1):!(k0|k1));printf("PASS: persist survives repeated write, immediate reopening retry; hardware entropy %s\n",ok?"available":"unavailable (fail closed)");return 0;}
