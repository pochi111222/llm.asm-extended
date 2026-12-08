#!/usr/bin/env python3
"""One command per booted model. Keep every child result and host-load sample."""
import argparse, datetime, json, os, shutil, subprocess, sys, threading, time
from pathlib import Path
from run_batch import MODELS

def utc(): return datetime.datetime.now(datetime.timezone.utc).isoformat()

def monitor(stop, path):
    with path.open('w', encoding='utf-8') as f:
        try:
            import psutil
        except ImportError:
            f.write(json.dumps({'utc':utc(),'error':'psutil not installed; host load unavailable'})+'\n');return
        # Windows psutil may omit busy_time. Read/write service time is not disk busy %.
        psutil.cpu_percent(); prev=psutil.disk_io_counters(perdisk=True) or {}; last=time.monotonic()
        while not stop.wait(1):
            now=time.monotonic(); disks=psutil.disk_io_counters(perdisk=True) or {}; vm=psutil.virtual_memory(); swap=psutil.swap_memory()
            row={'utc':utc(),'monotonic':now,'cpu_pct':psutil.cpu_percent(),'ram_available':vm.available,'ram_pct':vm.percent,'swap_used':swap.used,'swap_in':swap.sin,'swap_out':swap.sout,'disks':{}}
            for name,d in disks.items():
                old=prev.get(name)
                if old:
                    row['disks'][name]={k:getattr(d,k)-getattr(old,k) for k in ('read_bytes','write_bytes','read_time','write_time') if hasattr(d,k)}
                    if hasattr(d,'busy_time'): row['disks'][name]['busy_pct']=100*(d.busy_time-old.busy_time)/((now-last)*1000)
            f.write(json.dumps(row)+'\n');f.flush();prev=disks;last=now

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('url');p.add_argument('--model',choices=MODELS,required=True);p.add_argument('--pipe',default=r'\\.\pipe\llmasm-uefi');p.add_argument('--rounds',type=int,default=100,help='sequential inference count; default 100');a=p.parse_args()
    if not 20<=a.rounds<=1000:p.error('rounds must be 20..1000')
    out=Path.cwd()/('release-'+a.model+'-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'));out.mkdir();root=Path(__file__).resolve().parent
    stop=threading.Event();th=threading.Thread(target=monitor,args=(stop,out/'host-load.jsonl'),name='host-load');th.start();results={}
    try:
        for script,extra in [('run_batch.py',['--rounds',str(a.rounds)]),('run_concurrent.py',[])]:
            print('===== '+script+' =====',flush=True);started=utc()
            # -u and UTF-8 preserve Japanese and real-time progress.
            rc=subprocess.call([sys.executable,'-u',str(root/script),a.url,'--model',a.model,'--pipe',a.pipe,*extra],cwd=out,env={**os.environ,'PYTHONIOENCODING':'utf-8'})
            results[script]={'exit_code':rc,'started_utc':started,'ended_utc':utc()}
    finally:
        stop.set();th.join();(out/'release-summary.json').write_text(json.dumps({'model':a.model,'results':results,'release_ready':False,'notes':['Host load is observational; disk busy_pct absent if OS does not report busy_time','Boot, configuration, real browser and final release review remain separate']},indent=2),encoding='utf-8')
        z=shutil.make_archive(str(out),'zip',out.parent,out.name);print('RELEASE EVIDENCE:',z,flush=True)
    return int(len(results)!=2 or any(v['exit_code'] for v in results.values()))
if __name__=='__main__':raise SystemExit(main())
