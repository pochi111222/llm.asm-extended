/* STEP193: deterministic per-layer and full-logits regression across cores. */
static U smp_layer_hash[2][50][34],smp_logits_hash[2][32];
static unsigned smp_tokens[2][32],smp_counts[2];
static int gemma_smp_test(void){
 static const unsigned prompts[2][18]={{2,105,2364,107,85141,106,107,105,4368,107},{2,105,2364,107,25057,237010,184492,236945,71394,142122,113040,15142,236924,106,107,105,4368,107}};
 const U *sizes=gemma.sizes;
 U baseline=free_bytes(),hz=parallel_hz;
 for(unsigned c=1;c<=online_cores;c++){
  inference_cores=c;field("SMP_TEST_CORES: ",c);
  for(unsigned test=0;test<2;test++){
   U p=(U)gemma.arena;
   for(unsigned i=0;i<13;i++){for(unsigned j=0;j<8;j++){((U*)p)[j]=0xA55A39C7D24E81B6ULL;((U*)(p+64+sizes[i]))[j]=0xA55A39C7D24E81B6ULL;}for(U j=0;j<sizes[i]/8;j++)((U*)(p+64))[j]=0;p+=sizes[i]+128;}
   if(p!=(U)gemma.arena+gemma.arena_bytes||!ap_set_awake(c))return 0;
   unsigned n=test?18:10,count=0,token=0,pos=0;U start=ticks(),jobs=parallel_jobs,att=attention_jobs;
   for(;pos<n+31;pos++){
    if(pos<n)token=prompts[test][pos];
    if(!gemma_embed(&gemma,token))return 0;
    for(unsigned l=0;l<gemma.layers;l++){
     if(!gemma_forward_layer(&gemma,l,pos))return 0;
     U off=((U)l*gemma.context+pos)*gemma.kv_heads*256;
     U h=checksum((unsigned char*)gemma.x,4ULL*gemma.dim)^checksum((unsigned char*)(gemma.k+off),1024ULL*gemma.kv_heads)^checksum((unsigned char*)(gemma.v+off),1024ULL*gemma.kv_heads);
     if(c==1)smp_layer_hash[test][pos][l]=h;else if(h!=smp_layer_hash[test][pos][l]){field("Mismatch position: ",pos);field("Mismatch layer: ",l);return 0;}
    }
    if(pos+1<n)continue;
    if(!gemma_finish(&gemma))return 0;
    for(unsigned i=0;i<gemma.vocab;i++){union{float f;unsigned u;} b={.f=gemma.logits[i]};if((b.u&0x7f800000)==0x7f800000)return 0;}
    U h=checksum((unsigned char*)gemma.logits,4ULL*gemma.vocab);token=gemma.vocab==262144?(unsigned)argmax_f32(gemma.logits,262144):gt_text_argmax(gemma.logits,gemma.vocab);
    if(!gt_text_safe(&token,1,gemma.vocab))return 0;
    if(gemma.dim==640&&count==0&&h!=(test?0xD0292F584204CC95ULL:0x17C17D73833E5E3AULL)){msg("[FAIL] v1.4.0 prefill baseline\r\n");return 0;}
    if(c==1){smp_logits_hash[test][count]=h;smp_tokens[test][count]=token;}else if(count>=smp_counts[test]||h!=smp_logits_hash[test][count]||token!=smp_tokens[test][count])return 0;
    field("SMP_LOGITS_HASH: ",h);field("SMP_TOKEN: ",token);
    if(++count==32||token==1||token==106)break;
   }
   U elapsed=ticks()-start;if(!ap_set_awake(1))return 0;
   if(c==1)smp_counts[test]=count;else if(count!=smp_counts[test])return 0;
   if(c>1&&(! (parallel_jobs-jobs)||!(attention_jobs-att)))return 0;
   p=(U)gemma.arena;for(unsigned i=0;i<13;i++){for(unsigned j=0;j<8;j++)if(((U*)p)[j]!=0xA55A39C7D24E81B6ULL||((U*)(p+64+sizes[i]))[j]!=0xA55A39C7D24E81B6ULL)return 0;p+=sizes[i]+128;}
   for(unsigned l=0;l<gemma.layers;l++){U off=((U)l*gemma.context+pos+1)*gemma.kv_heads*256;U bytes=(gemma.context-pos-1ULL)*1024*gemma.kv_heads;if(!zero_range((U)(gemma.k+off),bytes)||!zero_range((U)(gemma.v+off),bytes))return 0;}
   if(free_bytes()!=baseline)return 0;
   field("SMP_CASE: ",test);field("SMP_COUNT: ",count);field("SMP_MATMUL_JOBS: ",parallel_jobs-jobs);field("SMP_ATTN_JOBS: ",attention_jobs-att);
   stats("SMP_TEST total ",pos+1,pos+1,elapsed,hz);msg("\r\n[PASS] Gemma SMP case hashes, tokens, guards and future KV\r\n");
  }
 }
 inference_cores=1;gclear();msg("[PASS] Gemma SMP regression complete\r\n");return 1;
}
