#!/usr/bin/env python3
"""Embedded HTML test with mock API; no live VM or NIC claim."""
import ast,json,os,re
from pathlib import Path
from playwright.sync_api import sync_playwright
root=Path(__file__).resolve().parents[1]
s=(root/'04-uefi-loader/net/web_api.h').read_text()
body=s.split('static const char web_page[]=',1)[1].split('/* Returns HTTP status',1)[0]
html=''.join(ast.literal_eval(x) for x in re.findall(r'"(?:\\.|[^"\\])*"',body))
mock=r'''<script>
window.requests=[];window.fetch=async(url,opts)=>{
 if(url==='/v1/models')return new Response(JSON.stringify({data:[{id:'qwen3-1.7b'}]}));
 const r=JSON.parse(opts.body);requests.push(r.messages);const u=r.messages.at(-1).content;
 const frame='data: '+JSON.stringify({choices:[{delta:{content:'日本語の回答：'+u},finish_reason:'stop'}]})+'\n\n';
 if(u==='中止テスト')return new Response(new ReadableStream({start(c){c.enqueue(new TextEncoder().encode(frame));opts.signal.addEventListener('abort',()=>c.error(new DOMException('aborted','AbortError')),{once:true});}}));
 return new Response(frame+'data: [DONE]\n\n');};
</script>'''
with sync_playwright() as p:
 browser=p.chromium.launch(executable_path=os.environ.get('CHROMIUM','/usr/bin/chromium'),args=['--no-sandbox'])
 page=browser.new_page(accept_downloads=True)
 page.set_content(html.replace('<script>',mock+'<script>',1))
 def send(text):
  page.locator('#p').fill(text);page.locator('#b').click();page.wait_for_function("!document.querySelector('#b').disabled")
 assert page.locator('#l').is_disabled()
 send('こんにちは🐾')
 first=page.locator('#o').inner_text()
 page.locator('#p').fill('消すだけ');page.locator('#i').click()
 assert page.locator('#p').input_value()=='' and page.locator('#o').inner_text()==first
 page.locator('#p').fill('中止テスト');page.locator('#b').click()
 page.wait_for_function("document.querySelector('#o').textContent.includes('日本語の回答：中止テスト')")
 assert page.locator('#l').is_disabled() and page.locator('#i').is_disabled()
 page.locator('#x').click();page.wait_for_function("!document.querySelector('#b').disabled")
 assert page.locator('#s').inner_text()=='生成を中止しました。'
 assert '[生成中止]' in page.locator('#o').inner_text()
 send('再開テスト')
 messages=page.evaluate('requests.at(-1)')
 assert len(messages)==3 and messages[0]['content']=='こんにちは🐾' and messages[-1]['content']=='再開テスト',messages
 with page.expect_download() as d:page.locator('#l').click()
 download=d.value; data=download.path().read_bytes(); text=data.decode('utf-8-sig')
 assert data.startswith(b'\xef\xbb\xbf') and download.suggested_filename.startswith('asm-llm-chat-') and download.suggested_filename.endswith('.txt')
 assert 'qwen3-1.7b' in text and 'こんにちは🐾' in text and '[生成中止]' in text and '再開テスト' in text
 assert page.locator('#o').inner_text() in text
 page.locator('#p').fill('未送信');page.locator('#c').click()
 assert page.locator('#o').inner_text()=='' and page.locator('#p').input_value()=='' and page.locator('#l').is_disabled()
 send('履歴クリア後'); assert len(page.evaluate('requests.at(-1)'))==1
 browser.close()
print('PASS: Chromium input clear, history clear, UTF-8 BOM download, Japanese/emoji, abort transcript, retry and canceled turn excluded from model history (mock API)')
