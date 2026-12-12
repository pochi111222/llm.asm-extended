#!/usr/bin/env python3
"""STEP260 build/model evidence runner, no VM actions; every attempt has its own evidence directory."""
import argparse, hashlib, json, os, shutil, subprocess, sys, time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
REPO='google/gemma-3-4b-it'
REV='dbd91bbaf64a0e591f4340ce8b66fd1dba9ab6bd'
MODEL=ROOT/'models'/'gemma-3-4b-it-v180'/REV
META=('config.json','generation_config.json','tokenizer.json','tokenizer_config.json','chat_template.json','added_tokens.json','special_tokens_map.json','model.safetensors.index.json','processor_config.json','preprocessor_config.json')
ISO='asm-llm-ext-v1.8.0-step260-lab'
VARIANTS={'normal':('0','0','0',''),'boot':('1','0','0','-boot-test'),'gemma_numeric':('1','1','0','-selftest'),'gemma_smp':('1','0','1','-boot-test-smp-test')}
GIB=1024**3
CONFIG='''[Runtime]\nContextSize=2048\nCores=4\nMaxTokens=64\n[Boot]\nModelSelect=MENU\nDefaultModel=AUTO\n[Network]\nEnabled=1\nDHCP=1\nIPAddress=0.0.0.0\nSubnetMask=0.0.0.0\nGateway=0.0.0.0\n[Web]\nEnabled=1\nPort=8080\n'''
def need(ok,msg):
    if not ok: raise RuntimeError(msg)
