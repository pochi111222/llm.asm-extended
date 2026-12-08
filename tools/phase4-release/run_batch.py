#!/usr/bin/env python3
"""Host-side isolated VM checks; never changes ISO, disks or configuration."""
import argparse, codecs, datetime, http.client, json, re, shutil, subprocess, sys, time, traceback
from pathlib import Path
from urllib.parse import urlsplit
from compare_step257_serial import extract

MODELS = ('qwen3-1.7b', 'gemma3-270m', 'gemma3-1b')
PROMPTS = ('私の名前はミケです。', '私の名前は何ですか？')
MEM_KEYS = ('Model bytes', 'Arena bytes', 'Allocator free bytes', 'VM mapped data bytes', 'VM allocations', 'VM physical free bytes')
NET_KEYS = ('state', 'source', 'epoch', 'rx_drop', 'tx_fail', 'DMA_quarantine')

class API:
    def __init__(self, url, model):
        a = urlsplit(url)
        if a.scheme != 'http' or not a.hostname or a.path not in ('','/') or a.query or a.fragment or a.username:
            raise ValueError('use isolated VM http://IP:PORT')
        self.host, self.port, self.model = a.hostname, a.port or 80, model
        self.timing = None
    def request(self, path, body=None):
        c = http.client.HTTPConnection(self.host, self.port, timeout=300)
        stage='connect'; start=time.monotonic()
        try:
            c.connect()
            if self.timing: self.timing('http.connected',path=path,elapsed_ms=(time.monotonic()-start)*1000)
            stage='request_and_headers'; start=time.monotonic()
            if body is None: c.request('GET', path)
            else: c.request('POST', path, json.dumps(body, ensure_ascii=False).encode('utf-8'), {'Content-Type':'application/json'})
            r=c.getresponse()
            if self.timing: self.timing('http.headers',path=path,status=r.status,elapsed_ms=(time.monotonic()-start)*1000)
            return c,r
        except BaseException as e:
            if self.timing: self.timing('http.error',path=path,stage=stage,elapsed_ms=(time.monotonic()-start)*1000,error=repr(e))
            c.close(); raise
    def payload(self, text='Hello', tokens=16, stream=False):
        return {'model':self.model,'messages':[{'role':'user','content':text}], 'max_tokens':tokens,'stream':stream}
    def json(self, path, body=None):
        c,r=self.request(path,body)
        try: return r.status, json.loads(r.read())
        finally: r.close(); c.close()
    def chat(self, text='Hello', tokens=16):
        s,d=self.json('/v1/chat/completions',self.payload(text,tokens))
        assert s==200 and d['model']==self.model and d['choices'][0]['finish_reason'] in ('stop','length'), (s,d)
        u=d['usage']; assert 0<=u['completion_tokens']<=tokens and u['total_tokens']==u['prompt_tokens']+u['completion_tokens'],d
        return d
    def wait_idle(self, seconds=90):
        end=time.monotonic()+seconds
        while time.monotonic()<end:
            s,d=self.json('/health')
            if s==200 and d.get('status')=='ok': return
            if d.get('status')=='fault': raise RuntimeError('VM reports fault')
            time.sleep(.2)
        raise TimeoutError('health did not return idle')

def events(r):
    assert r.status==200 and r.getheader('Content-Type','').startswith('text/event-stream'), r.status
    for raw in r:
        line=raw.decode('utf-8').rstrip('\r\n')
        if not line.startswith('data: '): continue
        if line=='data: [DONE]': yield 'done',None; return
        d=json.loads(line[6:]); assert 'error' not in d,d
        ch=d['choices'][0]
        if 'content' in ch['delta']: yield 'content',ch['delta']['content']
        if ch['finish_reason'] is not None: yield 'finish',ch['finish_reason']

