#!/usr/bin/env python3
"""Compare two captured serial conversations, one with Web between turns.
Use the same model, cores, configuration and prompts. This compares numerical
traces, not response quality or proof that Web was actually interleaved.
"""
import argparse
import re
from pathlib import Path


def extract(text, model="qwen3-1.7b", interleaved=False):
    if re.search(r'\[(FAIL|FATAL)\]', text):
        raise ValueError('failure marker in serial log')
    turns = []
    cur = {}
    for line in text.splitlines():
        m = re.fullmatch(r'(TRACE_START_POS|PREFILL_LOGITS_FNV1A64):\s*0x([0-9a-fA-F]+)', line)
        t = re.fullmatch(r'(PROMPT_TOKENS|GEN_TOKENS):\s*([0-9,]*)\s*', line)
        if m:
            key, value = m[1], int(m[2], 16)
        elif t:
            key, value = t[1], tuple(int(x) for x in t[2].split(',')) if t[2] else ()
        else:
            continue
        if key == 'TRACE_START_POS':
            if cur:
                raise ValueError('incomplete trace')
        elif not cur or key in cur:
            raise ValueError('missing start or duplicate marker')
        cur[key] = value
        if key == 'GEN_TOKENS':
            if len(cur) != 4 or not cur['PROMPT_TOKENS']:
                raise ValueError('incomplete trace')
            turns.append(cur)
            cur = {}
    if cur or len(turns) != 2 or turns[0]['TRACE_START_POS'] != 0:
        raise ValueError('need exactly two complete turns starting from zero')
    if model.startswith('gemma3-'):
        # Gemma renders the full transcript, even when it reuses a cached prefix.
        # Require the first prompt and generated tokens at the start of turn 2.
        first, second = turns
        prefix = first['PROMPT_TOKENS'] + first['GEN_TOKENS']
        if second['PROMPT_TOKENS'][:len(prefix)] != prefix or len(second['PROMPT_TOKENS']) <= len(prefix):
            raise ValueError('Gemma retained transcript missing')
        positions = [int(x) for x in re.findall(r'(?m)^\[chat\] ctx=(\d+)/\d+', text)]
        if len(positions) != 2 or positions[0] != len(prefix) or positions[1] != len(second['PROMPT_TOKENS']) + len(second['GEN_TOKENS']):
            raise ValueError('Gemma context accounting mismatch')
        expected = 0 if interleaved else positions[0]
        if second['TRACE_START_POS'] != expected:
            raise ValueError('Gemma cached/rebuilt prefix position mismatch')
        # Compare semantic trace and context, not the intentionally different
        # cache reuse optimization on turn 2.
        second['TRACE_START_POS'] = positions[0]
        for turn, pos in zip(turns, positions): turn['CTX_END'] = pos
    elif turns[1]['TRACE_START_POS'] == 0:
        raise ValueError('Qwen retained context missing')
    return turns


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('baseline', type=Path); p.add_argument('interleaved', type=Path)
    p.add_argument('--model', choices=('qwen3-1.7b','gemma3-270m','gemma3-1b','gemma3-4b'), default='qwen3-1.7b')
    a = p.parse_args()
    try:
        left, right = [extract(x.read_text(encoding='utf-8-sig', errors='strict'), a.model, bool(i)) for i,x in enumerate((a.baseline, a.interleaved))]
        if left != right:
            for i,(l,r) in enumerate(zip(left,right),1):
                for key in l:
                    if l[key] != r[key]: print(f'FAIL: turn {i} {key} differs')
            return 1
        print('PASS: two-turn serial prompt IDs, model-aware context, prefill logits hash and generated IDs match')
    except (ValueError, OSError) as e:
        print(f'FAIL: {e}'); return 1
    return 0

if __name__ == '__main__':
    raise SystemExit(main())
