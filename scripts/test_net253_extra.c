#define main old_main
#include "test_net253.c"
#undef main
int main(void){struct net_tcp_view v;unsigned a;unsigned char x=42;ts_init(&t,ip,mac,8080);assert(rx(10,0,2,0,0,0,0));assert(net_tcp_parse(out,60,&v)&&v.options_len==4&&net_be16(v.options+2)==536);assert(!rx(11,101,16,0,0,0,1));assert(!ts_write(&t,0,&x,1,2,out,sizeof out,&a)&&a==1);assert(!ts_poll(&t,1001,out,sizeof out));assert(ts_poll(&t,1002,out,sizeof out));assert(net_tcp_parse(out,60,&v)&&v.seq==101&&v.flags==24&&v.length==1&&v.payload[0]==42);assert(!rx(11,102,16,10,0,0,1003));assert(ts_write(&t,0,&x,1,1004,out,sizeof out,&a)&&a==1);puts("PASS: advertised MSS, one-byte zero-window probe and reopening");return 0;}
