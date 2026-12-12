#ifndef BOOT_CONFIG_H
#define BOOT_CONFIG_H
#include "cpu_limits.h"
/* Fixed-width, pointer-free handoff; no libc dependency. */
typedef struct { unsigned context, cores, max_tokens, auto_select, model, network, dhcp, web, port; unsigned char ip[4], mask[4], gateway[4]; unsigned numeric_backend; } BootConfig;
static inline BootConfig config_defaults(void){return (BootConfig){2048,1,1024,0,0,0,1,0,8080,{0},{0},{0},0};}
static inline int cfg_eq(const char*a,const char*b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static inline char *cfg_trim(char*s){while(*s==' '||*s=='\t')s++;char *e=s;while(*e)e++;while(e>s&&(e[-1]==' '||e[-1]=='\t'))*--e=0;return s;}
static inline int cfg_num(const char*s,unsigned lo,unsigned hi,unsigned*out){unsigned n=0;if(!*s)return 0;while(*s){if(*s<'0'||*s>'9'||n>65535)return 0;n=n*10+*s++-'0';}if(n<lo||n>hi)return 0;*out=n;return 1;}
static inline int cfg_ipv4(const char *s,unsigned char out[4]){
 unsigned char a[4];for(unsigned i=0;i<4;i++){unsigned n=0,k=0;while(*s>='0'&&*s<='9'){if(++k>3)return 0;n=n*10+*s++-'0';}if(!k||n>255)return 0;a[i]=n;if(i<3){if(*s++!='.')return 0;}else if(*s)return 0;}for(unsigned i=0;i<4;i++)out[i]=a[i];return 1;
}
/* Parse atomically. Unknown keys rejected to catch typos. Mutable NUL-terminated input. */
static inline int config_parse(char*s,BootConfig*out){BootConfig c=*out;unsigned section=0;while(*s){char *line=s;while(*s&&*s!='\n'&&*s!='\r')s++;if(*s)*s++=0;line=cfg_trim(line);if(!*line||*line=='#'||*line==';')continue;
 if(*line=='['){section=cfg_eq(line,"[Runtime]")?1:cfg_eq(line,"[Boot]")?2:cfg_eq(line,"[Network]")?3:cfg_eq(line,"[Web]")?4:0;if(!section)return 0;continue;}
 char *v=line;while(*v&&*v!='=')v++;if(!*v)return 0;*v++=0;line=cfg_trim(line);v=cfg_trim(v);
 if(section==1&&cfg_eq(line,"ContextSize")){if(!cfg_num(v,512,2048,&c.context)||c.context%16)return 0;}
 else if(section==1&&cfg_eq(line,"Cores")){if(!cfg_num(v,1,CPU_LIMIT,&c.cores))return 0;}
 else if(section==1&&cfg_eq(line,"MaxTokens")){if(!cfg_num(v,1,1024,&c.max_tokens))return 0;}
 else if(section==1&&cfg_eq(line,"NumericBackend")){if(cfg_eq(v,"FAST"))c.numeric_backend=0;else if(cfg_eq(v,"COMPAT"))c.numeric_backend=1;else return 0;}
 else if(section==2&&cfg_eq(line,"ModelSelect")){if(cfg_eq(v,"AUTO"))c.auto_select=1;else if(cfg_eq(v,"MENU"))c.auto_select=0;else return 0;}
 else if(section==2&&cfg_eq(line,"DefaultModel")){c.model=cfg_eq(v,"AUTO")?0:cfg_eq(v,"QWEN17")?1:cfg_eq(v,"GEMMA270")?2:cfg_eq(v,"GEMMA1B")?3:cfg_eq(v,"GEMMA4B")?4:5;if(c.model==5)return 0;}
 else if(section==3&&cfg_eq(line,"Enabled")){if(!cfg_num(v,0,1,&c.network))return 0;}
 else if(section==3&&cfg_eq(line,"DHCP")){if(!cfg_num(v,0,1,&c.dhcp))return 0;}
 else if(section==3&&cfg_eq(line,"IPAddress")){if(!cfg_ipv4(v,c.ip))return 0;}
 else if(section==3&&cfg_eq(line,"SubnetMask")){if(!cfg_ipv4(v,c.mask))return 0;}
 else if(section==3&&cfg_eq(line,"Gateway")){if(!cfg_ipv4(v,c.gateway))return 0;}
 else if(section==4&&cfg_eq(line,"Enabled")){if(!cfg_num(v,0,1,&c.web))return 0;}
 else if(section==4&&cfg_eq(line,"Port")){if(!cfg_num(v,1,65535,&c.port))return 0;}
 else return 0;
 }*out=c;return 1;}
/* One independent configuration per priority; duplicates invalidate the tier. */
typedef struct { BootConfig configs[2]; unsigned found[2], bad[2]; } ConfigSources;
enum { CONFIG_DEFAULTS, CONFIG_ISO, CONFIG_EXTERNAL };
static inline void config_sources_init(ConfigSources *s){
 *s=(ConfigSources){0}; s->configs[0]=s->configs[1]=config_defaults();
}
/* priority: 0 ISO, 1 external. text is mutable, with room for a terminator. */
static inline void config_offer(ConfigSources *s,unsigned priority,char *text,unsigned long long n,int ok){
 if(s->found[priority])s->bad[priority]=1;
 s->found[priority]=1;
 if(!ok||n>4096){s->bad[priority]=1;return;}
 for(unsigned long long i=0;i<n;i++)if(!text[i]){s->bad[priority]=1;return;}
 text[n]=0;
 if(!config_parse(text,&s->configs[priority]))s->bad[priority]=1;
}
static inline unsigned config_resolve(const ConfigSources *s,BootConfig *out){
 if(s->found[1]&&!s->bad[1]){*out=s->configs[1];return CONFIG_EXTERNAL;}
 if(s->found[0]&&!s->bad[0]){*out=s->configs[0];return CONFIG_ISO;}
 *out=config_defaults();return CONFIG_DEFAULTS;
}
#endif
