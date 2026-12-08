#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../04-uefi-loader/boot_config.h"
static void offer(ConfigSources *s,unsigned p,unsigned state){
 char valid[4097]="[Runtime]\nContextSize=1024\nCores=2\n";
 char ext[4097]="[Runtime]\nContextSize=512\n";
 char invalid[]="[Runtime]\nCores=4\n[Web]\nPort=99999";
 char nul[]={'x',0,'x',0};
 char *v=p?ext:valid;
 switch(state){
 case 0:break;
 case 1:config_offer(s,p,v,strlen(v),1);break;
 case 2:config_offer(s,p,invalid,strlen(invalid),1);break;
 case 3:config_offer(s,p,v,strlen(v),1);config_offer(s,p,invalid,strlen(invalid),1);break;
 case 4:config_offer(s,p,v,strlen(v),1);config_offer(s,p,v,0,1);break;
 case 5:config_offer(s,p,v,4097,1);break;
 case 6:config_offer(s,p,v,10,0);break;
 case 7:config_offer(s,p,nul,3,1);break;
 }
}
int main(void){
 for(unsigned i=0;i<8;i++)for(unsigned e=0;e<8;e++)for(unsigned order=0;order<2;order++){
 ConfigSources s;BootConfig c;config_sources_init(&s);
 if(order){offer(&s,1,e);offer(&s,0,i);}else{offer(&s,0,i);offer(&s,1,e);}
 unsigned expected=e==1?CONFIG_EXTERNAL:i==1?CONFIG_ISO:CONFIG_DEFAULTS;
 assert(config_resolve(&s,&c)==expected);
 assert(c.context==(e==1?512:i==1?1024:2048));
 assert(c.cores==(e!=1&&i==1?2:1));assert(c.max_tokens==1024&&c.port==8080);
 assert(s.bad[0]==(i>=2)&&s.bad[1]==(e>=2));
 }
 puts("PASS: 128 configuration source combinations (including reversed enumeration)");
 ConfigSources s;BootConfig c;char buf[4097];memset(buf,' ',4096);config_sources_init(&s);config_offer(&s,1,buf,4096,1);assert(config_resolve(&s,&c)==CONFIG_EXTERNAL);puts("PASS: 4096-byte boundary");
}