def busy(api, out):
    p=api.payload('Explain the history of computers in detail.',64,True)
    for attempt in range(3):
        api.wait_idle(); c,r=api.request('/v1/chat/completions',p)
        try:
            h=api.json('/health'); status,body=api.json('/v1/chat/completions',api.payload())
            ev=list(events(r)); print('busy',attempt+1,h,status,body,ev,file=out,flush=True)
            assert any(k=='finish' and v in ('stop','length') for k,v in ev) and ev[-1][0]=='done',ev
        finally: r.close(); c.close()
        api.wait_idle(); api.chat()
        if status==503 and 'error' in body: return 'PASS'
        assert status==200,(status,body)
    return 'NOT_RUN: overlap not captured'

def cancel(api,out):
    api.wait_idle(); c,r=api.request('/v1/chat/completions',api.payload('Explain the history of computers in detail.',64,True))
    received=False
    try:
        for k,v in events(r):
            if k=='content' and v:
                print('closed after first content:',repr(v),file=out,flush=True); received=True; break
    finally: r.close(); c.close()
    assert received,'no content before disconnect'
    api.wait_idle(); print('post-disconnect',api.chat(),file=out,flush=True)
    return 'PASS: client disconnect and recovery only; kernel stop timing unverified'

class Serial:
    def __init__(self,path,log):
        import win32file, win32pipe, win32con
        self.f,self.p=win32file,win32pipe; self.log=log
        self.h=self.f.CreateFile(path,win32con.GENERIC_READ|win32con.GENERIC_WRITE,0,None,win32con.OPEN_EXISTING,0,None)
        self.decoder=codecs.getincrementaldecoder('utf-8')('strict')
    def close(self): self.f.CloseHandle(self.h)
    def read(self):
        _,n,_=self.p.PeekNamedPipe(self.h,0)
        if not n:return ''
        _,b=self.f.ReadFile(self.h,min(n,4096)); s=self.decoder.decode(b).replace('\r',''); self.log.write(s); self.log.flush(); return s
    def command(self,s):
        # Clear buffered output from prior commands, not guest history.
        while self.read(): pass
        self.log.write('\nHOST> '+s+'\n'); self.log.flush()
        self.f.WriteFile(self.h,(s+'\r').encode('utf-8'))
        end=time.monotonic()+300; buf=''
        while time.monotonic()<end:
            buf+=self.read()
            if re.search(r'(?m)^asm-llm>[ \t\n]*\Z',buf):
                assert not re.search(r'\[(?:FAIL|FATAL)\]|\[chat\] (?:UART input lost|input rejected|inference busy|prompt invalid)',buf),buf
                return buf
            time.sleep(.01)
        raise TimeoutError('serial prompt timeout: '+s)

def fields(text,keys):
    result={}
    for k in keys:
        m=re.search(r'^'+re.escape(k)+r':\s*0x([0-9A-Fa-f]+)',text,re.M)
        if not m: raise ValueError('missing '+k)
        result[k]=int(m[1],16)
    return result

def net_fields(text):
    return {k:int(re.search(r'\b'+k+r'=(\d+)',text)[1]) for k in NET_KEYS + (('tcp_admission_full',) if 'tcp_admission_full=' in text else ())}

