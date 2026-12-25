#include "gemma_tokenizer.h"
/* STEP184: no heap or OS calls; lengths include embedded NULs. */
static uint32_t hashstr(const unsigned char *p,size_t n){uint32_t h=2166136261u;while(n--)h=(h^*p++)*16777619u;return h;}
static int eq(const unsigned char*a,const unsigned char*b,size_t n){while(n--)if(*a++!=*b++)return 0;return 1;}
static uint32_t lookup(const GT*t,const unsigned char*p,size_t n){uint32_t i=hashstr(p,n)&(t->hcap-1);for(uint32_t k=0;k<t->hcap;k++,i=(i+1)&(t->hcap-1)){uint32_t v=t->hash[i];if(!v)return UINT32_MAX;v--;if(t->tokens[v].len==n&&eq(p,t->pool+t->tokens[v].offset,n))return v;}return UINT32_MAX;}
static const GTMerge *merge(const GT*t,uint32_t a,uint32_t b){uint32_t i=(a*2654435761u ^ b*2246822519u)&(t->mcap-1);for(uint32_t k=0;k<t->mcap;k++,i=(i+1)&(t->mcap-1)){const GTMerge*m=t->merges+i;if(!m->rank1)return 0;if(m->a==a&&m->b==b)return m;}return 0;}
static unsigned utf8(const unsigned char*p,size_t n){unsigned c=*p,k=c<128?1:c>=194&&c<=223?2:c>=224&&c<=239?3:c>=240&&c<=244?4:0;if(!k||k>n)return 0;for(unsigned i=1;i<k;i++)if((p[i]&192)!=128)return 0;if(k>=3&&((c==224&&p[1]<160)||(c==237&&p[1]>=160)||(c==240&&p[1]<144)||(c==244&&p[1]>=144)))return 0;return k;}
static uint32_t added(const GT*t,const unsigned char*p,size_t n,size_t*len){uint32_t id=UINT32_MAX;*len=0;for(uint32_t i=0;i<t->nadded;i++){uint32_t v=t->added[i];GTToken s=t->tokens[v];if(s.len>*len&&s.len<=n&&eq(p,t->pool+s.offset,s.len)){*len=s.len;id=v;}}return id;}
static int emit(uint32_t*out,size_t cap,size_t*n,uint32_t id){if(*n>=cap)return 0;out[(*n)++]=id;return 1;}
static void bpe(const GT*t,uint32_t*out,size_t start,size_t*n){for(;;){const GTMerge*best=0;size_t at=0;for(size_t i=start;i+1<*n;i++){const GTMerge*m=merge(t,out[i],out[i+1]);if(m&&(!best||m->rank1<best->rank1)){best=m;at=i;}}if(!best)return;out[at]=best->out;for(size_t i=at+1;i+1<*n;i++)out[i]=out[i+1];--*n;}}
int gt_encode(const GT*t,const unsigned char*p,size_t len,uint32_t*out,size_t cap,int bos){size_t n=0,start=0;if(len>16384||cap>2147483647u)return -1;if(bos&&!emit(out,cap,&n,2))return -1;start=n;while(len){size_t al;uint32_t id=added(t,p,len,&al);if(al){bpe(t,out,start,&n);if(!emit(out,cap,&n,id))return -1;p+=al;len-=al;start=n;continue;}unsigned k=utf8(p,len);if(!k)return -2;const unsigned char*ch=p;size_t cn=k;if(*p==32){ch=(const unsigned char*)"\xe2\x96\x81";cn=3;}id=lookup(t,ch,cn);if(id!=UINT32_MAX){if(!emit(out,cap,&n,id))return -1;}else{static const unsigned char hex[]="0123456789ABCDEF";for(size_t j=0;j<cn;j++){unsigned char b[6]={'<','0','x',hex[ch[j]>>4],hex[ch[j]&15],'>'};id=lookup(t,b,6);if(id==UINT32_MAX)return -3;if(!emit(out,cap,&n,id))return -1;}}p+=k;len-=k;}bpe(t,out,start,&n);return (int)n;}
static int byteval(const unsigned char*p,size_t n){if(n!=6||p[0]!='<'||p[1]!='0'||p[2]!='x'||p[5]!='>')return -1;int v=0;for(int i=3;i<5;i++){int c=p[i],d=c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:-1;if(d<0)return -1;v=v*16+d;}return v;}
int gt_decode(const GT*t,const uint32_t*ids,size_t n,unsigned char*out,size_t cap,int skip){size_t w=0;for(size_t i=0;i<n;i++){if(ids[i]>=t->count)return -2;GTToken s=t->tokens[ids[i]];if(skip&&(s.flags&1))continue;const unsigned char*p=t->pool+s.offset;int b=byteval(p,s.len);if(b>=0){if(w==cap)return -1;out[w++]=(unsigned char)b;continue;}for(size_t j=0;j<s.len;){if(w==cap)return -1;if(j+3<=s.len&&eq(p+j,(const unsigned char*)"\xe2\x96\x81",3)){out[w++]=32;j+=3;}else out[w++]=p[j++];}}return w>2147483647u?-1:(int)w;}
int gt_model_safe(const uint32_t*p,size_t n){while(n--)if(*p++>=262144)return 0;return 1;}

/* STEP260: 4B has 262208 embedding rows, not 262208 usable text IDs.
 * Keep legacy v3 policy and NASM argmax unchanged. 4B is text-only. */
static int gt_4b_allowed(uint32_t id){return id<262144&&id!=255999&&id!=256000;}
static int gt_special_is(const GT*t,uint32_t id,const char*s,size_t n){
 return id<t->count&&t->tokens[id].len==n&&(t->tokens[id].flags&1)&&eq(t->pool+t->tokens[id].offset,(const unsigned char*)s,n);
}
int gt_4b_text_profile(const GT*t){
 return t&&t->count==262145&&gt_special_is(t,2,"<bos>",5)&&gt_special_is(t,1,"<eos>",5)&&gt_special_is(t,105,"<start_of_turn>",15)&&gt_special_is(t,106,"<end_of_turn>",13)&&gt_special_is(t,255999,"<start_of_image>",16)&&gt_special_is(t,256000,"<end_of_image>",14)&&gt_special_is(t,262144,"<image_soft_token>",18);
}
int gt_text_safe(const uint32_t*p,size_t n,unsigned vocab){
 if(vocab==262144)return gt_model_safe(p,n);
 if(vocab!=262208)return 0;
 while(n--)if(!gt_4b_allowed(*p++))return 0;
 return 1;
}
/* Caller uses NASM argmax for v3. Full logits remain untouched for trace. */
uint32_t gt_text_argmax(const float*x,unsigned vocab){
 if(!x||vocab!=262208)return UINT32_MAX;
 uint32_t best=UINT32_MAX;float max=0;
 for(uint32_t i=0;i<262144;i++)if(gt_4b_allowed(i)){
  union{float f;uint32_t u;} v={.f=x[i]};if((v.u&0x7f800000u)==0x7f800000u)return UINT32_MAX;
  if(best==UINT32_MAX||x[i]>max){best=i;max=x[i];}
 }
 return best;
}
