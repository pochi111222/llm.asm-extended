#ifndef NET_WEB_API_H
#define NET_WEB_API_H
#include "json.h"
/* Synchronous application adapter. Caller owns buffers and transport. */
struct web_api {const char *model; unsigned max_tokens; int busy; void *ctx; int (*infer)(void *,const char *,unsigned,unsigned,char *,unsigned,unsigned *);};
static inline int web_equal(const char *p,unsigned n,const char *s){unsigned i=0;while(i<n&&s[i]&&p[i]==s[i])i++;return i==n&&!s[i];}
static inline unsigned web_len(const char *s){unsigned n=0;while(s[n])n++;return n;}
/* Strict object member iterator; input already validated. */
static inline int web_member(const char *p,unsigned n,unsigned *i,char *key,unsigned cap,unsigned *a,unsigned *b){json_ws(p,n,i);if(*i>=n)return -1;if(p[*i]=='}'){++*i;return 0;}struct http_writer w={key,cap,0,0};if(!json_string(p,n,i,&w)||w.n>=cap)return -1;for(unsigned j=0;j<w.n;j++)if(!key[j])return -1;key[w.n]=0;json_ws(p,n,i);if(*i>=n||p[(*i)++]!=':')return -1;json_ws(p,n,i);*a=*i;if(!json_value(p,n,i,0))return -1;*b=*i;json_ws(p,n,i);if(*i<n&&p[*i]==',')++*i;return 1;}
static inline int web_decode(const char *p,unsigned n,char *out,unsigned cap,unsigned *len){unsigned i=0;struct http_writer w={out,cap,0,0};if(!json_string(p,n,&i,&w)||i!=n)return 0;for(unsigned j=0;j<w.n;j++)if(!out[j])return 0;*len=w.n;return 1;}
#define CHAT_HISTORY_MAX 32
/* Offsets into caller-owned decoded text; role values match GTMessage. */
struct chat_message { unsigned role, offset, length; };
struct chat_history { unsigned count, used; struct chat_message msg[CHAT_HISTORY_MAX]; };
/* Parse a validated messages array, publishing metadata only on success. */
static inline int chat_history_parse(const char *p,unsigned n,char *text,unsigned cap,struct chat_history *out){
 struct chat_history h={0}; unsigned i=0; char key[32];
 if(!p||!text||!out||!json_validate(p,n))return 0;
 json_ws(p,n,&i);if(p[i++]!='[')return 0;
 for(;;){unsigned a,b,seen=0,role=3,len=0;int r;
  json_ws(p,n,&i);if(i>=n||p[i++]!='{'||h.count==CHAT_HISTORY_MAX)return 0;
  while((r=web_member(p,n,&i,key,sizeof key,&a,&b))>0){
   if(web_equal(key,web_len(key),"role")){char v[16];unsigned k;if(seen&1||!web_decode(p+a,b-a,v,sizeof v,&k))return 0;seen|=1;role=web_equal(v,k,"user")?0:web_equal(v,k,"assistant")?1:web_equal(v,k,"system")?2:3;}
   else if(web_equal(key,web_len(key),"content")){if(seen&2||!web_decode(p+a,b-a,text+h.used,cap-h.used,&len))return 0;seen|=2;}
   else return 0;
  }
  if(r<0||seen!=3||role==3||(!len&&role!=1))return 0;
  if(!h.count){if(role==1)return 0;}else if(role==2||role!=(h.msg[h.count-1].role==0?1:0))return 0;
  h.msg[h.count++]=(struct chat_message){role,h.used,len};h.used+=len;
  json_ws(p,n,&i);if(i>=n)return 0;if(p[i]==']'){i++;break;}if(p[i++]!=',')return 0;
 }
 if(h.msg[h.count-1].role!=0)return 0;
 json_ws(p,n,&i);if(i!=n)return 0;*out=h;return 1;
}
/* Initial API supports one user message, no silent loss of history/options. */
static inline int web_chat_parse_ex(const char *p,unsigned n,const struct web_api *api,char *prompt,unsigned cap,unsigned *len,unsigned *tokens,int *stream){*stream=0;unsigned i=0,a,b,seen=0;char key[32],model[128];int r;*tokens=api->max_tokens;if(!json_validate(p,n))return 0;json_ws(p,n,&i);if(p[i++]!='{')return 0;while((r=web_member(p,n,&i,key,sizeof key,&a,&b))>0){unsigned bit=0;if(web_equal(key,web_len(key),"model")){unsigned m;bit=1;if(!web_decode(p+a,b-a,model,sizeof model,&m)||!web_equal(model,m,api->model))return 0;}else if(web_equal(key,web_len(key),"max_tokens")){bit=2;unsigned v=0;for(unsigned j=a;j<b;j++){if(!json_digit(p[j])||v>1024)return 0;v=v*10+p[j]-'0';}if(!v||v>api->max_tokens)return 0;*tokens=v;}else if(web_equal(key,web_len(key),"stream")){bit=4;if(web_equal(p+a,b-a,"true"))*stream=1;else if(!web_equal(p+a,b-a,"false"))return 0;}else if(web_equal(key,web_len(key),"messages")){bit=8;unsigned j=a,x,y,ms=0;if(p[j++]!='[')return 0;json_ws(p,b,&j);if(j>=b||p[j++]!='{')return 0;int z;while((z=web_member(p,b,&j,key,sizeof key,&x,&y))>0){if(web_equal(key,web_len(key),"role")){char role[16];unsigned l;if(ms&1||!web_decode(p+x,y-x,role,sizeof role,&l)||!web_equal(role,l,"user"))return 0;ms|=1;}else if(web_equal(key,web_len(key),"content")){if(ms&2||!web_decode(p+x,y-x,prompt,cap,len)||!*len)return 0;ms|=2;}else return 0;}json_ws(p,b,&j);if(z<0||ms!=3||j+1!=b||p[j]!=']')return 0;}else return 0;if(seen&bit)return 0;seen|=bit;}return r==0&&(seen&9)==9;}
static inline int web_history_request(const char *p,unsigned n,const struct web_api *api,char *prompt,unsigned cap,struct chat_history *history,unsigned *tokens,int *stream){*stream=0;unsigned i=0,a,b,seen=0;char key[32],model[128];int r;*tokens=api->max_tokens;if(!json_validate(p,n))return 0;json_ws(p,n,&i);if(p[i++]!='{')return 0;while((r=web_member(p,n,&i,key,sizeof key,&a,&b))>0){unsigned bit=0;if(web_equal(key,web_len(key),"model")){unsigned m;bit=1;if(!web_decode(p+a,b-a,model,sizeof model,&m)||!web_equal(model,m,api->model))return 0;}else if(web_equal(key,web_len(key),"max_tokens")){bit=2;unsigned v=0;for(unsigned j=a;j<b;j++){if(!json_digit(p[j])||v>1024)return 0;v=v*10+p[j]-'0';}if(!v||v>api->max_tokens)return 0;*tokens=v;}else if(web_equal(key,web_len(key),"stream")){bit=4;if(web_equal(p+a,b-a,"true"))*stream=1;else if(!web_equal(p+a,b-a,"false"))return 0;}else if(web_equal(key,web_len(key),"messages")){bit=8;if(!chat_history_parse(p+a,b-a,prompt,cap,history))return 0;}else return 0;if(seen&bit)return 0;seen|=bit;}return r==0&&(seen&9)==9;}
static inline int web_chat_parse(const char *p,unsigned n,const struct web_api *api,char *prompt,unsigned cap,unsigned *len,unsigned *tokens){int stream;return web_chat_parse_ex(p,n,api,prompt,cap,len,tokens,&stream)&&!stream;}
/* Shared lock: all inference entry points must use this same object. */
/* Return protocol error before busy for a fully framed chat request. The
 * caller must provide scratch distinct from the active inference transcript. */