def trace(serial,api,folder):
    paths=[]
    for label in ('baseline','interleaved'):
        serial.command('/nothink'); serial.command('/clear'); serial.command('/trace')
        a=serial.command(PROMPTS[0])
        if label=='interleaved':
            with (folder/'web-intervention.json').open('w',encoding='utf-8') as f: json.dump(api.chat('Tell me about dogs.',32),f,ensure_ascii=False,indent=2)
        b=serial.command(PROMPTS[1]); path=folder/(label+'.txt'); path.write_text(a+'\n'+b,encoding='utf-8'); paths.append(path)
    serial.command('/notrace'); serial.command('/clear')
    assert extract(paths[0].read_text(encoding='utf-8'),api.model,False)==extract(paths[1].read_text(encoding='utf-8'),api.model,True),'trace mismatch'
    return 'PASS'

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('url'); p.add_argument('--model',required=True,choices=MODELS)
    p.add_argument('--pipe',default=r'\\.\pipe\llmasm-uefi'); p.add_argument('--api-only',action='store_true'); p.add_argument('--rounds',type=int,default=20); p.add_argument('--skip-trace',action='store_true',help='when separate trace evidence already exists')
    a=p.parse_args(); assert 1<=a.rounds<=1000
    folder=Path.cwd()/('phase4-'+a.model+'-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')); folder.mkdir()
    results={}; api=API(a.url,a.model); serial=None; log=None
    def check(name,fn):
        print('RUN',name,flush=True)
        try: results[name]=fn() or 'PASS'
        except Exception as e:
            results[name]='FAIL: '+repr(e)
            with (folder/'errors.txt').open('a',encoding='utf-8') as f: f.write(name+'\n'+traceback.format_exc()+'\n')
        print(name,results[name],flush=True)
    before={}
    def pre():
        nonlocal serial,log
        log=(folder/'serial.txt').open('w',encoding='utf-8'); serial=Serial(a.pipe,log)
        serial.command('/clear'); n=net_fields(serial.command('/net')); m=fields(serial.command('/mem'),MEM_KEYS)
        assert n['state']==3 and n['DMA_quarantine']==0,n
        before.update(net=n,mem=m); (folder/'before.json').write_text(json.dumps(before,indent=2),encoding='utf-8')
    def protocol():
        with (folder/'api.log').open('w',encoding='utf-8') as f:
            rc=subprocess.run([sys.executable,str(Path(__file__).with_name('test_step255e_live.py')),a.url,'--model',a.model,'--max-tokens','16'],stdout=f,stderr=subprocess.STDOUT,env={**__import__('os').environ,'PYTHONIOENCODING':'utf-8'}).returncode
        assert rc==0,'see api.log'
    def repeat():
        with (folder/'repeat.jsonl').open('w',encoding='utf-8') as f:
            for i in range(a.rounds):
                api.wait_idle(); d=api.chat('Hello',16); f.write(json.dumps({'round':i+1,'response':d},ensure_ascii=False)+'\n'); f.flush()
                print(f'  {i+1}/{a.rounds}',flush=True)
    def post():
        n=net_fields(serial.command('/net')); m=fields(serial.command('/mem'),MEM_KEYS)
        (folder/'after.json').write_text(json.dumps({'net':n,'mem':m},indent=2),encoding='utf-8')
        assert m==before['mem'],('memory changed',before['mem'],m)
        assert n==before['net'],('network counters/state changed',before['net'],n)
    def preflight():
        status,data=api.json('/v1/models')
        assert status==200 and data['data'][0]['id']==a.model, (status,data)
    try:
        check('model_preflight',preflight)
        if results['model_preflight']=='PASS':
            if not a.api_only: check('serial_before',pre)
            else: results['serial_before']='NOT_RUN: API-only'
            check('api_protocol',protocol)
            for name,fn in [('api_overlap',busy),('client_cancel_recovery',cancel)]:
                def run(fn=fn,name=name):
                    with (folder/(name+'.txt')).open('w',encoding='utf-8') as f: return fn(api,f)
                check(name,run)
            check('repeated_inference',repeat)
            if serial is not None and 'mem' in before:
                if a.skip_trace: results['serial_trace']='NOT_RUN: separate evidence'
                else: check('serial_trace',lambda:trace(serial,api,folder))
                check('memory_network_comparison',post)
            else:
                results['serial_trace']=results['memory_network_comparison']='NOT_RUN: serial unavailable'
    finally:
        if serial: serial.close()
        if log: log.close()
        report={'model':a.model,'url':a.url,'results':results,'release_ready':False,'manual_remaining':['boot evidence and model numerical checks','browser UI and cancellation timing','fixed IP/config priority/missing-invalid config','long duration soak','final ISO regression']}
        (folder/'summary.json').write_text(json.dumps(report,indent=2,ensure_ascii=False),encoding='utf-8')
        z=shutil.make_archive(str(folder),'zip',folder.parent,folder.name); print('EVIDENCE:',z,flush=True)
    return int(any(v.startswith(('FAIL','NOT_RUN')) for v in results.values()))
if __name__=='__main__':sys.exit(main())
