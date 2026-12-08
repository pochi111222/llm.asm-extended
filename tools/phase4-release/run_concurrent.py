#!/usr/bin/env python3
"""Host-side concurrent regression for an isolated asm-llm VM. No guest changes."""
import argparse, concurrent.futures as cf, datetime, json, re, shutil, threading, time, traceback
from pathlib import Path
from run_batch import API, Serial, events, fields, net_fields, MEM_KEYS, MODELS

LONG = 'Continue explaining the history of computers in detail, including many examples and developments.'
SERIAL_TEXT = 'コンピュータの歴史を詳しく説明してください。'
SECOND = 'Hello'
PATH = '/v1/chat/completions'

class Timeline:
    def __init__(self, path):
        self.file = path.open('w', encoding='utf-8'); self.lock = threading.Lock(); self.start = time.monotonic_ns()
    def note(self, event, **data):
        with self.lock:
            t = time.monotonic_ns()
            self.file.write(json.dumps(dict(ms=(t-self.start)/1e6, utc=datetime.datetime.now(datetime.timezone.utc).isoformat(), thread=threading.current_thread().name,event=event,**data),ensure_ascii=False)+'\n'); self.file.flush()
            return t
    def close(self): self.file.close()

class ObservedSerial(Serial):
    # One thread owns the pipe; HTTP workers never read/write it.
    def command(self, s, on_write=None, on_output=None):
        while self.read(): pass
        self.log.write('\nHOST> '+s+'\n'); self.log.flush()
        if on_write: on_write()
        self.f.WriteFile(self.h,(s+'\r').encode('utf-8'))
        end=time.monotonic()+300; buf=''
        while time.monotonic()<end:
            buf+=self.read()
            if on_output: on_output(buf)
            if re.search(r'(?m)^asm-llm>[ \t\n]*\Z',buf):
                assert not re.search(r'\[(?:FAIL|FATAL)\]|\[chat\] (?:UART input lost|input rejected|inference busy|prompt invalid)',buf),buf
                return buf
            time.sleep(.005)
        raise TimeoutError('serial prompt timeout: '+s)

def valid_chat(d):
    return d['choices'][0]['message']['content'],d['choices'][0]['finish_reason']

def wait_event(e):
    if not e.wait(60): raise TimeoutError('lead did not reach trigger')

def request_status(api, timeline, label, body):
    start=timeline.note(label+'.send'); status,data=api.json(PATH,body); end=timeline.note(label+'.response',status=status,body=data)
    return status,data,start,end

def validate_peer(result, model):
    status,data,_,_=result
    if status==503:
        assert 'error' in data,data
    elif status==200:
        assert data['model']==model and data['choices'][0]['finish_reason'] in ('stop','length'),data
    else: raise AssertionError((status,data))

def collect_stream(api,timeline,signal,trigger='header'):
    timeline.note('stream.send'); c,r=api.request(PATH,api.payload(LONG,64,True)); text=[]; finish=None; done=False
    try:
        timeline.note('stream.headers',status=r.status)
        if trigger=='header' and r.status==200: signal.set()
        for k,v in events(r):
            if k=='content':
                text.append(v); timeline.note('stream.content',content=v)
                if trigger=='content': signal.set()
            elif k=='finish': finish=v; timeline.note('stream.finish',reason=v)
            elif k=='done': done=True; end=timeline.note('stream.done')
        assert done and finish in ('stop','length') and text,(done,finish,text)
        return (''.join(text),finish),end
    finally: r.close(); c.close()

def http_overlap(api,timeline,delay,trigger,reference):
    api.wait_idle(); signal=threading.Event()
    def peer():
        wait_event(signal); time.sleep(delay)
        return request_status(api,timeline,'peer',api.payload(SECOND,16))
    with cf.ThreadPoolExecutor(2,thread_name_prefix='http') as ex:
        a=ex.submit(collect_stream,api,timeline,signal,trigger); b=ex.submit(peer)
        output,end=a.result(); result=b.result()
    assert output==reference,'lead SSE differs from isolated baseline'
    validate_peer(result,api.model); api.wait_idle(); api.chat()
    return 'PASS' if result[0]==503 and result[2]<end else 'NOT_RUN: overlap not captured'

