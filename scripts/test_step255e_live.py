#!/usr/bin/env python3
"""Opt-in live VM acceptance. Standard library only; host tool, not OS runtime.
Run once per selected model during consolidated Phase 3/4, not intermediate steps.
No claims about semantic answer quality; compare deterministic same-request output.
"""
import argparse
import http.client
import json
import time
from urllib.parse import urlsplit


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('url', help='http://VM_IP:8080')
    ap.add_argument('--model', help='expected /v1/models model ID')
    ap.add_argument('--max-tokens', type=int, default=16)
    ap.add_argument('--timeout', type=int, default=300)
    args = ap.parse_args()
    addr = urlsplit(args.url)
    if addr.scheme != 'http' or not addr.hostname or addr.path not in ('', '/'):
        ap.error('use an isolated VM http://IP:PORT URL')

    def request(path, payload=None):
        c = http.client.HTTPConnection(addr.hostname, addr.port or 80, timeout=args.timeout)
        try:
            if payload is None:
                c.request('GET', path)
            else:
                c.request('POST', path, body=json.dumps(payload, ensure_ascii=False).encode(),
                          headers={'Content-Type': 'application/json'})
            r = c.getresponse()
            return c, r
        except BaseException:
            c.close()
            raise

    def get_json(path, payload=None, expected=200):
        c, r = request(path, payload)
        try:
            raw = r.read()
            assert r.status == expected, (path, r.status, raw)
            return json.loads(raw)
        finally:
            c.close()

    assert get_json('/health')['status'] == 'ok'
    model = get_json('/v1/models')['data'][0]['id']
    if args.model:
        assert model == args.model, (model, args.model)
    c, r = request('/')
    try:
        assert r.status == 200 and b'text/event-stream' not in r.getheader('Content-Type').encode()
        assert b'getReader' in r.read()
    finally:
        c.close()
    print('PASS: health, model ID, browser page', model, flush=True)
    c,r=request('/?test=rc3')
    try:
        assert r.status==200 and b'getReader' in r.read()
    finally:
        r.close();c.close()
    print('PASS: query-string root',flush=True)
    # Exceed the old 64 TIME_WAIT tombstone capacity.
    for _ in range(96):
        assert get_json('/health')['status'] == 'ok'
    print('PASS: 96 sequential short connections', flush=True)
    messages = [{'role': 'user', 'content': '私の名前はミケです。'},
                {'role': 'assistant', 'content': 'ミケさん、こんにちは。'},
                {'role': 'user', 'content': '私の名前は何ですか？'}]
    payload = {'model': model, 'messages': messages, 'max_tokens': args.max_tokens, 'stream': False}
    normal = get_json('/v1/chat/completions', payload)
    choice = normal['choices'][0]
    assert choice['finish_reason'] in ('stop', 'length')
    usage = normal['usage']
    assert normal['model'] == model and choice['message']['role'] == 'assistant'
    assert 0 <= usage['completion_tokens'] <= args.max_tokens and usage['prompt_tokens'] > 0
    assert usage['total_tokens'] == usage['prompt_tokens'] + usage['completion_tokens']
    print('PASS: multi-turn nonstream protocol; answer:', repr(choice['message']['content']), flush=True)
    start = time.monotonic()
    c, r = request('/v1/chat/completions', {**payload, 'stream': True})
    chunks, finish, done, first = [], None, False, None
    try:
        assert r.status == 200 and r.getheader('Content-Type').startswith('text/event-stream')
        for raw in r:
            line = raw.decode('utf-8').rstrip('\r\n')
            if not line.startswith('data: '):
                continue
            data = line[6:]
            if data == '[DONE]':
                done = True
                break
            e = json.loads(data)
            assert 'error' not in e, e
            ch = e['choices'][0]
            if 'content' in ch['delta']:
                if first is None:
                    first = time.monotonic() - start
                chunks.append(ch['delta']['content'])
                print('SSE:', repr(chunks[-1]), flush=True)
            if ch['finish_reason'] is not None:
                finish = ch['finish_reason']
        assert done and finish == choice['finish_reason']
    finally:
        c.close()
    assert ''.join(chunks) == choice['message']['content'], 'stream/nonstream mismatch'
    print('PASS: SSE content, final event, deterministic same-request equality;',
          'first content seconds:', first, 'total seconds:', time.monotonic() - start, flush=True)
    get_json('/v1/chat/completions', {**payload, 'model': 'invalid'}, 400)
    assert get_json('/health')['status'] == 'ok'
    print('PASS: invalid model rejection and lock release. Live hardware/model protocol test complete.')


if __name__ == '__main__':
    main()
