/* STEP201A: experimental read-only HTTP stream using UEFI Boot Services.
 * Only one IPv4 NIC, one outstanding token, Content-Length, HTTP 200.
 * No firmware pointers or open HTTP children cross ExitBootServices. */
#define BM_HTTP_NOT_READY 0x8000000000000006ULL
#define BM_HTTP_NO_MAPPING 0x8000000000000011ULL
#define BM_HTTP_OK 3U /* EFI_HTTP_STATUS_CODE: HTTP_STATUS_200_OK */
typedef struct BM_HTTP BM_HTTP;
typedef struct BM_BIND BM_BIND;
struct BM_BIND { S (EFIAPI *create)(BM_BIND*,P*); S (EFIAPI *destroy)(BM_BIND*,P); };
typedef struct { unsigned char use_default,ip[4],mask[4]; unsigned short port; } BM_HTTP_IP4;
typedef struct { unsigned version,timeout; unsigned char ipv6; BM_HTTP_IP4 *access; } BM_HTTP_CONFIG;
typedef struct { unsigned method; C *url; } BM_HTTP_REQUEST;
typedef struct { unsigned status; } BM_HTTP_RESPONSE;
typedef struct { char *name,*value; } BM_HTTP_HEADER;
typedef struct { P data; U count; BM_HTTP_HEADER *headers; U length; P body; } BM_HTTP_MESSAGE;
typedef struct { P event; S status; BM_HTTP_MESSAGE *message; } BM_HTTP_TOKEN;
struct BM_HTTP { P mode; S (EFIAPI *configure)(BM_HTTP*,BM_HTTP_CONFIG*); S (EFIAPI *request)(BM_HTTP*,BM_HTTP_TOKEN*); S (EFIAPI *cancel)(BM_HTTP*,BM_HTTP_TOKEN*); S (EFIAPI *response)(BM_HTTP*,BM_HTTP_TOKEN*); S (EFIAPI *poll)(BM_HTTP*); };
_Static_assert(sizeof(BM_HTTP_IP4)==12 && __builtin_offsetof(BM_HTTP_IP4,port)==10,"HTTP IPv4 ABI");
_Static_assert(sizeof(BM_HTTP_CONFIG)==24 && __builtin_offsetof(BM_HTTP_CONFIG,access)==16,"HTTP config ABI");
_Static_assert(sizeof(BM_HTTP_MESSAGE)==40 && sizeof(BM_HTTP_TOKEN)==24,"HTTP token ABI");
static GUID bm_http_binding={0xbdc8e6af,0xd9bc,0x4379,{0xa7,0x2a,0xe0,0xc4,0xe7,0x5d,0xae,0x1c}};
static GUID bm_http_guid={0x7a59b29b,0x910b,0x4171,{0x82,0x42,0xa8,0x5a,0x0d,0xf2,0x5b,0x5b}};
typedef struct { BS *bs; BM_BIND *binding; P child; BM_HTTP *http; U size,left; } BM_REMOTE;
/* EFI_IP4_CONFIG2_PROTOCOL on the same NIC as HTTP service binding. */
typedef struct BM_IP4CFG BM_IP4CFG;
struct BM_IP4CFG { S (EFIAPI *set)(BM_IP4CFG*,unsigned,U,P); S (EFIAPI *get)(BM_IP4CFG*,unsigned,U*,P); P reg,unreg; };
typedef struct { C name[32]; unsigned char iftype; unsigned hwsize; unsigned char hwaddr[32],ip[4],mask[4]; unsigned routebytes; P routes; } BM_IP4INFO;
_Static_assert(__builtin_offsetof(BM_IP4INFO,ip)==104 && __builtin_offsetof(BM_IP4INFO,mask)==108 && sizeof(BM_IP4INFO)==128,"IP4 Config2 ABI");
static GUID bm_ip4cfg_guid={0x5b446ed1,0xe30b,0x4faa,{0x87,0x1a,0x36,0x54,0xec,0xa3,0x60,0x80}};
static U bm_ip4_number(const unsigned char *a){return ((U)a[0]<<24)|((U)a[1]<<16)|((U)a[2]<<8)|a[3];}
/* Only accept a real, on-link address for this isolated lab server. */
static int bm_ip4_address(BM_IP4CFG *p,BM_HTTP_IP4 *ap,S *status){
 static union { BM_IP4INFO info; unsigned char storage[4096]; } data;
 U n=sizeof(data);*status=p->get(p,0,&n,&data);
 if(*status||n<112||n>sizeof(data))return 0;
 U ip=bm_ip4_number(data.info.ip),mask=bm_ip4_number(data.info.mask),server=0xc0a8be01ULL;
 U host=(~mask)&0xffffffffULL;
 if(!ip||!mask||(host&(host+1))||ip==server||(ip&mask)!=(server&mask)||!(ip&host)||(ip&host)==host)return 0;
 for(unsigned i=0;i<4;i++){ap->ip[i]=data.info.ip[i];ap->mask[i]=data.info.mask[i];}
 ap->use_default=0;ap->port=0;return 1;
}
static int bm_ip4_prepare(BS *bs,P nic,BM_HTTP_IP4 *ap){
 BM_IP4CFG *p=0;S rc=bs->handle(nic,&bm_ip4cfg_guid,(P*)&p);
 field("[ip4] Config2 protocol: ",rc);if(rc||!p)return 0;
 S state=0;
 if(!bm_ip4_address(p,ap,&state)){
  field("[ip4] initial InterfaceInfo: ",state);
  unsigned policy=0;U n=sizeof(policy);rc=p->get(p,1,&n,&policy);
  field("[ip4] GetPolicy: ",rc);field("[ip4] policy: ",policy);
  if(rc||n!=sizeof(policy))return 0;
  if(policy!=1){policy=1;rc=p->set(p,1,sizeof(policy),&policy);field("[ip4] SetPolicy DHCP: ",rc);}
  msg("[ip4] waiting for DHCP address\r\n");
  int ready=0;
  for(unsigned i=0;i<450;i++){
   if(bm_ip4_address(p,ap,&state)){ready=1;break;}
   if(bs->stall(100000))break;
  }
  if(!ready){field("[ip4] final InterfaceInfo: ",state);msg("[FAIL] IPv4 mapping unavailable\r\n");return 0;}
 }
 field("[ip4] StationAddress: ",bm_ip4_number(ap->ip));field("[ip4] SubnetMask: ",bm_ip4_number(ap->mask));
 msg("[PASS] IPv4 mapping ready (explicit station address)\r\n");return 1;
}
static int bm_http_eq(const char *a,const char *b){
 if(!a||!b)return 0;
 while(*a&&*b){unsigned x=(unsigned char)*a++,y=(unsigned char)*b++;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return 0;}return *a==*b;
}
static int bm_http_num(const char *s,U *v){
 U n=0;unsigned k=0;if(!s)return 0;while(*s==' '||*s=='\t')s++;
 while(*s>='0'&&*s<='9'){if(++k>12||n>(~0ULL-9)/10)return 0;n=n*10+*s++-'0';}
 while(*s==' '||*s=='\t')s++;if(*s||!k)return 0;*v=n;return 1;
}
/* If cancellation cannot be confirmed, stop rather than return a live stack
 * token to firmware or hand an active NIC to the independent kernel. */
