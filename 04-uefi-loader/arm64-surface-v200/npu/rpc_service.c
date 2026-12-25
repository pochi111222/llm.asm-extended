#include "rpc_service.h"
#define AEE_BADPARM 14u
#define AEE_UNSUPPORTED 20u
#define AEE_FAILED 1u
#define STD_HANDLE 0x424d0101u
#define MEM_HANDLE 0x424d0102u
static uint32_t u32(const unsigned char *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t u64(const unsigned char *p){return (uint64_t)u32(p)|((uint64_t)u32(p+4)<<32);}
static void put(unsigned char *p,uint64_t v,unsigned n){for(unsigned j=0;j<n;j++)p[j]=(unsigned char)(v>>(8*j));}
static int eqs(const unsigned char *p,uint32_t n,const char *v){
 for(uint32_t j=0;j<n;j++){if(p[j]!=(unsigned char)v[j])return 0;if(!p[j])return j+1==n;}return 0;
}
static int file_name(const unsigned char *p,uint32_t n){
 return eqs(p,n,"libggml-htp-v73.so")||eqs(p,n,"/libggml-htp-v73.so");
}
static int mode_ok(const unsigned char *p,uint32_t n){return eqs(p,n,"r")||eqs(p,n,"rb");}
struct chunk {unsigned char *p;uint32_t n;};
static int decode(struct bm_reverse *s,uint32_t sc,size_t bytes,struct chunk *in,struct chunk *out){
 unsigned ni=(sc>>16)&255,no=(sc>>8)&255;
 if((sc&0xe00000ffu)||ni>8||no>8||bytes>sizeof s->input)return 0;
 size_t at=0,wr=0;
 for(unsigned j=0;j<ni;j++){
  if(at>bytes||bytes-at<4)return 0;
  uint32_t n=u32(s->input+at);at+=4;
  if(n){at=(at+7)&~(size_t)7;if(at>bytes||n>bytes-at)return 0;}
  in[j]=(struct chunk){s->input+at,n};at+=n;
 }
 for(unsigned j=0;j<no;j++){
  if(at>bytes||bytes-at<4||sizeof s->reply-wr<4)return 0;
  uint32_t n=u32(s->input+at);at+=4;put(s->reply+wr,n,4);wr+=4;
  if(n){size_t next=(wr+7)&~(size_t)7;for(;wr<next;wr++)s->reply[wr]=0;}
  if(wr>sizeof s->reply||n>sizeof s->reply-wr)return 0;
  out[j]=(struct chunk){s->reply+wr,n};for(uint32_t k=0;k<n;k++)out[j].p[k]=0;wr+=n;
 }
 if(at!=bytes)return 0;
 s->reply_len=(uint32_t)wr;return 1;
}
static int text_ok(const struct chunk *c){
 if(!c->n||c->p[c->n-1])return 0;
 for(uint32_t j=0;j+1<c->n;j++)if(!c->p[j])return 0;
 return 1;
}
static void remember(char *dst,const struct chunk *c){
 unsigned j=0;
 for(;j<32&&j<c->n&&c->p[j];j++){unsigned char v=c->p[j];dst[j]=(v>=32&&v<127)?(char)v:' ';}
 dst[j]=0;
}
static int open_file(struct bm_reverse *s,const struct chunk *path,const struct chunk *mode,struct chunk *out){
 remember(s->last_path,path);
 if(!file_name(path->p,path->n)||!mode_ok(mode->p,mode->n))return AEE_FAILED;
 for(unsigned j=0;j<8;j++)if(!s->files[j]){s->files[j]=1;s->position[j]=0;s->eof[j]=0;put(out->p,j+1,4);return 0;}
 return AEE_FAILED;
}
int bm_reverse_dispatch(struct bm_reverse *s,uint32_t h,uint32_t sc,size_t bytes){
 if(!s||!s->module||s->module_bytes!=BM_HTP_DSP_SIZE)return BM_DENIED;
 struct chunk a[8]={0},b[8]={0};s->reply_len=0;s->result=AEE_BADPARM;s->mem_pending=0;
 if(!decode(s,sc,bytes,a,b))return BM_DRIFT;
 #define SHAPE(i,o) (((sc>>16)&255)==(i)&&((sc>>8)&255)==(o))
 #define LEN(i,v) (a[i].n==(v))
 #define OUT(i,v) (b[i].n==(v))
 unsigned m=(sc>>24)&31;uint32_t err=AEE_BADPARM;
 if(h==0){
  if(m==0&&SHAPE(2,2)&&LEN(0,8)&&OUT(0,8)&&u32(a[0].p)==a[1].n&&u32(a[0].p+4)==b[1].n){
   uint32_t handle=0;
   if(eqs(a[1].p,a[1].n,"apps_std")){s->opened_std=1;handle=STD_HANDLE;}
   else if(eqs(a[1].p,a[1].n,"apps_mem")){s->opened_mem=1;handle=MEM_HANDLE;}
   /* No dynamically loaded APSS code. Only two static service names. */
   put(b[0].p,handle,4);put(b[0].p+4,handle?0:AEE_UNSUPPORTED,4);err=0;
  }else if(m==1&&SHAPE(1,2)&&LEN(0,8)&&OUT(0,4)&&u32(a[0].p+4)==b[1].n){
   uint32_t t=u32(a[0].p);if(t==STD_HANDLE&&s->opened_std){s->opened_std=0;err=0;}
   else if(t==MEM_HANDLE&&s->opened_mem){s->opened_mem=0;err=0;}
  }
 }else if(h==STD_HANDLE&&s->opened_std){
  if(m==0&&SHAPE(3,1)&&LEN(0,8)&&OUT(0,4)&&u32(a[0].p)==a[1].n&&u32(a[0].p+4)==a[2].n)
   err=open_file(s,&a[1],&a[2],&b[0]);
  else if(m==19&&SHAPE(5,1)&&LEN(0,16)&&OUT(0,4)&&u32(a[0].p)==a[1].n&&u32(a[0].p+4)==a[2].n&&
     u32(a[0].p+8)==a[3].n&&u32(a[0].p+12)==a[4].n)
   err=open_file(s,&a[3],&a[4],&b[0]);
  else if(m==22&&SHAPE(2,1)&&LEN(0,4)&&OUT(0,1)&&u32(a[0].p)==a[1].n){remember(s->last_path,&a[1]);b[0].p[0]=(unsigned char)file_name(a[1].p,a[1].n);err=0;}
  else if(m==15&&SHAPE(2,0)&&LEN(0,4)&&u32(a[0].p)==a[1].n&&text_ok(&a[1])){
   remember(s->last_print,&a[1]);err=0;
  }else if(m==16&&SHAPE(2,2)&&LEN(0,8)&&OUT(0,4)&&u32(a[0].p)==a[1].n&&u32(a[0].p+4)==b[1].n&&text_ok(&a[1])){
   remember(s->last_path,&a[1]);
   if(eqs(a[1].p,a[1].n,"ADSP_LIBRARY_PATH")||eqs(a[1].p,a[1].n,"DSP_LIBRARY_PATH")){
    put(b[0].p,2,4);if(b[1].n>=2)b[1].p[0]='/';err=0;
   }else err=AEE_FAILED;
  }
  else if(a[0].n>=4){
   unsigned f=u32(a[0].p);
   if(f&&f<=8&&s->files[f-1]){
    f--;uint32_t pos=s->position[f],size=(uint32_t)s->module_bytes;
    if(m==2&&SHAPE(1,0)&&LEN(0,4)){err=0;}
    else if(m==3&&SHAPE(1,0)&&LEN(0,4)){s->files[f]=0;err=0;}
    else if(m==4&&SHAPE(1,2)&&LEN(0,8)&&OUT(0,8)&&u32(a[0].p+4)<=b[1].n){
     uint32_t want=u32(a[0].p+4),n=want;if(n>size-pos)n=size-pos;
     for(uint32_t j=0;j<n;j++)b[1].p[j]=s->module[pos+j];
     s->last_read_offset=pos;s->last_read_bytes=n;
     s->position[f]+=n;if(s->position[f]==size)s->eof[f]=1;put(b[0].p,n,4);put(b[0].p+4,s->eof[f],4);err=0;
    }else if(m==8&&SHAPE(1,1)&&LEN(0,4)&&OUT(0,4)){put(b[0].p,pos,4);err=0;}
    else if(m==9&&SHAPE(1,0)&&LEN(0,12)){
     uint32_t whence=u32(a[0].p+8);int64_t off=(int32_t)u32(a[0].p+4);
     int64_t next=off+(whence==0?0:whence==1?pos:size);
     if(whence<=2&&next>=0&&next<=size){s->position[f]=(uint32_t)next;s->eof[f]=0;err=0;}
    }else if(m==10&&SHAPE(1,1)&&LEN(0,4)&&OUT(0,8)){put(b[0].p,size,8);err=0;}
    else if(m==11&&SHAPE(1,0)&&LEN(0,4)){s->position[f]=0;s->eof[f]=0;err=0;}
    else if(m==12&&SHAPE(1,1)&&LEN(0,4)&&OUT(0,4)){put(b[0].p,s->eof[f],4);err=0;}
    else if(m==13&&SHAPE(1,1)&&LEN(0,4)&&OUT(0,4)){put(b[0].p,0,4);err=0;}
    else if(m==14&&SHAPE(1,0)&&LEN(0,4)){s->eof[f]=0;err=0;}
   }
  }
  if(err==AEE_BADPARM)err=AEE_UNSUPPORTED;
 }else if(h==MEM_HANDLE&&s->opened_mem){
  err=AEE_UNSUPPORTED;
  if(m==2&&SHAPE(1,1)&&LEN(0,32)&&OUT(0,16)){
   s->mem_calls++;s->mem_heap=u32(a[0].p);s->mem_local_flags=u32(a[0].p+4);
   s->mem_flags=u32(a[0].p+8);s->mem_vin=u64(a[0].p+16);s->mem_len=u64(a[0].p+24);
   s->mem_va=0;s->mem_transport=BM_DENIED;s->mem_remote=0;
   /* Local kernel-allocated ADD_PAGES only. No remote heap donation,
    * arbitrary address mapping, FD, or fabricated DSP VA. Request vin is diagnostic only (the kernel allocation path supplies zero). */
   if(s->mem_flags==0x1000&&s->mem_len&&s->mem_len<=BM_POOL_GROW_BYTES){
    s->mem_pending=1;err=0;
   }
  }else if(m==3&&SHAPE(1,0)&&LEN(0,16)){
   s->mem_calls++;s->mem_va=u64(a[0].p);s->mem_len=u64(a[0].p+8);
   s->mem_transport=BM_DENIED;s->mem_remote=0;s->mem_pending=2;err=0;
  }
 }else err=AEE_UNSUPPORTED;
 s->result=err;
 if(err)s->reply_len=0;
 return BM_OK;
 #undef SHAPE
 #undef LEN
 #undef OUT
}
static uint64_t seq(const struct bm_link *l){return ((uint64_t)(l->last_context+1)<<4)|1;}
static int note(const struct bm_service_io *io,uint32_t phase,uint32_t h,uint32_t sc,int status,uint64_t detail){
 return io&&io->log&&io->log(io->ctx,phase,h,sc,status,detail);
}
static int growth_valid(const struct bm_rpc_dma *d){
 return d->cpu&&d->bus&&d->bytes==BM_POOL_GROW_BYTES&&
  !(((uintptr_t)d->cpu|d->bus)&4095)&&d->bus<=UINT64_MAX-d->bytes&&
  (uintptr_t)d->cpu<=UINTPTR_MAX-d->bytes&&d->valid&&d->to_device&&d->from_device&&
  d->valid(d->ctx,d->cpu,d->bus,d->bytes);
}
static int mem_invoke(struct bm_reverse *s,struct bm_link *l,const struct bm_link_io *i,
 unsigned method,unsigned ni,unsigned no,const struct bm_rpc_arg *a){
 struct bm_rpc_packet packet;struct bm_rpc_dma d;
 uint64_t n=bm_rpc_packet_bytes(ni,no,a);
 if(!n||l->last_context>=255||s->io->dma(s->io->ctx,BM_POOL_LISTENER,n,&d)!=BM_OK||
    !bm_rpc_pack(&d,0,s->thread,seq(l),1,method,ni,no,a,&packet))return BM_DENIED;
 int rc=bm_link_begin(l,i,1,&packet.call,&d,0);
 if(rc)return rc;
 for(unsigned k=0;k<200000;k++){
  rc=bm_link_pump(l,i);if(rc)return rc;
  int32_t rr=0;rc=bm_link_take(l,i,1,&rr);
  if(rc<0)return rc;
  if(rc==1){
   s->mem_remote=rr;
   if(rr)return BM_IO;
   return bm_rpc_unpack(&d,&packet,a)?BM_OK:BM_DRIFT;
  }
 }
 return BM_TIMEOUT;
}
int bm_reverse_mem_service(struct bm_reverse *s,struct bm_link *l,const struct bm_link_io *i){
 if(!s||!s->mem_pending||!l||!i||!s->io||!s->io->dma||!l->servicing||
    !l->slot[0].active||l->slot[1].active||l->failed||!s->client||!s->thread)return BM_DENIED;
 unsigned op=s->mem_pending;s->mem_pending=0;s->mem_remote=0;s->mem_transport=BM_DENIED;
 s->result=AEE_UNSUPPORTED;int rc=BM_DENIED;
 if(op==1){
  uint64_t bytes=(s->mem_len+4095)&~UINT64_C(4095);
  unsigned j=0;while(j<BM_REVERSE_MAPS&&s->maps[j].bytes)j++;
  if(s->mem_flags!=0x1000||!s->mem_len||s->mem_len>BM_POOL_GROW_BYTES||
     j==BM_REVERSE_MAPS||s->growth_used>BM_POOL_GROW_BYTES||bytes>BM_POOL_GROW_BYTES-s->growth_used||
     s->reply_len!=24)goto done;
  if(!s->growth.bytes&&s->io->dma(s->io->ctx,BM_POOL_GROW,BM_POOL_GROW_BYTES,&s->growth)!=BM_OK)goto done;
  if(!growth_valid(&s->growth))goto done;
  uint64_t off=s->growth_used;
  /* Monotonic reservations; never reuse on error or unmap during this boot. */
  s->growth_used+=bytes;s->maps[j].bytes=bytes;s->maps[j].requested=s->mem_len;
  unsigned char *p=(unsigned char *)s->growth.cpu+off;
  for(uint64_t k=0;k<bytes;k++)p[k]=0;
  if(!s->growth.to_device(s->growth.ctx)||!growth_valid(&s->growth))return BM_IO;
  unsigned char req[24]={0},pages[16]={0},rsp[8]={0};
  put(req,s->client,4);put(req+4,0x1000,4);put(req+16,16,4);
  put(pages,s->growth.bus+off,8);put(pages+8,bytes,8);
  const struct bm_rpc_arg a[]={{req,0,24},{pages,0,16},{0,rsp,8}};
  rc=mem_invoke(s,l,i,4,2,1,a);s->mem_transport=rc;
  if(rc){if(s->mem_remote&&!l->failed)goto done;return rc;}
  uint64_t va=u64(rsp);s->mem_va=va;
  if(!va||(va&4095)||va>UINT64_MAX-bytes||!growth_valid(&s->growth))return BM_DRIFT;
  for(unsigned k=0;k<BM_REVERSE_MAPS;k++)if(s->maps[k].live&&s->maps[k].remote&&
     va<s->maps[k].remote+s->maps[k].bytes&&s->maps[k].remote<va+bytes)return BM_DRIFT;
  s->maps[j].remote=va;s->maps[j].live=1;
  put(s->reply+8,0,8);put(s->reply+16,va,8);s->result=0;s->mem_success++;
 }else if(op==2){
  unsigned j=0;while(j<BM_REVERSE_MAPS&&(!s->maps[j].live||s->maps[j].remote!=s->mem_va))j++;
  if(j==BM_REVERSE_MAPS||!growth_valid(&s->growth)||
     (s->mem_len!=s->maps[j].requested&&s->mem_len!=s->maps[j].bytes))goto done;
  unsigned char req[24]={0};put(req,s->client,4);put(req+8,s->mem_va,8);put(req+16,s->maps[j].bytes,8);
  const struct bm_rpc_arg a[]={{req,0,24}};
  rc=mem_invoke(s,l,i,5,1,0,a);s->mem_transport=rc;
  if(rc){if(s->mem_remote&&!l->failed)goto done;return rc;}
  s->maps[j].live=0;s->result=0;s->mem_success++;
 }
 done:if(s->result)s->reply_len=0;return BM_OK;
}
static int arm(struct bm_reverse *s,struct bm_link *l,const struct bm_link_io *i){
 s->input_header[0]=s->previous;s->input_header[1]=s->result;
 s->input_header[2]=s->reply_len;s->input_header[3]=BM_REVERSE_FIRST;
 s->arg[0]=(struct bm_rpc_arg){s->input_header,0,16};
 s->arg[1]=(struct bm_rpc_arg){s->reply_len?s->reply:0,0,s->reply_len};
 s->arg[2]=(struct bm_rpc_arg){0,s->output_header,16};
 s->arg[3]=(struct bm_rpc_arg){0,s->input,BM_REVERSE_FIRST};
 if(s->reply_len>=65536){
  struct bm_rpc_arg small[4]={s->arg[0],{0},s->arg[2],s->arg[3]};
  uint64_t n=bm_rpc_packet_bytes(2,2,small),bytes=((uint64_t)s->reply_len+4095)&~UINT64_C(4095);
  if(!n||s->io->dma(s->io->ctx,BM_POOL_LISTENER,n,&s->dma)!=BM_OK||
     s->io->dma(s->io->ctx,BM_POOL_LISTENER_DATA,bytes,&s->data)!=BM_OK||
     !bm_rpc_pack_listener_mapped(&s->dma,&s->data,s->client,s->thread,seq(l),s->arg,&s->packet))return BM_DENIED;
  int rc=bm_link_begin_mapped(l,i,&s->packet.call,&s->dma,&s->data);
  if(!rc){s->mapped_replies++;s->mapped_bytes=s->reply_len;}
  return rc;
 }
 uint64_t n=bm_rpc_packet_bytes(2,2,s->arg);
 if(!n||s->io->dma(s->io->ctx,BM_POOL_LISTENER,n,&s->dma)!=BM_OK||
    !bm_rpc_pack(&s->dma,s->client,s->thread,seq(l),7,6,2,2,s->arg,&s->packet))return BM_DENIED;
 return bm_link_begin(l,i,1,&s->packet.call,&s->dma,1);
}
/* Real stub at STEP865 disassembly 0x40cb0: 3 u32 input
 * (previous context, input byte offset, remaining buffer capacity), 1 u32
 * output total size, then the requested tail. Same original remote
 * request context, separate transport context. Slot 0 stays pinned.
 * No nested bm_link_invoke; pump and take only finite slot 1. */
int bm_reverse_fetch(struct bm_reverse *s,struct bm_link *l,const struct bm_link_io *i,uint32_t n){
 if(!s||!l||!i||!s->io||!s->io->dma||!l->servicing||!l->slot[0].active||l->slot[1].active||
    n<=BM_REVERSE_FIRST||n>sizeof s->input||!s->previous||l->last_context>=255)return BM_DENIED;
 uint32_t tail=((n+4095u)&~4095u)-BM_REVERSE_FIRST;
 uint32_t in[3]={s->previous,BM_REVERSE_FIRST,tail},total=0;
 struct bm_rpc_arg a[3]={{in,0,12},{0,&total,4},{0,s->input+BM_REVERSE_FIRST,tail}};
 uint64_t bytes=bm_rpc_packet_bytes(1,2,a);
 if(!bytes||s->io->dma(s->io->ctx,BM_POOL_LISTENER,bytes,&s->dma)!=BM_OK||
    !bm_rpc_pack(&s->dma,s->client,s->thread,seq(l),7,7,1,2,a,&s->packet))return BM_DENIED;
 int rc=bm_link_begin(l,i,1,&s->packet.call,&s->dma,0);
 if(rc)return rc;
 for(unsigned k=0;k<200000;k++){
  rc=bm_link_pump(l,i);if(rc)return rc;
  int32_t rr=0;rc=bm_link_take(l,i,1,&rr);
  if(rc<0)return rc;
  if(rc==1){
   if(rr||!bm_rpc_unpack(&s->dma,&s->packet,a)||total!=n)return BM_DRIFT;
   return BM_OK;
  }
 }
 return BM_TIMEOUT;
}
static int serve(void *o,struct bm_link *l,const struct bm_link_io *i){
 struct bm_reverse *s=o;int32_t rr=0;
 if(!s||s->failed||bm_link_take(l,i,1,&rr)!=1||rr||!bm_rpc_unpack(&s->dma,&s->packet,s->arg))goto fail;
 uint32_t h=s->output_header[1],sc=s->output_header[2],n=s->output_header[3];
 s->previous=s->output_header[0];
 if(!note(s->io,2,h,sc,0,n))goto fail;
 if(n>sizeof s->input)goto fail;
 if(n>BM_REVERSE_FIRST){
  if(!note(s->io,4,h,0x07010200,0,n))goto fail;
  int rc=bm_reverse_fetch(s,l,i,n);
  if(!note(s->io,5,h,0x07010200,rc,n)||rc)goto fail;
 }
 if(bm_reverse_dispatch(s,h,sc,n)!=BM_OK)goto fail;
 if(s->mem_pending){
  int mr=bm_reverse_mem_service(s,l,i);
  if(!note(s->io,6,h,sc,mr,((uint64_t)(uint32_t)s->mem_transport<<32)|(uint32_t)s->mem_remote)||mr)goto fail;
 }
 if(!note(s->io,3,h,sc,(int)s->result,s->reply_len))goto fail;
 if(arm(s,l,i)==BM_OK)return BM_OK;
 fail:if(s)s->failed=1;return BM_DRIFT;
}
int bm_reverse_start(struct bm_reverse *s,const struct bm_service_io *io,struct bm_link *l,
 const struct bm_link_io *i,uint32_t client,uint32_t thread,const void *module,size_t size){
 if(!s||s->started||!io||!io->dma||!io->admit||!io->log||!l||l->service||!i||
    !client||!thread||!module||size!=BM_HTP_DSP_SIZE||!io->admit(io->ctx,module,size))return BM_DENIED;
 struct bm_rpc_dma d;struct bm_rpc_arg dummy={0};int32_t rr=0;
 s->started=1;s->client=client;s->thread=thread;s->io=io;s->module=module;s->module_bytes=size;
 if(io->dma(io->ctx,BM_POOL_PACKET,4096,&d)!=BM_OK||
    bm_rpc_exchange(l,i,&d,client,thread,seq(l),7,5,0,0,&dummy,&rr)!=BM_OK)goto fail;
 int (*fn)(void *,struct bm_link *,const struct bm_link_io *)=serve;
 __asm__ volatile("" : "+r"(fn));l->service=fn;l->service_ctx=s;
 if(arm(s,l,i)!=BM_OK)goto fail;
 return BM_OK;
 fail:s->failed=1;l->failed=1;return BM_IO;
}
int bm_service_run(struct bm_service_session *s,const struct bm_service_io *io,
 struct bm_link *l,const struct bm_link_io *i,const void *shell,size_t sn,
 const void *module,size_t mn,uint32_t client,uint32_t thread,uint32_t fd,const struct bm_htp_hooks *hooks){
 if(!s||s->attempted||!io||!io->dma||!io->admit||!io->log||!l||!l->connected||l->failed||!i||
    !shell||sn!=BM_UNSIGNED_SHELL_SIZE||!module||mn!=BM_HTP_DSP_SIZE||!client||!thread||!hooks||
    !io->admit(io->ctx,shell,sn)||!io->admit(io->ctx,module,mn))return BM_DENIED;
 s->attempted=1;struct bm_rpc_dma d,heap,pool;int32_t rr=0;int rc=BM_DENIED;
 /* Nonsecure CDSP, explicit unsigned PD attribute 8, unchanged PAS firmware.
  * Exact admitted OEM shell, no secure/privileged attribute. */
 uint64_t heapn=(sn*4+1048575)&~UINT64_C(1048575);
 struct bm_rpc_arg shape[4]={{0,0,24},{0,0,7},{0,0,(uint32_t)sn},{0,0,16}};
 if(!note(io,10,1,0x07040000,0,heapn)||
    io->dma(io->ctx,BM_POOL_PACKET,bm_rpc_packet_bytes(4,0,shape),&d)!=BM_OK||
    io->dma(io->ctx,BM_POOL_PD,heapn,&heap)!=BM_OK)goto fail;
 rc=bm_rpc_create_pd_mode(&s->pd,l,i,&d,&heap,shell,(uint32_t)sn,io->admit,io->ctx,client,thread,l->last_context+1,1,&rr);
 if(!note(io,11,1,0x07040000,rc,(uint32_t)rr)||rc)goto fail;
 if(!note(io,12,7,0x05000000,0,0))goto fail;
 rc=bm_reverse_start(&s->reverse,io,l,i,client,thread+1,module,mn);
 if(!note(io,13,7,0x05000000,rc,0)||rc)goto fail;
 /* Fixed URI based on STEP588, only the virtual path changes. */
 static const char uri[]="file:///libggml-htp-v73.so?ggml_htp_skel_handle_invoke&_modver=1.0&_idlver=0.0.2&_dom=cdsp&_session=0";
 uint32_t req[2]={sizeof uri,sizeof s->error},out[2]={0,0};
 const struct bm_rpc_arg arg[]={{req,0,8},{uri,0,sizeof uri},{0,out,8},{0,s->error,sizeof s->error}};
 if(!note(io,14,8,0x02020200,0,0)||io->dma(io->ctx,BM_POOL_PACKET,4096,&d)!=BM_OK)goto fail;
 rc=bm_rpc_exchange(l,i,&d,client,thread,seq(l),8,2,2,2,arg,&rr);
 s->dlerror=out[1];s->open_transport=rc;s->open_remote=rr;
 if(!note(io,15,8,0x02020200,rc,((uint64_t)out[1]<<32)|out[0])){rc=BM_IO;goto fail;}
 if(rc)goto fail;
 if(rr||out[1]||out[0]<=8){rc=BM_IO;goto fail;}
 s->binding=(struct bm_htp_binding){out[0],fd,2,3,4};
 if(io->dma(io->ctx,BM_POOL_SERVICE,BM_HTP_POOL_BYTES,&pool)!=BM_OK)goto fail;
 rc=bm_htp_run(&s->htp,&s->pd,l,i,&d,&pool,&s->binding,hooks,thread);
 if(rc)goto fail;
 s->completed=1;return BM_OK;
 fail:s->failed=1;l->failed=1;if(s->pd.state)s->pd.state=3;return rc?rc:BM_IO;
}
