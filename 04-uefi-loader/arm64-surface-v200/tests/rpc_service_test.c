#include "rpc_service.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct bm_reverse s;
static unsigned char image[BM_HTP_DSP_SIZE]={1,2,3,4,5,6};
static size_t at;
static void wr(uint32_t n){assert(at+4<=sizeof s.input);memcpy(s.input+at,&n,4);at+=4;}
static void in(const void *p,uint32_t n){wr(n);if(n){at=(at+7)&~(size_t)7;memcpy(s.input+at,p,n);at+=n;}}
static unsigned get(size_t p){uint32_t v;memcpy(&v,s.reply+p,4);return v;}
static void call(unsigned h,unsigned sc){assert(bm_reverse_dispatch(&s,h,sc,at)==BM_OK);at=0;}
int main(void){
 s.module=image;s.module_bytes=sizeof image;
 uint32_t h[]={sizeof "apps_std",16};in(h,8);in("apps_std",sizeof "apps_std");wr(8);wr(16);call(0,0x00020200);
 assert(!s.result&&s.opened_std&&get(8)==0x424d0101u&&get(12)==0);
 unsigned std=get(8);
 uint32_t en[]={sizeof "ADSP_LIBRARY_PATH",8};
 in(en,8);in("ADSP_LIBRARY_PATH",en[0]);wr(4);wr(8);call(std,0x10020200);
 assert(!s.result&&get(8)==2&&s.reply[16]=='/'&&s.reply[17]==0);
 en[0]=sizeof "PATH";in(en,8);in("PATH",en[0]);wr(4);wr(8);call(std,0x10020200);assert(s.result&&s.reply_len==0);
 uint32_t msg=sizeof "DSP test";
 in(&msg,4);in("DSP test",msg);call(std,0x0f020000);assert(!s.result&&!strcmp(s.last_print,"DSP test"));
 uint32_t a[]={sizeof "/libggml-htp-v73.so",sizeof "rb"};
 in(a,8);in("/libggml-htp-v73.so",a[0]);in("rb",a[1]);wr(4);call(std,0x00030100);
 assert(!s.result&&get(8)==1);
 uint32_t read[]={1,6};in(read,8);wr(8);wr(6);call(std,0x04010200);
 assert(!s.result&&get(8)==6&&get(12)==0&&get(16)==6&&!memcmp(s.reply+24,image,6));
 uint32_t seek[]={1,2,0};in(seek,12);call(std,0x09010000);assert(!s.result&&s.position[0]==2);
 uint32_t f=1;in(&f,4);wr(4);call(std,0x08010100);assert(!s.result&&get(8)==2);
 in(&f,4);wr(8);call(std,0x0a010100);assert(!s.result&&get(8)==sizeof image);
 uint32_t bigseek[]={1,4096,0};in(bigseek,12);call(std,0x09010000);
 uint32_t bigread[]={1,0x1c6504};image[4096]=0x7e;image[4096+bigread[1]-1]=0x42;
 in(bigread,8);wr(8);wr(bigread[1]);call(std,0x04010200);
 assert(!s.result&&s.reply_len==0x1c651c&&s.last_read_offset==4096&&s.last_read_bytes==bigread[1]&&s.reply[24]==0x7e&&s.reply[s.reply_len-1]==0x42);
 uint32_t exact[]={1,sizeof image-(4096+bigread[1])};in(exact,8);wr(8);wr(exact[1]);call(std,0x04010200);assert(!s.result&&get(12)==1);
 uint32_t end[]={1,0,2};in(end,12);call(std,0x09010000);assert(!s.result);
 in(read,8);wr(8);wr(6);call(std,0x04010200);assert(!s.result&&get(8)==0&&get(12)==1);
 in(&f,4);wr(4);call(std,0x0c010100);assert(!s.result&&get(8)==1);
 in(&f,4);call(std,0x0e010000);assert(!s.result);
 in(&f,4);wr(4);call(std,0x0c010100);assert(!s.result&&get(8)==0);
 in(&f,4);call(std,0x03010000);assert(!s.result&&!s.files[0]);
 a[0]=sizeof "/etc/passwd";in(a,8);in("/etc/passwd",a[0]);in("rb",a[1]);wr(4);call(std,0x00030100);
 assert(s.result&&s.reply_len==0);
 wr(0xffffffffu);assert(bm_reverse_dispatch(&s,std,0x04010200,at)==BM_DRIFT);at=0;
 uint32_t m[]={sizeof "apps_mem",16};in(m,8);in("apps_mem",m[0]);wr(8);wr(16);call(0,0x00020200);assert(!s.result);
 unsigned mem=get(8);call(mem,0x00000000);assert(s.result&&s.reply_len==0);
 uint32_t req[8]={UINT32_MAX,0,0x1000,0,0,0,0x200001,0};
 in(req,32);wr(16);call(mem,0x02010100);
 assert(!s.result&&s.mem_pending==1&&s.mem_flags==0x1000&&s.mem_len==0x200001&&s.reply_len==24);
 req[2]=8;in(req,32);wr(16);call(mem,0x02010100);
 assert(s.result==20&&!s.mem_pending&&!s.reply_len);
 req[2]=0x1000;req[4]=1;in(req,32);wr(16);call(mem,0x02010100);
 assert(!s.result&&s.mem_pending==1&&s.mem_vin==1);
 req[4]=0;req[6]=BM_POOL_GROW_BYTES+1;in(req,32);wr(16);call(mem,0x02010100);
 assert(s.result==20&&!s.mem_pending);
 uint64_t unmap[2]={0x90000000,4096};in(unmap,16);call(mem,0x03010000);
 assert(!s.result&&s.mem_pending==2&&s.mem_va==0x90000000&&s.mem_len==4096);
 puts("PASS bounded reverse dispatch, virtual HTP file open/read/seek/tell/length/close, unknown paths and malformed requests rejected");
 puts("SYNTHETIC REVERSE PACKETS ONLY; physical=N/A; compute=N/A");
}
