#include "../../surface/uefi.h"
#include "model.h"
struct guid{uint32_t a;uint16_t b,c;uint8_t d[8];};
static struct guid fs_guid={0x964e5b22,0x6459,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
static struct guid fi_guid={0x09576e92,0x6d3f,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
struct file;
struct file{
 uint64_t rev;
 EStatus (*open)(struct file *,struct file **,Char16 *,uint64_t,uint64_t);
 EStatus (*close)(struct file *);
 void *del;
 EStatus (*read)(struct file *,uint64_t *,void *);
 void *write,*getpos,*setpos;
 EStatus (*info)(struct file *,void *,uint64_t *,void *);
};
struct fs{uint64_t rev;EStatus (*root)(struct fs *,struct file **);};
static Char16 name[]={'\\','M','O','D','E','L','.','A','S','M','B','I','N',0};
static uint64_t fileinfo[512];
static unsigned char header[128];
static int read_exact(struct file *f,unsigned char *p,uint64_t n){
 while(n){
  uint64_t req=n>4*1024*1024?4*1024*1024:n,got=req;
  if(f->read(f,&got,p)||!got||got>req)return 0;
  p+=got;n-=got;
 }
 return 1;
}
int surface_load(Handle image,struct efi_bs *bs,struct ak_bootinfo *bi,
    int (*alloc)(struct efi_bs *,uint64_t,uint64_t *),ak_msg_fn msg,ak_field_fn field){
 struct loaded_image {uint32_t rev;Handle parent;void *system;Handle device;};
 static struct guid li_guid={0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0,0xa0,0xc9,0x69,0x72,0x3b}};
 struct loaded_image *li=0;struct fs *fs=0;struct file *root=0,*file=0;
 if(bs->handle(image,&li_guid,(void **)&li)||!li||!li->device||bs->handle(li->device,&fs_guid,(void **)&fs)||!fs||fs->root(fs,&root)||!root||root->open(root,&file,name,1,0)||!file)goto fail;
 uint64_t info_n=sizeof fileinfo;
 if(file->info(file,&fi_guid,&info_n,fileinfo)||info_n<24)goto fail;
 uint64_t n=fileinfo[1];
 if(n<128||n>AK_MODEL_LIMIT||!read_exact(file,header,128))goto fail;
 struct workspace_plan plan;
 if(!ak_model_header(header,n,&plan)){msg("[FAIL] MODEL unsupported profile (Gemma v3 270M/1B Q8 only)\n");goto fail;}
 bi->model_bytes=n;bi->model_pages=ak_rounded(n)/AK_PAGE;
 field("MODEL bytes: ",n);
 if(!alloc(bs,bi->model_pages,&bi->model_base))goto fail;
 unsigned char *model=(unsigned char *)(uintptr_t)bi->model_base;
 for(unsigned i=0;i<128;i++)model[i]=header[i];
 /* Progress only between firmware reads, before the final map. */
 for(uint64_t off=128;off<n;){
  uint64_t chunk=n-off;if(chunk>64*1024*1024)chunk=64*1024*1024;
  if(!read_exact(file,model+off,chunk))goto fail;
  off+=chunk;field("MODEL loaded bytes: ",off);
 }
 file->close(file);root->close(root);file=0;root=0;
 bi->model_hash=ak_fnv64(model,n,AK_FNV_START);
 uint64_t len=ak_tok_len(model,n),tok=ak_tok_bytes(len);
 if(!tok)goto fail;
 bi->runtime_bytes=ak_rounded(plan.total);
 bi->tokenizer_bytes=ak_rounded(tok);
 if(!alloc(bs,bi->runtime_bytes/AK_PAGE,&bi->runtime_base)||
    !alloc(bs,bi->tokenizer_bytes/AK_PAGE,&bi->tokenizer_base))goto fail;
 field("MODEL address: ",bi->model_base);field("MODEL FNV1A64: ",bi->model_hash);
 field("MODEL runtime arena bytes: ",bi->runtime_bytes);field("MODEL tokenizer arena bytes: ",bi->tokenizer_bytes);
 msg("[PASS] ARM64 UEFI real ASMBIN loaded / arenas reserved\n");return 1;
 fail:
 if(file)file->close(file);
 if(root)root->close(root);
 msg("[FAIL] ARM64 model admission / read / allocation\n");return 0;
}
