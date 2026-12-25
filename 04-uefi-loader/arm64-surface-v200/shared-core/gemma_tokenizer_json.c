/* STEP185a: hosted JSON loader. STEP185b will replace libc allocation. */
#include "gemma_tokenizer.h"
/* Freestanding byte operations; no libc dependency. */
static void *gt_copy(void*d,const void*s,size_t n){unsigned char*a=d;const unsigned char*b=s;while(n--)*a++=*b++;return d;}
static void *gt_zero(void*d,int c,size_t n){unsigned char*a=d;while(n--)*a++=(unsigned char)c;return d;}
static int gt_cmp(const void*a,const void*b,size_t n){const unsigned char*x=a,*y=b;while(n--){if(*x!=*y)return *x-*y;x++;y++;}return 0;}
static size_t gt_len(const char*s){size_t n=0;while(s[n])n++;return n;}
static const char *gt_chr(const char*s,int c){for(;;s++){if(*s==c)return s;if(!*s)return 0;}}
#define memcpy gt_copy
#define memset gt_zero
#define memcmp gt_cmp
#define strlen gt_len
#define strchr gt_chr
static void *arena_take(unsigned char **p,size_t *left,size_t n){size_t pad=(size_t)(-(uintptr_t)*p)&63u;if(pad>*left||n>*left-pad)return 0;void*r=*p+pad;*p+=pad+n;*left-=pad+n;memset(r,0,n);return r;}
size_t gt_json_arena_bytes(size_t len){if(!len||len>64u*1024*1024)return 0;return len+262145u*(sizeof(GTToken)+sizeof(uint32_t))+(1u<<20)*(sizeof(uint32_t)+sizeof(GTMerge))+5u*63u;}

