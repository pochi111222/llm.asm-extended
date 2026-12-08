"""Local HTTP + simulated serial regression; does not access VMware."""
import json, threading, time, tempfile, unittest
from pathlib import Path
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from run_batch import API
from run_concurrent import (Timeline, http_overlap, serial_overlap, web_to_serial, done_race, root_probe, serial_signature)
MODEL='gemma3-270m'; ANSWER='abc def'; LOCK=threading.Lock()
TRACE='TRACE_START_POS: 0x0\nPROMPT_TOKENS:1,2\nPREFILL_LOGITS_FNV1A64: 0x1234\nGEN_TOKENS:3,4\nasm-llm> '
class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def send_data(self,status,data,ctype='application/json'):
        if not isinstance(data,bytes): data=json.dumps(data).encode()
        self.send_response(status); self.send_header('Content-Type',ctype); self.send_header('Content-Length',str(len(data))); self.end_headers(); self.wfile.write(data)
    def do_GET(self):
        if self.path=='/health': self.send_data(200,{'status':'busy' if LOCK.locked() else 'ok'})
        elif self.path=='/': self.send_data(503,{'error':'busy'}) if LOCK.locked() else self.send_data(200,b'getReader','text/html')
        else: self.send_data(200,{'data':[{'id':MODEL}]})
    def do_POST(self):
        p=json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        if p['model']!=MODEL: self.send_data(400,{'error':'invalid'}); return
        if not LOCK.acquire(False): self.send_data(503,{'error':'busy'}); return
        try:
            if p['model']!=MODEL: self.send_data(400,{'error':'invalid'}); return
            if not p['stream']:
                self.send_data(200,{'model':MODEL,'choices':[{'message':{'content':ANSWER},'finish_reason':'stop'}],'usage':{'prompt_tokens':2,'completion_tokens':2,'total_tokens':4}}); return
            self.send_response(200); self.send_header('Content-Type','text/event-stream'); self.end_headers()
            for s in ('abc',' def'):
                time.sleep(.1); self.wfile.write(('data: '+json.dumps({'choices':[{'delta':{'content':s},'finish_reason':None}]})+'\n\n').encode()); self.wfile.flush()
            self.wfile.write(b'data: {"choices":[{"delta":{},"finish_reason":"stop"}]}\n\ndata: [DONE]\n\n'); self.wfile.flush(); time.sleep(.12)
        finally: LOCK.release()
class FakeSerial:
    def command(self,s,on_write=None,on_output=None):
        if s.startswith('/'):return 'asm-llm> '
        if on_write:on_write()
        with LOCK:
            if on_output:on_output('AP active cores (including BSP): 0x0000000000000004\n')
            time.sleep(.22)
            return TRACE
class Test(unittest.TestCase):
    def test_cases(self):
        server=ThreadingHTTPServer(('127.0.0.1',0),Handler); th=threading.Thread(target=server.serve_forever,daemon=True); th.start()
        try:
            api=API('http://127.0.0.1:'+str(server.server_port),MODEL); s=FakeSerial(); ref=(ANSWER,'stop'); sr=serial_signature(TRACE)
            with tempfile.TemporaryDirectory() as tmp:
                t=Timeline(Path(tmp)/'timeline.jsonl')
                try:
                    self.assertEqual(http_overlap(api,t,0,'header',ref),'PASS')
                    self.assertEqual(http_overlap(api,t,0,'content',ref),'PASS')
                    self.assertEqual(serial_overlap(api,t,s,0,sr),'PASS')
                    self.assertTrue(web_to_serial(api,t,s,0,ref,sr).startswith('PASS'))
                    self.assertTrue(root_probe(api,t,0,ref).startswith('PASS'))
                    self.assertTrue(done_race(api,t,0,ref).startswith('PASS'))
                    self.assertTrue(done_race(api,t,.3,ref).startswith('PASS'))
                finally:t.close()
                rows=[json.loads(x) for x in (Path(tmp)/'timeline.jsonl').read_text().splitlines()]
                self.assertEqual([x['ms'] for x in rows],sorted(x['ms'] for x in rows)); self.assertGreater(len(set(x['thread'] for x in rows)),2)
        finally:server.shutdown();server.server_close();th.join()
if __name__=='__main__':unittest.main(verbosity=2)