def serial_overlap(api,timeline,serial,delay,reference):
    api.wait_idle(); serial.command('/clear'); signal=threading.Event()
    def observed(buf):
        if re.search(r'AP active cores \(including BSP\): 0x0*[234]\b',buf): signal.set()
    def serial_lead():
        s=serial.command(SERIAL_TEXT,on_write=lambda:timeline.note('serial.send'),on_output=observed)
        timeline.note('serial.done',output=s); return s
    def peer():
        wait_event(signal); time.sleep(delay)
        return request_status(api,timeline,'peer',api.payload(SECOND,16))
    with cf.ThreadPoolExecutor(2,thread_name_prefix='mixed') as ex:
        a=ex.submit(serial_lead); b=ex.submit(peer)
        s=a.result(); result=b.result()
    assert serial_signature(s)==reference,'serial trace differs from isolated baseline'
    validate_peer(result,api.model); api.wait_idle(); api.chat()
    return 'PASS' if result[0]==503 else 'NOT_RUN: overlap not captured'

def serial_signature(s):
    keys=('TRACE_START_POS','PROMPT_TOKENS','PREFILL_LOGITS_FNV1A64','GEN_TOKENS')
    sig={}
    for key in keys:
        found=re.findall(r'^'+key+r':\s*([^\r\n]+)',s,re.M)
        assert len(found)==1,(key,found,s); sig[key]=found[0].strip()
    return sig

def web_to_serial(api,timeline,serial,delay,reference,serial_ref):
    api.wait_idle(); serial.command('/clear'); signal=threading.Event()
    def serial_peer():
        wait_event(signal); time.sleep(delay)
        status,health=api.json('/health'); timeline.note('serial.peer.health',status=status,body=health)
        stamps=[]
        s=serial.command(SERIAL_TEXT,on_write=lambda:stamps.append(timeline.note('serial.peer.send')))
        timeline.note('serial.peer.done',output=s)
        return s,stamps[0],health.get('status')
    with cf.ThreadPoolExecutor(2,thread_name_prefix='mixed') as ex:
        a=ex.submit(collect_stream,api,timeline,signal,'header'); b=ex.submit(serial_peer)
        output,end=a.result(); s,stamp,health=b.result()
    assert output==reference,'lead SSE differs from isolated baseline'
    assert serial_signature(s)==serial_ref,'queued serial trace differs from isolated baseline'
    api.wait_idle(); api.chat()
    return 'PASS: host-observed overlap' if health=='busy' and stamp<end else 'NOT_RUN: overlap not captured'

def done_race(api,timeline,delay,reference):
    api.wait_idle(); signal=threading.Event()
    # This intentionally sends on the first host-observed DONE, not after wait_idle.
    # The stream worker signals before closing the connection.
    def lead():
        c,r=api.request(PATH,api.payload(LONG,64,True)); chunks=[]; finish=None; done=False
        try:
            for k,v in events(r):
                if k=='content': chunks.append(v)
                elif k=='finish': finish=v
                elif k=='done': done=True; timeline.note('race.done'); signal.set()
            assert done and (''.join(chunks),finish)==reference,'race lead mismatch'
        finally: r.close(); c.close()
    def invalid():
        wait_event(signal); time.sleep(delay)
        return request_status(api,timeline,'invalid_after_done',{**api.payload(), 'model':'invalid'})
    with cf.ThreadPoolExecutor(2,thread_name_prefix='race') as ex:
        a=ex.submit(lead); b=ex.submit(invalid); a.result(); result=b.result()
    assert result[0]==400 and 'error' in result[1],result
    api.wait_idle(); s,d=api.json(PATH,{**api.payload(),'model':'invalid'}); timeline.note('invalid_after_idle',status=s,body=d)
    assert s==400 and 'error' in d,('invalid while idle',s,d)
    api.wait_idle(); api.chat()
    return 'PASS: 400 after DONE and idle'

