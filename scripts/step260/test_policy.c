#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "gemma_tokenizer.h"
#include "gemma_profile.h"
#include "boot_config.h"
static GTToken tokens[262145];
static float logits[262208];
int main(void){
 const char *names[]={"<bos>","<eos>","<start_of_turn>","<end_of_turn>","<start_of_image>","<end_of_image>","<image_soft_token>"};
 unsigned ids[]={2,1,105,106,255999,256000,262144};
 unsigned char pool[128];size_t used=0;
 for(unsigned i=0;i<7;i++){size_t n=strlen(names[i]);memcpy(pool+used,names[i],n);tokens[ids[i]]=(GTToken){used,n,1};used+=n;}
 GT gt={.pool=pool,.tokens=tokens,.count=262145};
 assert(gt_4b_text_profile(&gt));tokens[255999].flags=0;assert(!gt_4b_text_profile(&gt));tokens[255999].flags=1;gt.count=262144;assert(!gt_4b_text_profile(&gt));gt.count=262145;
 for(uint32_t i=0;i<262209;i++){
   assert(gt_text_safe(&i,1,262144)==(i<262144));
   assert(gt_text_safe(&i,1,262208)==(i<262144&&i!=255999&&i!=256000));
 }
 assert(!gt_text_safe(ids,1,262207));
 for(unsigned i=0;i<262208;i++)logits[i]=-20;
 logits[255999]=logits[256000]=logits[262144]=logits[262207]=500;logits[11]=logits[13]=-1;
 assert(gt_text_argmax(logits,262208)==11);logits[262143]=0;assert(gt_text_argmax(logits,262208)==262143);
 union{uint32_t u;float f;} nan={.u=0x7fc00000};logits[7]=nan.f;assert(gt_text_argmax(logits,262208)==UINT32_MAX);
 assert(gt_text_argmax(logits,262144)==UINT32_MAX);
 puts("PASS: strict special-ID profile, all 262209 ID boundaries, masked argmax/ties/nonfinite");
 unsigned h[32]={0x4c4d5341,4,2560,10240,34,8,4,256,262208,2048};h[15]=7;h[28]=2;h[29]=1024;
 assert(gemma_v4_prefix(h));h[6]=1;assert(!gemma_v4_prefix(h));h[6]=4;h[1]=3;assert(!gemma_v4_prefix(h));
 assert(model_profile(3,640,18)==2&&model_profile(3,1152,26)==3&&model_profile(2,2048,28)==1&&model_profile(4,2560,34)==4&&model_profile(4,2560,26)==0);
 BootConfig c=config_defaults();char cfg[]="[Boot]\nModelSelect=AUTO\nDefaultModel=GEMMA4B\n";assert(config_parse(cfg,&c)&&c.model==4&&c.auto_select==1);
 char invalid[]="[Boot]\nDefaultModel=GEMMA12B\n";assert(!config_parse(invalid,&c)&&c.model==4);
 puts("PASS: loader prefix, 4 model IDs, CONFIG.INI acceptance/atomic rejection");
 return 0;
}
