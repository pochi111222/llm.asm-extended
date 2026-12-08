#!/usr/bin/env python3
"""Optional development-host Chromium test. Requires Playwright and Chromium.
Extract the embedded C HTML exactly and mock the API, never claim VM coverage.
"""
import ast
import json
import os
import re
from pathlib import Path
from playwright.sync_api import sync_playwright

root=Path(__file__).resolve().parents[1]
source=(root/'04-uefi-loader/net/web_api.h').read_text(encoding='utf-8')
body=source.split('static const char web_page[]=',1)[1].split('/* Returns HTTP status',1)[0]
html=''.join(ast.literal_eval(s) for s in re.findall(r'"(?:\\.|[^"\\])*"',body))
with sync_playwright() as p:
    browser=p.chromium.launch(executable_path=os.environ.get('CHROMIUM','/usr/bin/chromium'),args=['--no-sandbox'])
    page=browser.new_page(viewport={'width':1000,'height':800})
    frame={'choices':[{'delta':{'content':'日本語の回答です。\n'*80},'finish_reason':'stop'}]}
    payload='data: '+json.dumps(frame,ensure_ascii=False)+'\n\ndata: [DONE]\n\n'
    mock="<script>window.fetch=async (url)=>url==='/v1/models'?new Response(JSON.stringify({data:[{id:'qwen3-1.7b'}]})):new Response("+json.dumps(payload)+");</script>"
    page.set_content(html.replace('<script>',mock+'<script>',1))
    def send(text):
        page.locator('#p').fill(text)
        page.locator('#b').click()
        page.wait_for_function("document.querySelector('#b').disabled === false && document.querySelector('#p').value === ''")
    def stats():
        return page.locator('#o').evaluate('(e)=>({h:e.clientHeight, total:e.scrollHeight, top:e.scrollTop, y:document.querySelector("#p").getBoundingClientRect().top, overflow:getComputedStyle(e).overflowY})')
    send('こんにちは')
    first=stats()
    assert first['overflow']=='auto' and first['total']>first['h'] and first['h']<=400,first
    assert first['total']-first['h']-first['top']<=2,first
    send('次の質問')
    second=stats()
    assert abs(first['y']-second['y'])<=1 and second['total']>first['total'],(first,second)
    assert second['total']-second['h']-second['top']<=2,second
    page.locator('#o').evaluate('(e)=>e.scrollTop=0')
    send('過去の回答を読んでいる間')
    assert stats()['top']==0,stats()
    page.locator('#c').click()
    assert page.locator('#o').inner_text()=='' and stats()['top']==0
    send('クリア後の質問')
    assert stats()['total']-stats()['h']-stats()['top']<=2,stats()
    page.set_viewport_size({'width':390,'height':600})
    assert stats()['h']<=300,stats()
    browser.close()
print('PASS: Chromium embedded UI scroll bounds, input position, bottom follow, manual scroll, clear, narrow viewport (mock API)')