def root_probe(api,timeline,delay,reference):
    api.wait_idle(); signal=threading.Event()
    def web():
        wait_event(signal); time.sleep(delay); timeline.note('web.root.send'); c,r=api.request('/')
        try: status=r.status; body=r.read(); timeline.note('web.root.response',status=status,bytes=len(body))
        finally: r.close(); c.close()
        if status==200: assert b'getReader' in body
        else: assert status==503,status
        return status
    with cf.ThreadPoolExecutor(2,thread_name_prefix='web-http') as ex:
        a=ex.submit(collect_stream,api,timeline,signal,'header'); b=ex.submit(web); output,_=a.result(); status=b.result()
    assert output==reference,'lead SSE differs from baseline'
    api.wait_idle(); c,r=api.request('/')
    try: assert r.status==200 and b'getReader' in r.read()
    finally: r.close(); c.close()
    return 'PASS: 503 during busy, 200 after idle' if status==503 else 'NOT_RUN: busy root request not captured (idle root OK)'

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('url'); p.add_argument('--model',required=True,choices=MODELS); p.add_argument('--pipe',default=r'\\.\pipe\llmasm-uefi'); p.add_argument('--api-only',action='store_true'); p.add_argument('--rounds',type=int,default=2); p.add_argument('--delays-ms',default='0,20,100'); a=p.parse_args()
    delays=[int(x)/1000 for x in a.delays_ms.split(',')]; assert 1<=a.rounds<=20 and 1<=len(delays)<=10 and all(0<=x<=5 for x in delays)
    folder=Path.cwd()/('concurrent-'+a.model+'-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')); folder.mkdir(); timeline=Timeline(folder/'timeline.jsonl'); api=API(a.url,a.model); results={}; serial=None; log=None; before=None; serial_ref=None; reference=None
    api.timing=timeline.note
    def check(name,fn):
        print('RUN',name,flush=True)
        try: results[name]=fn() or 'PASS'
        except Exception as e:
            results[name]='FAIL: '+repr(e); timeline.note('error',case=name,detail=traceback.format_exc())
        print(name,results[name],flush=True); return results[name]
    def preflight():
        s,d=api.json('/v1/models'); assert s==200 and d['data'][0]['id']==a.model,(s,d); api.wait_idle()
    def api_base():
        nonlocal reference
        reference=valid_chat(api.chat(LONG,64)); assert reference[0]
    def serial_base():
        nonlocal serial,log,before,serial_ref
        log=(folder/'serial.txt').open('w',encoding='utf-8'); serial=ObservedSerial(a.pipe,log)
        serial.command('/nothink'); serial.command('/clear'); serial.command('/trace'); before=(net_fields(serial.command('/net')),fields(serial.command('/mem'),MEM_KEYS)); assert before[0]['state']==3 and before[0]['DMA_quarantine']==0
        serial_ref=serial_signature(serial.command(SERIAL_TEXT)); serial.command('/clear')
    try:
        if check('preflight',preflight)=='PASS' and check('api_baseline',api_base)=='PASS':
            if not a.api_only: check('serial_baseline',serial_base)
            else: results['serial_baseline']='NOT_RUN: API-only'
            for i in range(a.rounds):
                for d in delays:
                    suffix=f'{i+1}_{int(d*1000)}ms'
                    for trigger in ('header','content'):
                        check('api_overlap_'+trigger+'_'+suffix,lambda: http_overlap(api,timeline,d,trigger,reference))
                    check('done_race_'+suffix,lambda: done_race(api,timeline,d,reference))
                    check('web_root_'+suffix,lambda: root_probe(api,timeline,d,reference))
                    if serial_ref is not None:
                        check('serial_to_api_'+suffix,lambda:serial_overlap(api,timeline,serial,d,serial_ref))
                        check('api_to_serial_'+suffix,lambda:web_to_serial(api,timeline,serial,d,reference,serial_ref))
            if serial_ref is not None:
                def post():
                    serial.command('/notrace'); serial.command('/clear'); after=(net_fields(serial.command('/net')),fields(serial.command('/mem'),MEM_KEYS)); assert before==after,(before,after)
                check('memory_network',post)
            else: results['mixed_and_memory']='NOT_RUN: serial unavailable'
    finally:
        if serial: serial.close()
        if log: log.close()
        timeline.close()
        counts={k:sum(v.startswith(k) for v in results.values()) for k in ('PASS','FAIL','NOT_RUN','OBSERVED')}
        (folder/'summary.json').write_text(json.dumps(dict(model=a.model,url=a.url,results=results,counts=counts,release_ready=False,notes=['Host timestamps, not kernel lock instrumentation','Web root HTTP probe, not browser DOM test','One serial owner at a time; up to two HTTP connections','OBSERVED is a timing observation, not a pass']),ensure_ascii=False,indent=2),encoding='utf-8')
        z=shutil.make_archive(str(folder),'zip',folder.parent,folder.name); print('EVIDENCE:',z,flush=True)
    return int(any(v.startswith(('FAIL','NOT_RUN','OBSERVED')) for v in results.values()))
if __name__=='__main__': raise SystemExit(main())
