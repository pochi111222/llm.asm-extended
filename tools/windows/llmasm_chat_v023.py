import tkinter as tk
from tkinter import ttk, scrolledtext, filedialog, messagebox
import threading, queue, codecs, time, re, json, os
from pathlib import Path
import win32file, win32pipe, win32con

# Store only the pipe name, never conversation contents.
CONFIG = Path(os.environ.get('LOCALAPPDATA') or Path.home()) / 'BearsEducationLab' / 'llmasm-chat' / 'settings.json'
DEFAULT_PIPE = r'\\.\pipe\llmasm'

def load_pipe():
    try:
        value = json.loads(CONFIG.read_text(encoding='utf-8')).get('pipe')
        if isinstance(value, str) and value.strip(): return value
    except (OSError, ValueError, AttributeError): pass
    return DEFAULT_PIPE

# Windows named pipe client; all GUI operations stay on the main thread.
class Chat(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title('llm.asm Japanese Chat V0.2.3')
        self.geometry('900x650'); self.minsize(600,400)
        self.events=queue.Queue(); self.out=queue.Queue(); self.stop=None
        self.connected=False; self.busy=False; self.pending=''; self.worker=None; self.model='unknown'
        self.protocol('WM_DELETE_WINDOW', self.close)
        # Only the conversation area grows or shrinks.
        self.columnconfigure(0, weight=1)
        self.rowconfigure(2, weight=1)
        top=ttk.Frame(self,padding=10); top.grid(row=0,column=0,sticky='ew')
        self.path=tk.StringVar(value=load_pipe())
        ttk.Label(top,text='Pipe:').pack(side='left')
        ttk.Entry(top,textvariable=self.path,width=32).pack(side='left',padx=5)
        self.connect_btn=ttk.Button(top,text='接続',command=self.toggle); self.connect_btn.pack(side='left')
        self.status=tk.StringVar(value='未接続'); ttk.Label(top,textvariable=self.status).pack(side='left',padx=12)
        bar=ttk.Frame(self,padding=(10,0)); bar.grid(row=1,column=0,sticky='ew')
        self.model_label=tk.StringVar(value='モデル: 未判定')
        ttk.Label(top,textvariable=self.model_label).pack(side='right')
        self.controls=[]; self.think_controls=[]
        for label,cmd in [('会話クリア','/clear'),('Think ON','/think'),('Think OFF','/nothink'),('メモリ','/mem'),('ヘルプ','/help')]:
            b=ttk.Button(bar,text=label,command=lambda c=cmd:self.send(c),state='disabled'); b.pack(side='left',padx=2); self.controls.append(b)
            if cmd in ('/think','/nothink'): self.think_controls.append(b)
        ttk.Button(bar,text='ログ保存',command=self.save).pack(side='right')
        ttk.Button(bar,text='ログ消去',command=self.clear_log).pack(side='right',padx=2)
        self.log=scrolledtext.ScrolledText(self,wrap='word',font=('Yu Gothic UI',11),state='disabled',padx=12,pady=10); self.log.grid(row=2,column=0,sticky='nsew',padx=10,pady=8)
        self.log.tag_config('user',foreground='#1756a0',font=('Yu Gothic UI',11,'bold')); self.log.tag_config('meta',foreground='#666666'); self.log.tag_config('error',foreground='#b02020')
        self.stats=tk.StringVar(value='生成速度: —'); ttk.Label(self,textvariable=self.stats,padding=(10,2)).grid(row=3,column=0,sticky='w')
        bottom=ttk.Frame(self,padding=10); bottom.grid(row=4,column=0,sticky='ew'); bottom.columnconfigure(0,weight=1)
        self.entry=tk.Text(bottom,height=3,wrap='word',font=('Yu Gothic UI',11)); self.entry.grid(row=0,column=0,sticky='nsew')
        self.send_btn=ttk.Button(bottom,text='送信',command=self.send,state='disabled'); self.send_btn.grid(row=0,column=1,sticky='ns',padx=(8,0))
        ttk.Label(self,text='日本語IMEの確定後に送信ボタン、または Ctrl+Enter で送信',padding=(10,0,10,8)).grid(row=5,column=0,sticky='w')
        self.entry.bind('<Control-Return>',lambda e:(self.send(),'break')[1]); self.after(30,self.poll)
    def append(self,s,tag=None):
        self.log.configure(state='normal'); self.log.insert('end',s,tag or ()); self.log.see('end'); self.log.configure(state='disabled')
    def buttons(self):
        state='normal' if self.connected and not self.busy else 'disabled'
        for b in self.controls+[self.send_btn]: b.configure(state=state)
        if self.model=='Gemma3':
            for b in self.think_controls: b.configure(state='disabled')
    def toggle(self):
        if self.worker and self.worker.is_alive():
            self.stop.set(); self.status.set('切断中…'); return
        self.save_pipe()
        self.model='unknown'; self.model_label.set('モデル: 未判定'); self.stats.set('生成速度: —')
        self.out=queue.Queue(); self.stop=threading.Event(); self.pending=''; self.status.set('接続中…'); self.connect_btn.configure(text='切断')
        self.worker=threading.Thread(target=self.io,args=(self.path.get(),self.stop,self.out),daemon=True); self.worker.start()
    def io(self,path,stop,out):
        h=None; dec=codecs.getincrementaldecoder('utf-8')(errors='replace')
        try:
            h=win32file.CreateFile(path,win32con.GENERIC_READ|win32con.GENERIC_WRITE,0,None,win32con.OPEN_EXISTING,0,None)
            self.events.put(('connected',''))
            while not stop.is_set():
                try: data=out.get_nowait()
                except queue.Empty: data=None
                if data is not None: win32file.WriteFile(h,data)
                _,n,_=win32pipe.PeekNamedPipe(h,0)
                if n:
                    _,data=win32file.ReadFile(h,min(n,4096)); self.events.put(('rx',dec.decode(data)))
                else: stop.wait(.01)
        except Exception as e:
            self.events.put(('error',str(e)))
        finally:
            if h is not None: win32file.CloseHandle(h)
            self.events.put(('closed',''))
    def send(self,cmd=None):
        if not self.connected or self.busy:return
        s=cmd if cmd is not None else self.entry.get('1.0','end-1c').strip()
        if not s:return
        if '\n' in s or '\r' in s:
            messagebox.showinfo('入力','現在は1行ずつ送信してください。'); return
        if cmd is None:self.entry.delete('1.0','end')
        self.append('\nあなた: '+s+'\n','user'); self.busy=True; self.buttons(); self.status.set('応答待ち…')
        self.pending=''; self.stats.set('生成速度: —'); self.out.put((s+'\r').encode('utf-8'))
    def poll(self):
        try:
            while True:
                kind,s=self.events.get_nowait()
                if kind=='connected':
                    self.connected=True; self.busy=False; self.status.set('接続済み'); self.append('[接続成功]\n','meta'); self.buttons()
                elif kind=='rx':
                    # Preserve raw serial output, including guest echo and diagnostics.
                    self.append(s.replace('\r','')); self.pending=(self.pending+s)[-8192:]
                    if re.search(r'Architecture: Gemma3|Interactive Gemma3 Chat|\| UEFI \| Gemma3',self.pending):
                        self.model='Gemma3'; self.model_label.set('モデル: Gemma3')
                    elif re.search(r'Architecture: Qwen3|selectable cores',self.pending):
                        self.model='Qwen3'; self.model_label.set('モデル: Qwen3')
                    self.buttons()
                    m=list(re.finditer(r'\[asm-llm-os\]\s*decode[^\r\n]*?([\d.]+)\s*tok/s',self.pending))
                    if m:self.stats.set('生成速度: '+m[-1].group(1)+' tok/s')
                    if re.search(r'(?m)^asm-llm>[ \t\r\n]*\Z',self.pending):
                        self.busy=False; self.status.set('接続済み'); self.buttons()
                    elif re.search(r'(?m)^\[DONE\][^\r\n]*power off VM\.[ \r\n]*\Z',self.pending):
                        self.busy=True; self.status.set('診断終了・VM停止待ち'); self.buttons()
                    elif '[INFO] Interactive chat not yet implemented' in self.pending or '[INFO] Interactive tokenizer not yet implemented' in self.pending:
                        if re.search(r'\[READY\] Gemma runtime is ready\s*$',self.pending):
                            self.busy=True; self.status.set('初期化済み・対話未対応'); self.buttons()
                elif kind=='error':self.append('\n[通信エラー] '+s+'\n','error')
                elif kind=='closed':
                    self.connected=False; self.busy=False; self.model='unknown'; self.model_label.set('モデル: 未判定'); self.stats.set('生成速度: —'); self.status.set('未接続'); self.connect_btn.configure(text='接続'); self.buttons()
        except queue.Empty:pass
        self.after(30,self.poll)
    def clear_log(self):
        # Do not reset pending, busy, the pipe, or the guest conversation.
        if not messagebox.askyesno('ログ消去', '表示ログを消去しますか？ 未保存のログは失われます。受信中の新しいデータは引き続き表示されます。'):
            return
        self.log.configure(state='normal')
        self.log.delete('1.0','end')
        self.log.configure(state='disabled')
    def save_pipe(self):
        try:
            CONFIG.parent.mkdir(parents=True, exist_ok=True)
            tmp = CONFIG.with_suffix('.tmp')
            tmp.write_text(json.dumps({'pipe': self.path.get()}, ensure_ascii=False), encoding='utf-8')
            tmp.replace(CONFIG)
        except OSError as e:
            messagebox.showwarning('Pipe設定保存エラー', str(e))
    def save(self):
        p=filedialog.asksaveasfilename(defaultextension='.txt',filetypes=[('Text','*.txt')])
        if p:
            try:
                with open(p,'w',encoding='utf-8') as f:f.write(self.log.get('1.0','end-1c'))
            except OSError as e:messagebox.showerror('保存エラー',str(e))
    def close(self):
        self.save_pipe()
        if self.stop:self.stop.set()
        self.destroy()

if __name__=='__main__':Chat().mainloop()