def sha(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        for b in iter(lambda:f.read(1024*1024),b''): h.update(b)
    return h.hexdigest()
def dump(p,d):
    p.write_text(json.dumps(d,indent=2,ensure_ascii=False)+'\n')
def read(p): return json.loads(p.read_text())
def source_sha():
    h=hashlib.sha256()
    for name in ('04-uefi-loader','shared','scripts','validation/gemma-tokenizer'):
        for p in sorted((ROOT/name).rglob('*')):
            if p.is_file() and '__pycache__' not in p.parts and p.suffix!='.pyc':
                h.update(str(p.relative_to(ROOT)).encode()+b'\0'+bytes.fromhex(sha(p)))
    return h.hexdigest()
def space(minimum,where=ROOT):
    # WSL VHD filesystem capacity is not the Windows backing storage capacity.
    for p in (where,Path('/mnt/c/work')):
        if p.exists(): need(shutil.disk_usage(p).free>=minimum*GIB,f'Need {minimum} GiB available on {p}; not deleting files automatically')
def tools(names):
    missing=[n for n in names if not shutil.which(n)]; need(not missing,'Missing tools: '+', '.join(missing))
def log(cmd,p,env=None,cwd=ROOT):
    print(f'Running {p.name}',flush=True)
    with p.open('x') as f:
        proc=subprocess.Popen([str(x) for x in cmd],cwd=cwd,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,errors='replace')
        for line in proc.stdout:
            f.write(line); f.flush(); print(line,end='',flush=True)
        rc=proc.wait()
    need(rc==0,f'exit {rc}; see {p}')
def metadata_hashes(): return {n:sha(MODEL/n) for n in META}
def download(names):
    os.environ.setdefault('HF_HUB_DISABLE_XET','1')
    from huggingface_hub import snapshot_download
    snapshot_download(repo_id=REPO,revision=REV,local_dir=MODEL,allow_patterns=list(names),max_workers=1,token=True)
    need(all((MODEL/n).is_file() for n in names),'Downloaded files missing')
def check_metadata(s):
    p=s/'metadata.json'; need(p.exists(),'Run metadata first'); d=read(p)
    need(d['revision']==REV and d['files']==metadata_hashes(),'Metadata changed; new session required')
def build(s):
    tools(('gcc','clang','lld-link','ld.lld','nasm','python3','awk','file','truncate','mkfs.vfat','mmd','mcopy','xorriso'))
    space(2)
    log(['bash','scripts/test_step260_host.sh'],s/'host260.log')
    log([sys.executable,'-B','scripts/step260/test_runner.py'],s/'runner-test.log')
    log(['bash','scripts/test_step259_host.sh'],s/'host259.log')
    log(['bash','scripts/build_step255e_objects.sh'],s/'objects.log')
    out=s/'iso'; out.mkdir(); result={}
    for name,(b,g,m,suffix) in VARIANTS.items():
        env=os.environ.copy(); env.pop('ISO_CONFIG',None); env.update(BOOT_SELFTEST=b,GEMMA_SELFTEST=g,GEMMA_SMP_TEST=m,UEFI_OUT_DIR=str(out))
        log(['bash','04-uefi-loader/build.sh'],s/f'build-{name}.log',env)
        p=out/(ISO+suffix+'.iso'); report=read(p.with_suffix('.verified.json')); digest=sha(p)
        need(digest==report['iso_sha256'],'ISO hash mismatch'); result[name]={'name':p.name,'sha256':digest,'elf_memory_bytes':report['elf_memory_bytes']}
    dump(s/'build.json',{'gates':result,'host260':'PASS','host259':'PASS','objects':'PASS','VM':'NOT_RUN'})
def disk(s,model):
    tools(('mformat','mcopy','mtype','qemu-img')); raw=s/'gemma4b.raw'; vmdk=s/'gemma4b.vmdk'
    import struct
    n=model.stat().st_size; need(192<=n<2**32,'Single FAT32 file limit exceeded; no disk generated')
    sectors=((n+256*1024**2+511)//512+2047)//2048*2048
    with raw.open('xb') as f:
        f.truncate((2048+sectors)*512); m=bytearray(512); struct.pack_into('<B3sB3sII',m,446,0,b'\0\2\0',0x0c,b'\xfe\xff\xff',2048,sectors); m[510:]=b'\x55\xaa'; f.write(m)
    img=str(raw)+'@@1048576'
    log(['mformat','-i',img,'-F','-T',sectors,'-h','255','-s','63','-H','2048','-v','LLMMODEL','::'],s/'fat-format.log')
    log(['mcopy','-i',img,model,'::/MODEL.ASMBIN'],s/'fat-copy.log')
    expected=sha(model); h=hashlib.sha256(); proc=subprocess.Popen(['mtype','-i',img,'::/MODEL.ASMBIN'],stdout=subprocess.PIPE)
    for b in iter(lambda:proc.stdout.read(1024*1024),b''): h.update(b)
    need(proc.wait()==0 and h.hexdigest()==expected,'FAT content hash mismatch')
    log(['qemu-img','convert','-f','raw','-O','vmdk','-o','subformat=monolithicSparse',raw,vmdk],s/'vmdk-convert.log')
    log(['qemu-img','compare','-f','raw','-F','vmdk',raw,vmdk],s/'vmdk-compare.log')
    dump(s/'disk.json',{'asmbin_sha256':expected,'vmdk_sha256':sha(vmdk),'bytes':vmdk.stat().st_size,'fat_content':'PASS','qemu_compare':'PASS'})
    # Retain original and image for diagnostics; no automatic deletion.
def check_build(s):
    need((s/'build.json').exists(),'Build gate required before large download')
    b=read(s/'build.json'); need(set(b['gates'])==set(VARIANTS),'Build variants missing')
    need(all(b.get(k)=='PASS' for k in ('host260','host259','objects')),'Host build gates incomplete')
    for name,(_,_,_,suffix) in VARIANTS.items():
        g=b['gates'][name]; need(g['name']==ISO+suffix+'.iso','Unexpected ISO name')
        p=s/'iso'/g['name']; need(sha(p)==g['sha256']==read(p.with_suffix('.verified.json'))['iso_sha256'],'ISO hash mismatch: '+name)
    return b

def prepare(s):
    check_metadata(s); check_build(s)
    tools(('mformat','mcopy','mtype','qemu-img'))
    space(30); idx=read(MODEL/'model.safetensors.index.json'); shards=sorted(set(idx['weight_map'].values()))
    need(shards==['model-00001-of-00002.safetensors','model-00002-of-00002.safetensors'],'Unexpected official shard inventory')
    download(shards); dump(s/'weights.json',{n:sha(MODEL/n) for n in shards}); check_metadata(s)
    out=s/'gemma-3-4b-it-q8_0.asmbin'; cmd=[sys.executable,'-B','scripts/export_gemma_v180.py']
    for mode in ('plan','export','verify'):
        log(cmd+[mode,'--model-dir',MODEL,'--out',out,'--rows','256'],s/f'weights-{mode}.log')
    disk(s,out)
    # Use existing config-disk script in an isolated scratch tree (fixed relative output).
    config=s/'CONFIG.INI'; config.write_text(CONFIG); scratch=s/'config-work'; (scratch/'04-uefi-loader').mkdir(parents=True)
    script=scratch/'04-uefi-loader'/'make-config-disk.sh'; shutil.copy2(ROOT/'04-uefi-loader'/'make-config-disk.sh',script)
    log(['bash',script,config],s/'config-disk.log',cwd=scratch)
    cfg=scratch/'build/uefi/config-disk.vmdk'; raw=scratch/'build/uefi/config-disk.raw'
    need(subprocess.check_output(['mtype','-i',str(raw)+'@@1048576','::/CONFIG.INI'])==config.read_bytes(),'CONFIG disk content mismatch')
    log(['qemu-img','compare','-f','raw','-F','vmdk',raw,cfg],s/'config-compare.log')
    shutil.copy2(cfg,s/'config-v180-step260.vmdk')
    dump(s/'prepared.json',{'model':'gemma3-4b','revision':REV,'status':'PASS','VM':'NOT_RUN','config_sha256':sha(s/'config-v180-step260.vmdk')})
def publish(s,d):
    need((s/'prepared.json').exists(),'prepare gate incomplete'); b=check_build(s); disk=read(s/'disk.json'); prep=read(s/'prepared.json')
    files={s/'iso'/v['name']:v['sha256'] for v in b['gates'].values()}; files.update({s/'gemma4b.vmdk':disk['vmdk_sha256'],s/'config-v180-step260.vmdk':prep['config_sha256']})
    need(not d.exists(),'Destination exists; no overwrite'); need(d.parent.is_dir(),'Destination parent missing')
    need(shutil.disk_usage(d.parent).free>=sum(p.stat().st_size for p in files)+5*GIB,'Insufficient Windows free space to publish')
    for p,h in files.items(): need(sha(p)==h,f'Artifact changed: {p}')
    d.mkdir(); manifest={}
    for p,h in files.items():
        q=d/p.name; shutil.copy2(p,q); need(sha(q)==h,'Copy hash mismatch'); manifest[q.name]=h
    dump(d/'SHA256.json',manifest); print('Published (VM NOT_RUN):',d)
def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('session',type=Path); p.add_argument('action',choices=['init','metadata','build','prepare','publish','report']); p.add_argument('--dest',type=Path); a=p.parse_args(); s=a.session.resolve()
    if a.action=='init':
        need(not s.exists(),'Session already exists'); need(s.parent.is_dir(),'Session parent missing'); s.mkdir(); dump(s/'session.json',{'source_sha256':source_sha(),'revision':REV,'created':time.strftime('%Y-%m-%dT%H:%M:%S%z'),'VM':'NOT_RUN'}); print('Initialized',s); return
    need(read(s/'session.json')['source_sha256']==source_sha(),'Source changed; create a new session')
    if a.action=='report':
        result={n:read(s/n) if (s/n).exists() else 'NOT_RUN' for n in ('session.json','metadata.json','build.json','prepared.json','disk.json')}
        result.update({p.name:read(p) for p in sorted(s.glob('*.failed.json'))}); print(json.dumps(result,indent=2)); return
    if a.action=='publish':
        need(a.dest is not None,'--dest required'); publish(s,a.dest.resolve()); return
    marker=s/f'{a.action}.started'; need(not marker.exists(),'Stage already attempted; preserve logs and create a new session'); marker.touch(exist_ok=False)
    try:
        if a.action=='metadata':
            tools(('gcc','clang')); space(2)
            import tokenizers, jinja2, numpy, huggingface_hub
            dump(s/'python-versions.json',{m.__name__:m.__version__ for m in (tokenizers,jinja2,numpy,huggingface_hub)})
            download(META)
            for cc in ('gcc','clang'): log([sys.executable,'-B','scripts/step260/check_tokenizer.py',MODEL,cc],s/f'tokenizer-{cc}.log')
            dump(s/'metadata.json',{'revision':REV,'repo':REPO,'files':metadata_hashes(),'status':'PASS'})
        elif a.action=='build': build(s)
        else: prepare(s)
    except Exception as e:
        dump(s/f'{a.action}.failed.json',{'error':str(e),'status':'FAIL'}); raise
if __name__=='__main__': main()