static void bm_http_fatal(void){msg("[FAIL] HTTP token cancellation/cleanup; power off VM\r\n");for(;;)idle();}
/* HTTP completion is an EVT_NOTIFY_SIGNAL event at TPL_CALLBACK. Do not
 * use CheckEvent on notify-signal events; the callback owns completion. */
static void EFIAPI bm_http_notify(P event,P context){(void)event;*(volatile unsigned*)context=1;}
static int bm_http_call(BM_REMOTE *r,BM_HTTP_MESSAGE *m,int response){
 BS *bs=r->bs;BM_HTTP_TOKEN t={0,BM_HTTP_NOT_READY,m};
 volatile unsigned done=0;
 S rc=bs->create_event(0x200,8,(P)bm_http_notify,(P)&done,&t.event);if(rc){field("[http] CreateEvent: ",rc);return 0;}
 /* A request rejected with NO_MAPPING was not queued. Give firmware a
  * bounded opportunity to finish IP configuration before trying again. */
 for(unsigned i=0;;i++){
  rc=response?r->http->response(r->http,&t):r->http->request(r->http,&t);
  if(response||rc!=BM_HTTP_NO_MAPPING||i>=100)break;
  if(!i)msg("[http] NO_MAPPING; retrying request\r\n");
  (void)r->http->poll(r->http);if(bs->stall(100000))break;
 }
 if(rc){field(response?"[http] Response queue: ":"[http] Request queue: ",rc);if(bs->close_event(t.event))bm_http_fatal();return 0;}
 for(unsigned i=0;!done&&i<60000;i++){
  (void)r->http->poll(r->http);if(done)break;
  if(bs->stall(1000))break;
 }
 if(!done){
  msg("[http] token deadline; cancel\r\n");(void)r->http->cancel(r->http,&t);
  for(unsigned i=0;!done&&i<2000;i++){(void)r->http->poll(r->http);if(!done)bs->stall(1000);}
  if(!done)bm_http_fatal();
  if(bs->close_event(t.event))bm_http_fatal();return 0;
 }
 if(bs->close_event(t.event))bm_http_fatal();
 if(t.status){field(response?"[http] Response status: ":"[http] Request status: ",t.status);return 0;}return 1;
}
static void bm_http_headers_free(BS *bs,BM_HTTP_MESSAGE *m){
 if(m->headers){for(U i=0;i<m->count;i++){if(m->headers[i].name)bs->freepool(m->headers[i].name);if(m->headers[i].value)bs->freepool(m->headers[i].value);}bs->freepool(m->headers);}
 m->headers=0;m->count=0;
}
static void bm_remote_close(BM_REMOTE *r){
 if(r->http){S rc=r->http->configure(r->http,0);if(rc){field("[http] reset: ",rc);bm_http_fatal();}r->http=0;}
 if(r->child){S rc=r->binding->destroy(r->binding,r->child);if(rc){field("[http] DestroyChild: ",rc);bm_http_fatal();}r->child=0;}
}
static int bm_remote_open(BS *bs,BM_REMOTE *r,C *url,U limit){
 P *handles=0;U count=0;S rc;*r=(BM_REMOTE){.bs=bs};
 rc=bs->locate(2,&bm_http_binding,0,&count,&handles);field("[http] service locate: ",rc);field("[http] service count: ",count);
 if(rc)return 0;
 if(count!=1){bs->freepool(handles);msg("[http] exactly one HTTP service required\r\n");return 0;}
 P nic=handles[0];rc=bs->handle(nic,&bm_http_binding,(P*)&r->binding);bs->freepool(handles);if(rc||!r->binding)return 0;
 BM_HTTP_IP4 ap={0};if(!bm_ip4_prepare(bs,nic,&ap))return 0;
 rc=r->binding->create(r->binding,&r->child);if(rc){field("[http] CreateChild: ",rc);return 0;}
 BM_HTTP *h=0;rc=bs->handle(r->child,&bm_http_guid,(P*)&h);if(rc||!h)goto fail;
 /* Use the verified DHCP/firmware station address, not UseDefaultAddress. */
 BM_HTTP_CONFIG cfg={.version=1,.timeout=30000,.ipv6=0,.access=&ap};
 rc=h->configure(h,&cfg);field("[http] Configure: ",rc);if(rc)goto fail;r->http=h;
 BM_HTTP_REQUEST req={0,url};BM_HTTP_HEADER headers[]={{"Host",BM19_HTTP_HOST},{"Accept","*/*"},{"Connection","close"}};
 BM_HTTP_MESSAGE m={&req,3,headers,0,0};
 if(!bm_http_call(r,&m,0))goto fail;
 BM_HTTP_RESPONSE response={0};m=(BM_HTTP_MESSAGE){.data=&response};
 int ok=bm_http_call(r,&m,1);field("[http] status enum: ",response.status);
 U size=0;unsigned seen=0;int valid=1;
 if(ok&&response.status==BM_HTTP_OK){
  for(U i=0;i<m.count;i++){
   BM_HTTP_HEADER *x=&m.headers[i];
   if(bm_http_eq(x->name,"Content-Length")){if(++seen!=1||!bm_http_num(x->value,&size))valid=0;}
   if(bm_http_eq(x->name,"Transfer-Encoding")||bm_http_eq(x->name,"Content-Encoding"))valid=0;
  }
 }else valid=0;
 bm_http_headers_free(bs,&m);
 if(!valid||seen!=1||!size||size>limit){msg("[http] rejected status/length/encoding\r\n");goto fail;}
 r->size=r->left=size;field("[http] Content-Length: ",size);return 1;
 fail:bm_remote_close(r);return 0;
}
static int bm_remote_read(BM_REMOTE *r,P dst,U want){
 if(want>r->left)return 0;
 U done=0;while(done<want){
  BM_HTTP_MESSAGE m={.length=want-done,.body=(unsigned char*)dst+done};
  int ok=bm_http_call(r,&m,1);U got=m.length;bm_http_headers_free(r->bs,&m);
  if(!ok||!got||got>want-done){msg("[http] short/failed body\r\n");return 0;}
  done+=got;r->left-=got;
 }return 1;
}