typedef struct { const unsigned char *p,*end; int bad; } J;
static void ws(J*j){while(j->p<j->end&&strchr(" \r\n\t",*j->p)&&*j->p)j->p++;}
static int take(J*j,int c){ws(j);if(j->p<j->end&&*j->p==c){j->p++;return 1;}return 0;}
static int need(J*j,int c){if(take(j,c))return 1;j->bad=1;return 0;}
static int hex(J*j){int v=0;for(int i=0;i<4;i++){if(j->p==j->end)return -1;int c=*j->p++,d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;if(d<0)return -1;v=v*16+d;}return v;}
static int str(J*j,unsigned char*b,size_t cap,size_t*n){*n=0;if(!need(j,'"'))return 0;while(j->p<j->end){unsigned c=*j->p++;if(c=='"')return 1;unsigned char a[4];size_t k=1;a[0]=c;if(c=='\\'){if(j->p==j->end)break;c=*j->p++;switch(c){case '"':case '\\':case '/':a[0]=c;break;case 'b':a[0]=8;break;case 'f':a[0]=12;break;case 'n':a[0]=10;break;case 'r':a[0]=13;break;case 't':a[0]=9;break;case 'u':{int v=hex(j);if(v<0)goto fail;if(v>=0xd800&&v<=0xdbff){if(!need(j,'\\')||!need(j,'u'))goto fail;int l=hex(j);if(l<0xdc00||l>0xdfff)goto fail;v=0x10000+((v-0xd800)<<10)+l-0xdc00;}else if(v>=0xdc00&&v<=0xdfff)goto fail;if(v<128)a[0]=v;else if(v<2048){k=2;a[0]=0xc0|(v>>6);a[1]=0x80|(v&63);}else if(v<65536){k=3;a[0]=0xe0|(v>>12);a[1]=0x80|((v>>6)&63);a[2]=0x80|(v&63);}else{k=4;a[0]=0xf0|(v>>18);a[1]=0x80|((v>>12)&63);a[2]=0x80|((v>>6)&63);a[3]=0x80|(v&63);}break;}default:goto fail;}}else if(c<32)goto fail;if(k>cap-*n)goto fail;if(b)memcpy(b+*n,a,k);*n+=k;}fail:j->bad=1;return 0;}
static int skip(J*j,int depth){size_t n;ws(j);if(depth>64||j->p==j->end)return 0;if(*j->p=='"')return str(j,0,SIZE_MAX,&n);int obj=take(j,'{');if(obj||take(j,'[')){int end=obj?'}':']';if(take(j,end))return 1;do{if(obj&&(!str(j,0,SIZE_MAX,&n)||!need(j,':')))return 0;if(!skip(j,depth+1))return 0;}while(take(j,','));return need(j,end);}const unsigned char*p=j->p;while(j->p<j->end&&!strchr(",]} \r\n\t",*j->p))j->p++;return j->p>p;}
static int field(J src,const char*name,J*out){unsigned char key[128];size_t n;if(!need(&src,'{'))return 0;do{if(!str(&src,key,sizeof key,&n)||!need(&src,':'))return 0;if(n==strlen(name)&&!memcmp(key,name,n)){*out=src;return 1;}if(!skip(&src,0))return 0;}while(take(&src,','));return 0;}
static int num(J*j,uint32_t*v){ws(j);uint64_t x=0;const unsigned char*p=j->p;while(j->p<j->end&&*j->p>='0'&&*j->p<='9'){x=x*10+*j->p++-'0';if(x>UINT32_MAX)return 0;}*v=x;return j->p>p;}
static int boolean(J j,int*v){ws(&j);if(j.end-j.p>=4&&!memcmp(j.p,"true",4)){*v=1;return 1;}if(j.end-j.p>=5&&!memcmp(j.p,"false",5)){*v=0;return 1;}return 0;}
static uint32_t hs(const unsigned char*p,size_t n){uint32_t h=2166136261u;while(n--)h=(h^*p++)*16777619u;return h;}
static uint32_t find(GT*t,const unsigned char*p,size_t n){uint32_t i=hs(p,n)&(t->hcap-1);while(t->hash[i]){uint32_t v=t->hash[i]-1;GTToken s=t->tokens[v];if(s.len==n&&!memcmp(p,t->pool+s.offset,n))return v;i=(i+1)&(t->hcap-1);}return UINT32_MAX;}
static int insert(GT*t,uint32_t id,const unsigned char*b,size_t n,size_t*used,size_t cap){if(id>=t->count||!n||n>cap-*used||t->tokens[id].len||find(t,b,n)!=UINT32_MAX)return 0;GTToken*ts=(GTToken*)t->tokens;ts[id]=(GTToken){(uint32_t)*used,(uint32_t)n,0};memcpy((void*)(t->pool+*used),b,n);*used+=n;uint32_t i=hs(b,n)&(t->hcap-1);uint32_t*h=(uint32_t*)t->hash;while(h[i])i=(i+1)&(t->hcap-1);h[i]=id+1;return 1;}
int gt_json_init_arena(GT*t,const unsigned char*json,size_t len,void*arena,size_t bytes){memset(t,0,sizeof *t);if(!json||!arena||!gt_json_arena_bytes(len)||bytes<gt_json_arena_bytes(len))return 0;unsigned char *ap=arena;J root={json,json+len,0},model,v,a,m,q;size_t used=0,n,k;unsigned char b[8192],c[8192];uint32_t id,vc=0,rank=0; t->count=262145;t->hcap=t->mcap=1u<<20;t->pool=arena_take(&ap,&bytes,len);t->tokens=arena_take(&ap,&bytes,t->count*sizeof(GTToken));t->hash=arena_take(&ap,&bytes,t->hcap*sizeof(uint32_t));t->merges=arena_take(&ap,&bytes,t->mcap*sizeof(GTMerge));t->added=arena_take(&ap,&bytes,t->count*sizeof(uint32_t));if(!t->pool||!t->tokens||!t->hash||!t->merges||!t->added)goto fail;
if(!field(root,"model",&model)||!field(model,"vocab",&v)||!field(model,"merges",&m)||!field(root,"added_tokens",&a)||!need(&v,'{'))goto fail;
do{if(!str(&v,b,sizeof b,&n)||!need(&v,':')||!num(&v,&id)||id>=262144||!insert(t,id,b,n,&used,len))goto fail;vc++;}while(take(&v,','));if(!need(&v,'}')||vc!=262144||!need(&a,'['))goto fail;
do{J obj=a;int special,flag;if(!field(obj,"id",&q)||!num(&q,&id)||id>=t->count||!field(obj,"content",&q)||!str(&q,b,sizeof b,&n)||!field(obj,"special",&q)||!boolean(q,&special))goto fail;if(!field(obj,"normalized",&q)||!boolean(q,&flag)||flag||!field(obj,"single_word",&q)||!boolean(q,&flag)||flag||!field(obj,"lstrip",&q)||!boolean(q,&flag)||flag||!field(obj,"rstrip",&q)||!boolean(q,&flag)||flag)goto fail;if(t->tokens[id].len){if(find(t,b,n)!=id)goto fail;}else if(!insert(t,id,b,n,&used,len))goto fail;if(t->nadded>=t->count)goto fail;((uint32_t*)t->added)[t->nadded++]=id;((GTToken*)t->tokens)[id].flags=special;if(!skip(&a,0))goto fail;}while(take(&a,','));if(!need(&a,']')||!t->tokens[262144].len||!need(&m,'['))goto fail;
do{if(!need(&m,'[')||!str(&m,b,sizeof b,&n)||!need(&m,',')||!str(&m,c,sizeof c,&k)||!need(&m,']')||k>sizeof b-n)goto fail;uint32_t x=find(t,b,n),y=find(t,c,k);memcpy(b+n,c,k);uint32_t z=find(t,b,n+k);if(x>=262144||y>=262144||z>=262144||rank>=514906)goto fail;uint32_t i=(x*2654435761u^y*2246822519u)&(t->mcap-1);GTMerge*mt=(GTMerge*)t->merges;while(mt[i].rank1)i=(i+1)&(t->mcap-1);mt[i]=(GTMerge){x,y,z,++rank};}while(take(&m,','));if(!need(&m,']')||rank!=514906)goto fail;return 1;
fail:memset(t,0,sizeof *t);return 0;}
