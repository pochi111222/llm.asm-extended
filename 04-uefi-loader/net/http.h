#ifndef NET_HTTP_H
#define NET_HTTP_H
/* Bounded HTTP/1.1 request framing; caller retains bytes until complete. */
#define HTTP_HEADER_MAX 4096u
#define HTTP_BODY_MAX 32768u
struct http_request {unsigned method,target,target_len,body,length,consumed;};
static inline int http_eq(const char *p,unsigned n,const char *s){unsigned i=0;while(s[i]&&i<n){unsigned a=(unsigned char)p[i],b=(unsigned char)s[i];if(a>='A'&&a<='Z')a+=32;if(b>='A'&&b<='Z')b+=32;if(a!=b)return 0;i++;}return i==n&&!s[i];}
static inline int http_token(unsigned c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_';}
/* 1 complete, 0 incomplete, negative HTTP status on rejection. */
static inline int http_parse(const char *p,unsigned n,struct http_request *r){
 unsigned e=0,i=0,j,k,h=0,cl=0,seen=0,host=0;struct http_request q={0};
 if(!p||!r)return -400;
 while(e+3<n&&e<HTTP_HEADER_MAX){if(p[e]=='\r'&&p[e+1]=='\n'&&p[e+2]=='\r'&&p[e+3]=='\n'){h=e+4;break;}e++;}
 if(!h)return n>=HTTP_HEADER_MAX?-431:0;
 if(h>HTTP_HEADER_MAX)return -431;
 while(i<e&&p[i]!=' ')i++;
 if(i==3&&p[0]=='G'&&p[1]=='E'&&p[2]=='T')q.method=1;
 else if(i==4&&p[0]=='P'&&p[1]=='O'&&p[2]=='S'&&p[3]=='T')q.method=2;else return -405;
 q.target=++i;while(i<e&&p[i]!=' '){if((unsigned char)p[i]<33||(unsigned char)p[i]>126)return -400;i++;}q.target_len=i-q.target;
 if(!q.target_len||p[q.target]!='/'||i+11>h||!http_eq(p+i+1,8,"HTTP/1.1")||p[i+9]!='\r'||p[i+10]!='\n')return -400;
 i+=11;
 while(i<e){j=i;while(i<e&&http_token((unsigned char)p[i]))i++;if(i==j||p[i]!=':')return -400;k=i++;while(i<e&&(p[i]==' '||p[i]=='\t'))i++;unsigned v=i;while(i<h&&p[i]!='\r'){unsigned c=(unsigned char)p[i];if((c<32&&c!=9)||c==127)return -400;i++;}if(i+1>=h||p[i+1]!='\n')return -400;unsigned z=i;while(z>v&&(p[z-1]==' '||p[z-1]=='\t'))z--;
 if(http_eq(p+j,k-j,"transfer-encoding")||http_eq(p+j,k-j,"expect"))return -501;
 if(http_eq(p+j,k-j,"host")){if(host++||z==v)return -400;}
 if(http_eq(p+j,k-j,"content-length")){if(seen++||v==z)return -400;for(unsigned a=v;a<z;a++){if(p[a]<'0'||p[a]>'9')return -400;unsigned d=p[a]-'0';if(cl>(HTTP_BODY_MAX-d)/10)return -413;cl=cl*10+d;}}
 i+=2;}
 if(!host|| (q.method==1&&cl))return -400;
 if(q.method==2&&!seen)return -411;
 if(n-h<cl)return 0;
 q.body=h;q.length=cl;q.consumed=h+cl;*r=q;return 1;
}
struct http_writer {char *p;unsigned cap,n;int failed;};
static inline void http_write(struct http_writer *w,const char *p,unsigned n){if(w->failed||n>w->cap-w->n){w->failed=1;return;}for(unsigned i=0;i<n;i++)w->p[w->n++]=p[i];}
static inline void http_str(struct http_writer *w,const char *p){unsigned n=0;while(p[n])n++;http_write(w,p,n);}
static inline void http_uint(struct http_writer *w,unsigned n){char b[10];unsigned i=0;do{b[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)http_write(w,b+--i,1);}
/* reason and type must be trusted constants. Body is supplied separately. */
static inline unsigned http_response(char *p,unsigned cap,unsigned status,const char *reason,const char *type,unsigned length){struct http_writer w={p,cap,0,0};http_str(&w,"HTTP/1.1 ");http_uint(&w,status);http_str(&w," ");http_str(&w,reason);http_str(&w,"\r\nContent-Type: ");http_str(&w,type);http_str(&w,"\r\nContent-Length: ");http_uint(&w,length);http_str(&w,"\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n\r\n");return w.failed?0:w.n;}
#endif