static inline unsigned web_busy_chat_status(const struct web_api *api,const char *body,unsigned len,char *scratch,unsigned cap){
 struct chat_history h;unsigned tokens;int stream;
 return web_history_request(body,len,api,scratch,cap,&h,&tokens,&stream)?503:400;
}
static inline int web_try_lock(struct web_api *api){int expected=0;return __atomic_compare_exchange_n(&api->busy,&expected,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED);}
/* 0 idle, 1 held, 2 fatal AP transition failure. A fault is sticky until reboot. */
static inline void web_fault(struct web_api *api){__atomic_store_n(&api->busy,2,__ATOMIC_RELEASE);}
static inline void web_unlock(struct web_api *api){int expected=1;(void)__atomic_compare_exchange_n(&api->busy,&expected,0,0,__ATOMIC_RELEASE,__ATOMIC_RELAXED);}
static inline void web_sse_chunk(struct http_writer *w,const char *model,const char *content,unsigned n,int final){
 http_str(w,"data: {\"id\":\"chatcmpl-local\",\"object\":\"chat.completion.chunk\",\"model\":");json_quote(w,model,web_len(model));
 http_str(w,",\"choices\":[{\"index\":0,\"delta\":");
 if(final)http_str(w,"{},\"finish_reason\":null}]}");else{http_str(w,"{\"content\":");json_quote(w,content,n);http_str(w,"},\"finish_reason\":null}]}");}http_str(w,"\n\n");
}
static const char web_page[]=
"<!doctype html><html lang=ja><meta charset=utf-8><meta name=viewport content=\"width=device-width\"><t"
"itle>asm-llm</title><style>body{font:16px system-ui;max-width:760px;margin:2rem auto;padding:0 1rem}"
"textarea{width:100%;box-sizing:border-box}pre{white-space:pre-wrap;overflow-wrap:anywhere;border:1px"
" solid #ccc;padding:1rem;min-height:10rem;max-height:clamp(10rem,50vh,30rem);box-sizing:border-box;o"
"verflow-y:auto}button{margin:.4rem}</style><h1>asm-llm</h1><p id=m></p><pre id=o></pre><textarea id="
"p rows=4 placeholder=\"メッセージ\"></textarea><button id=b>送信</button><button id=i>入力クリア</button><button i"
"d=c>履歴クリア</button><button id=l disabled>ログ保存</button><button id=x disabled>中止</button><p id=s></p><s"
"cript>const el=id=>document.getElementById(id),p=el('p'),o=el('o'),b=el('b'),c=el('c'),x=el('x'),s=e"
"l('s'),ic=el('i'),save=el('l');let history=[],log=[],controller=null;function draw(extra=''){let fol"
"low=o.scrollHeight-o.clientHeight-o.scrollTop<=24;o.textContent=log.join('\\n\\n')+extra;save.disabled"
"=!!controller||!log.length;if(follow)o.scrollTop=o.scrollHeight;}ic.onclick=()=>{p.value='';p.focus("
");};c.onclick=()=>{history=[];log=[];p.value='';draw();o.scrollTop=0;s.textContent='';};save.onclick"
"=()=>{const now=new Date();const body='asm-llm '+el('m').textContent+'\\nSaved: '+now.toISOString()+'"
"\\n\\n'+log.join('\\n\\n')+'\\n';const u=URL.createObjectURL(new Blob(['\\uFEFF',body],{type:'text/plain;c"
"harset=utf-8'}));const a=document.createElement('a');a.href=u;a.download='asm-llm-chat-'+now.toISOSt"
"ring().replace(/[:.]/g,'-')+'.txt';document.body.append(a);a.click();a.remove();setTimeout(()=>URL.r"
"evokeObjectURL(u),60000);};x.onclick=()=>controller?.abort();b.onclick=async()=>{const input=p.value"
";if(!input.trim())return;if(history.length>=32){s.textContent='履歴上限です。クリアしてください。';return;}b.disabled"
"=c.disabled=ic.disabled=save.disabled=true;x.disabled=false;s.textContent='';controller=new AbortCon"
"troller();let answer='',done=false;try{let opts={signal:controller.signal};let m=await(await fetch('"
"/v1/models',opts)).json();let model=m.data[0].id;el('m').textContent=model;let messages=[...history,"
"{role:'user',content:input}];let r=await fetch('/v1/chat/completions',{...opts,method:'POST',headers"
":{'Content-Type':'application/json'},body:JSON.stringify({model,messages,stream:true})});if(!r.ok)th"
"row Error(await r.text());if(!r.body)throw Error('stream unavailable');let reader=r.body.getReader()"
",decoder=new TextDecoder(),buf='';for(;;){let v=await reader.read();buf+=decoder.decode(v.value,{str"
"eam:!v.done});let i;while((i=buf.indexOf('\\n\\n'))>=0){let frame=buf.slice(0,i);buf=buf.slice(i+2);if"
"(!frame.startsWith('data: '))continue;let data=frame.slice(6);if(data==='[DONE]'){done=true;continue"
";}let j=JSON.parse(data);if(j.error)throw Error(j.error.message);answer+=j.choices[0].delta.content|"
"|'';draw('\\n\\nYou: '+input+'\\n\\nAI: '+answer);if(j.choices[0].finish_reason)s.textContent=j.choices["
"0].finish_reason;}if(v.done)break;}if(!done)throw Error('incomplete stream');history=messages.concat"
"({role:'assistant',content:answer});log.push('You: '+input,'AI: '+answer);p.value='';draw();}catch(e"
"){if(controller.signal.aborted){log.push('You: '+input,'AI: '+answer+'\\n[生成中止]');p.value='';s.textCo"
"ntent='生成を中止しました。';}else{log.push('You: '+input,'AI: '+answer+'\\n[通信・生成エラー] '+String(e));s.textConte"
"nt=String(e);}draw();}finally{controller=null;b.disabled=c.disabled=ic.disabled=false;x.disabled=tru"
"e;save.disabled=!log.length;}};</script></html>";
/* Returns HTTP status and body; output scratch must not alias request. */
static inline unsigned web_dispatch_ex(struct web_api *api,const char *req,const struct http_request *r,char *out,unsigned cap,unsigned *used,const char **type,char *prompt,unsigned pc,char *answer,unsigned ac,int (*history_infer)(void *,const struct chat_history *,const char *,unsigned,char *,unsigned,unsigned *)){struct chat_history history;struct http_writer w={out,cap,0,0};unsigned status=200,l=0,t=0,al=0;int stream=0;const char *path=req+r->target;*type="application/json; charset=utf-8";if(r->method==1&&r->target_len>=1&&path[0]=='/'&&(r->target_len==1||path[1]=='?')){*type="text/html; charset=utf-8";http_str(&w,web_page);}else if(r->method==1&&web_equal(path,r->target_len,"/health")){http_str(&w,__atomic_load_n(&api->busy,__ATOMIC_ACQUIRE)?"{\"status\":\"busy\"}":"{\"status\":\"ok\"}");}else if(r->method==1&&web_equal(path,r->target_len,"/v1/models")){http_str(&w,"{\"object\":\"list\",\"data\":[{\"object\":\"model\",\"id\":");json_quote(&w,api->model,web_len(api->model));http_str(&w,"}]}");}else if(r->method==2&&web_equal(path,r->target_len,"/v1/chat/completions")){if(!(history_infer?web_history_request(req+r->body,r->length,api,prompt,pc,&history,&t,&stream):web_chat_parse_ex(req+r->body,r->length,api,prompt,pc,&l,&t,&stream)))status=400;else if((!history_infer&&!api->infer)||!web_try_lock(api))status=503;else{int ok=history_infer?history_infer(api->ctx,&history,prompt,t,answer,ac,&al):api->infer(api->ctx,prompt,l,t,answer,ac,&al);web_unlock(api);if(!ok||al>ac)status=500;else if(stream){*type="text/event-stream; charset=utf-8";web_sse_chunk(&w,api->model,answer,al,0);web_sse_chunk(&w,api->model,0,0,1);http_str(&w,"data: [DONE]\n\n");}else{http_str(&w,"{\"id\":\"chatcmpl-local\",\"object\":\"chat.completion\",\"model\":");json_quote(&w,api->model,web_len(api->model));http_str(&w,",\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":");json_quote(&w,answer,al);http_str(&w,"},\"finish_reason\":null}]}");}}}else status=404;if(w.failed)status=500;if(status!=200){w.n=0;w.failed=0;*type="application/json; charset=utf-8";http_str(&w,"{\"error\":{\"message\":\"");http_str(&w,status==400?"unsupported or invalid request":status==503?"inference unavailable":status==404?"not found":"internal error");http_str(&w,"\"}}");}*used=w.failed?0:w.n;return status;}
static inline unsigned web_dispatch(struct web_api *api,const char *req,const struct http_request *r,char *out,unsigned cap,unsigned *used,const char **type,char *prompt,unsigned pc,char *answer,unsigned ac){return web_dispatch_ex(api,req,r,out,cap,used,type,prompt,pc,answer,ac,0);}
#endif
