/* STEP187: bounded text history, exact template rebuild, KV prefix reuse.
 * No allocation after boot. Generated text is emitted after decoding the turn
 * so byte-fallback UTF-8 sequences are not split by serial metadata. */
static GTMessage gm[64];
static unsigned char ghist[16384], grender[16384], ganswer[65536];
static uint32_t gcache[GEMMA_CTX], ggen[1024];
static unsigned gcount,gused,gpos;
static int gstep(unsigned token,unsigned pos,int logits){
 if(!gemma_embed(&gemma,token))return 0;
 for(unsigned l=0;l<gemma.layers;l++)if(!gemma_forward_layer(&gemma,l,pos))return 0;
 return !logits||gemma_finish(&gemma);
}
static void gclear(void){gcount=gused=gpos=0;}
static void gemma_chat_loop(void){
 U hz=timer_hz(),baseline=free_bytes();int trace=0;
 msg("Interactive Gemma3 Chat (selectable cores; /clear /mem /cpu /backend /bench /net /trace /notrace /cores /ls /cat /model /halt /help)\r\n");
 for(;;){
  msg("\r\nasm-llm> ");if(!readline()){msg("[chat] input rejected\r\n");continue;}if(!line[0])continue;
  if(eq(line,"/clear")||eq(line,"/new")||eq(line,"/reset")){gclear();msg("[chat] history cleared (ctx=0/");dec(runtime_config.context);msg(")\r\n");continue;}
  if(eq(line,"/halt")||eq(line,"/quit")||eq(line,"exit")){msg("[DONE] Power off VM.\r\n");return;}
  if(eq(line,"/trace")||eq(line,"/notrace")){trace=eq(line,"/trace");msg(trace?"[trace] enabled\r\n":"[trace] disabled\r\n");continue;}
  if(bootfs_command(line))continue;
  if(model_switch_command(line)){baseline=free_bytes();continue;}
  if(eq(line,"/cpu")){cpu_report();continue;}
  if(eq(line,"/backend")){numeric_report();continue;}
  if(eq(line,"/bench")){cpu_bench(1);continue;}
  if(eq(line,"/net")){network_report();continue;}
  if(eq(line,"/mem")){const RamFile *f=ramfs_open(&bootfs,"/MODEL.ASMBIN");field("Model bytes: ",f?f->bytes:0);field("Arena bytes: ",gemma.arena_bytes);field("KV cache bytes: ",2*gemma.kv_bytes);field("Attention scratch bytes: ",gemma.sizes[11]);field("Allocator free bytes: ",free_bytes());vm_report();msg("ctx=");dec(gpos);put('/');dec(runtime_config.context);msg("\r\n");continue;}
  {unsigned requested;int cmd=cpu_command(line,inference_cores,online_cores,&requested);
   if(cmd){if(cmd<0){msg("[cores] CPU unavailable or invalid count\r\n");continue;}inference_cores=requested;msg("[cores] inference cores=");dec(inference_cores);msg(" online=");dec(online_cores);msg("\r\n");continue;}}

  if(eq(line,"/nothink")){msg("[mode] think=0\r\n");continue;}
  if(eq(line,"/help")||line[0]=='/'){msg("/clear /mem /cpu /backend /bench /net /trace /notrace /cores 1-32 /nothink /ls /cat /CONFIG.INI /model /halt /help\r\n");continue;}
  if(!model_ready){msg("[model] no model loaded; use /model\r\n");continue;}
  if(!utf8_ok((unsigned char*)line)){msg("[chat] invalid UTF-8\r\n");continue;}
  unsigned len=(unsigned)str_len(line);int n=-1;
  if(gcount+2<=64&&len<=sizeof(ghist)-gused){
   for(unsigned i=0;i<len;i++)ghist[gused+i]=(unsigned char)line[i];
   gm[gcount]=(GTMessage){0,ghist+gused,len};
   int r=gt_chat_render(gm,gcount+1,1,grender,sizeof(grender));
   if(r>=0)n=gt_encode(&gt,grender,r,gt_ids,sizeof(gt_ids)/sizeof(*gt_ids),0);
  }
  if(n<=0||n>=runtime_config.context-2||!gt_text_safe(gt_ids,n,gemma.vocab)){msg("[chat] prompt invalid or context full; use /clear\r\n");continue;}
  /* Keep only the exact common prefix; recompute last prompt token for logits. */
  unsigned prefix=0;while(prefix<gpos&&prefix+1<(unsigned)n&&gcache[prefix]==gt_ids[prefix])prefix++;
  if(trace){field("TRACE_START_POS: ",prefix);token_csv("PROMPT_TOKENS:",gt_ids,n);}
  if(!web_try_lock(&shared_api)){msg("[chat] inference busy\r\n");continue;}
  if(!ap_set_awake(inference_cores))goto fail;
  U jobs=parallel_jobs,att=attention_jobs;
  U start=ticks();gpos=prefix;
  for(unsigned i=prefix;i<(unsigned)n;i++){if(!gstep(gt_ids[i],i,i+1==(unsigned)n))goto fail;gcache[gpos++]=gt_ids[i];network_pump();}
  U pre=ticks()-start;
  if(trace)field("PREFILL_LOGITS_FNV1A64: ",checksum((unsigned char*)gemma.logits,4ULL*gemma.vocab));
  unsigned count=0,passes=0;start=ticks();
  while(count<runtime_config.max_tokens&&gpos<runtime_config.context-1){
   unsigned next=gemma.vocab==262144?(unsigned)argmax_f32(gemma.logits,262144):gt_text_argmax(gemma.logits,gemma.vocab);
   if(!gt_text_safe(&next,1,gemma.vocab))goto fail;
   if(next==1||next==106)break;
   ggen[count++]=next;
   if(!gstep(next,gpos,1))goto fail;
   gcache[gpos++]=next;passes++;network_pump();
  }
  U elapsed=ticks()-start;
  if(!ap_set_awake(1))goto fail;
  int bytes=gt_decode(&gt,ggen,count,ganswer,sizeof(ganswer)-1,1);
  if(bytes<0)goto fail;
  /* Replace invalid UTF-8 bytes, and suppress NUL/control bytes on serial. */
  unsigned w=0;
  for(unsigned i=0;i<(unsigned)bytes;){unsigned c=ganswer[i],k=c<128?1:c>=194&&c<=223?2:c>=224&&c<=239?3:c>=240&&c<=244?4:0;int ok=k&&i+k<=(unsigned)bytes;
   for(unsigned j=1;ok&&j<k;j++)if((ganswer[i+j]&192)!=128)ok=0;
   if(ok&&k>=3&&((c==224&&ganswer[i+1]<160)||(c==237&&ganswer[i+1]>=160)||(c==240&&ganswer[i+1]<144)||(c==244&&ganswer[i+1]>=144)))ok=0;
   if(!ok){put('?');ganswer[w++]='?';i++;continue;}
   if(c<32&&c!=10&&c!=9){i++;continue;}
   for(unsigned j=0;j<k;j++){unsigned char b=ganswer[i++];put(b);ganswer[w++]=b;}
  }
  msg("\r\n");if(trace)token_csv("GEN_TOKENS:",ggen,count);
  stats("[asm-llm-os] prefill ",n-prefix,n-prefix,pre,hz);msg("\r\n");stats("[asm-llm-os] decode ",count,passes,elapsed,hz);msg("\r\n");
  msg("[smp] parallel matmul jobs: ");dec(parallel_jobs-jobs);msg("\r\n[smp] parallel attention jobs: ");dec(attention_jobs-att);msg("\r\n");
  gused+=len;gcount++;
  if(w>sizeof(ghist)-gused){gclear();msg("[chat] history storage full; cleared\r\n");}
  else{for(unsigned i=0;i<w;i++)ghist[gused+i]=ganswer[i];gm[gcount++]=(GTMessage){1,ghist+gused,w};gused+=w;}
  msg("[chat] ctx=");dec(gpos);put('/');dec(runtime_config.context);msg("\r\n");
  if(free_bytes()!=baseline)goto fail;
  web_unlock(&shared_api);
  continue;
 fail: web_unlock(&shared_api); msg("[FAIL] Gemma interactive inference or memory invariant\r\n");return;
 }
}
