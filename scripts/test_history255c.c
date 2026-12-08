#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "../04-uefi-loader/net/chat_history.h"
int main(void){char buf[128];struct chat_history h={0};const char *s="[{\"role\":\"system\",\"content\":\"rules\"},{\"content\":\"日本語\",\"role\":\"user\"},{\"role\":\"assistant\",\"content\":\"ok\"},{\"role\":\"user\",\"content\":\"next\"}]";assert(chat_history_parse(s,strlen(s),buf,sizeof buf,&h));assert(h.count==4&&h.used==20&&h.msg[1].length==9);assert(!memcmp(buf+h.msg[1].offset,"日本語",9));assert(!chat_history_parse(s,strlen(s),buf,19,&h));assert(h.count==4);const char *bad[]={"[]","[{\"role\":\"assistant\",\"content\":\"x\"}]","[{\"role\":\"user\",\"role\":\"user\",\"content\":\"x\"}]","[{\"role\":\"user\",\"content\":\"\\u0000\"}]"};for(unsigned i=0;i<sizeof bad/sizeof *bad;i++)assert(!chat_history_parse(bad[i],strlen(bad[i]),buf,sizeof buf,&h));puts("PASS: structured history, UTF-8, role order, duplicate and capacity rejection");}
