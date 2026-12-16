/* Runtime Gemma v3 replacement. Old weights and workspaces are returned to
 * the allocator before a new body is downloaded; failed downloads leave a
 * responsive model-less shell that can retry. BSP owns all transitions. */
static int switch_adopted;
static int boot_model_adopt(BOOTINFO *bi){
 U a=bi->model_address,n=(bi->model_bytes+4095)&~4095ULL,b=a+n;
 if(a<HIGH||(a&4095)||!n||b<a||!id_span(LIMIT,a,n))return 0;
 unsigned found=0;
 for(U i=0;i<bi->map_bytes;i+=bi->descriptor_bytes){
  DESC *d=(DESC*)(bi->map_address+i);
  if(d->pages>(~0ULL-d->phys)/4096)return 0;
  U end=d->phys+d->pages*4096;
  if(a<end&&d->phys<b){if(d->type!=2||d->phys>a||end<b)return 0;found++;}
 }
 if(found!=1||vm_test_pm.nu==PM_CAP)return 0;
 for(unsigned i=0;i<vm_test_pm.nf;i++)if(a<vm_test_pm.free[i].end&&vm_test_pm.free[i].base<b)return 0;
 for(unsigned i=0;i<vm_test_pm.nu;i++)if(a<vm_test_pm.used[i].end&&vm_test_pm.used[i].base<b)return 0;
 vm_test_pm.used[vm_test_pm.nu++]=(struct pm_range){a,b};
 return 1;
}
static int gemma_release_runtime(void){
 void *arena=gemma.arena;U bytes=gemma.arena_bytes;
 void *tok=gt_owned_arena;U tokbytes=gt_owned_bytes;
 gemma=(GemmaRuntime){0};gt=(GT){0};gt_owned_arena=0;gt_owned_bytes=0;gclear();
 if(tok&&inference_release(tok,tokbytes))return 0;
 if(arena&&inference_release(arena,bytes))return 0;
 return 1;
}
static int release_current_model(void){
 if(!ap_set_awake(1))return 0;
 model_ready=0;shared_api.model="none";
 const RamFile *f=ramfs_open(&bootfs,"/MODEL.ASMBIN");
 U pa=f?(U)f->data:0,n=f?f->bytes:0;
 if(!gemma_release_runtime())return 0;
 if(f){
  if(!ramfs_remove(&bootfs,"/MODEL.ASMBIN")||!pm_release(&vm_test_pm,pa,(n+4095)/4096))return 0;
  field("[model] released weight bytes: ",n);
 }
 field("[model] free after unload: ",free_bytes());
 return 1;
}
static int model_switch_command(const char *cmd){
 const char *name=0,*meta=0,*path=0;unsigned dim=0;
 if(eq(cmd,"/model")){
  msg("[model] active: ");msg(model_ready?shared_api.model:"none");
  msg("\r\n[model] /model gemma3-270m | /model gemma3-1b\r\n");return 1;
 }
 if(eq(cmd,"/model gemma3-270m")){name="gemma3-270m";meta="/models/gemma3-270m.meta";path="/models/gemma3-270m.asmbin";dim=640;}
 else if(eq(cmd,"/model gemma3-1b")){name="gemma3-1b";meta="/models/gemma3-1b.meta";path="/models/gemma3-1b.asmbin";dim=1152;}
 else return 0;
 if(!switch_adopted){msg("[model] runtime replacement unavailable for this boot model\r\n");return 1;}
 if(!web_try_lock(&shared_api)){msg("[model] inference busy\r\n");return 1;}
 unsigned char m[16];U hash=0,pa=0,pages=0,bytes=0;
 if(!pull_file(meta,m,sizeof(m),&hash)){msg("[model] metadata unavailable; current model retained\r\n");goto done;}
 bytes=get64(m,0);U expected=get64(m,8);
 if(bytes<128||bytes>0x80000000ULL||!expected){msg("[model] invalid metadata; current model retained\r\n");goto done;}
 if(!release_current_model())goto fatal;
 pages=(bytes+4095)/4096;
 if(!pm_alloc(&vm_test_pm,pages,4096,&pa)){msg("[model] insufficient contiguous RAM; retry with smaller model\r\n");goto done;}
 if(!id_span(LIMIT,pa,bytes)||!pull_file(path,(void*)pa,bytes,&hash)||hash!=expected){
  msg("[model] download/checksum failed; no model loaded\r\n");goto failed;
 }
 const void *model=(const void*)pa;
 if(get32(model,8)!=dim||!gemma_layout(model,bytes)){msg("[model] layout/profile rejected\r\n");goto failed;}
 struct workspace_plan wp;U tokneed=gt_json_arena_bytes(get64(model,get64(model,64)));
 if(!ws_gemma(get32(model,8),get32(model,12),get32(model,16),get32(model,20),get32(model,24),get32(model,32),runtime_config.context,&wp)||
    !tokneed||tokneed>~0ULL-128||!ws_fits(vm_live_free(),wp.total,tokneed+128)||
    !gemma_init_context(&gemma,model,bytes,inference_allocate,runtime_config.context)||!gt_boot(model,gemma.vocab)){
  msg("[model] runtime initialization failed\r\n");goto failed;
 }
 if(!ramfs_add(&bootfs,"/MODEL.ASMBIN",model,bytes,hash))goto failed;
 model_ready=1;shared_api.model=name;gclear();numeric_activate(1);
 msg("[model] SWITCH_OK ");msg(name);msg("\r\n");field("[model] active weight FNV1a64: ",hash);field("[model] free after load: ",free_bytes());
 goto done;
 failed:
 if(!gemma_release_runtime()||!pm_release(&vm_test_pm,pa,pages))goto fatal;
 field("[model] free after failed load: ",free_bytes());
 done: web_unlock(&shared_api);return 1;
 fatal: web_fault(&shared_api);msg("[FATAL] model ownership inconsistency; reboot required\r\n");for(;;)idle();
}
