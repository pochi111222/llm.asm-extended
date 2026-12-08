#!/usr/bin/env python3
"""Unified host/build/live evidence runner. Never turns a skipped gate into PASS.
Run on the development host; no Python or OS runtime dependency in bare metal.
Live manifest: {"models":[{"model":"qwen3-1.7b","url":"http://...",
"log":"qwen.log","source":"external","context":1024,"cores":4,"max_tokens":64}, ...]}
All three distinct models required. Serial logs are supplied from current build.
Manual hardware/semantic/serial-interleaving checks remain a separate gate.
"""
import argparse
import json
import os
import hashlib
import subprocess
import sys
import tempfile
from check_step258_net import verify_network_log
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MODELS = {"qwen3-1.7b": "9211CD97A9DF4B7C", "gemma3-270m": "C4C07230A15D2675", "gemma3-1b": "7F963E8E6502EE2F"}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--out', type=Path, required=True, help='directory for evidence')
    ap.add_argument('--full-build', action='store_true')
    ap.add_argument('--live-manifest', type=Path)
    ap.add_argument('--timeout', type=int, default=900, help='per-command timeout in seconds')
    ap.add_argument('--skip-host', action='store_true', help='live-only collection, host/build gates NOT_RUN')
    args = ap.parse_args()
    dest = args.out.resolve(); dest.mkdir(parents=True, exist_ok=True)
    results = {}

    def checkpoint():
        summary = {'gates': results, 'release_ready': False,
                   'build_gate_ready': all(results.get(k, {}).get('status') == 'PASS' for k in ('host','objects','build_normal','build_boot','build_gemma_numeric','build_gemma_smp')),
                   'all_executed_gates_pass': (all(r['status'] != 'FAIL' for r in results.values()) if any(r['status'] in ('PASS','FAIL') for r in results.values()) else None)}
        tmp = dest/'summary.json.tmp'
        tmp.write_text(json.dumps(summary, indent=2, ensure_ascii=False)+'\n', encoding='utf-8')
        tmp.replace(dest/'summary.json')
        return summary

    def record(name, status, **extra):
        results[name] = dict(status=status, **extra)
        print(f'{status}: {name}', flush=True)
        checkpoint()

    def run(name, command, env=None):
        logfile = dest / (name + '.log')
        record(name, 'NOT_RUN', reason='started, no completed result yet', log=logfile.name)
        try:
            with logfile.open('w', encoding='utf-8') as out:
                rc = subprocess.run(command, cwd=ROOT, stdout=out, stderr=subprocess.STDOUT, check=False, env=env, timeout=args.timeout).returncode
        except subprocess.TimeoutExpired:
            with logfile.open('a', encoding='utf-8') as out:
                out.write('\nTIMEOUT: command did not complete\n')
            rc = 124
        except OSError as e:
            logfile.write_text(str(e), encoding='utf-8'); rc = 127
        record(name, 'PASS' if rc == 0 else 'FAIL', exit_code=rc, log=logfile.name)
        return rc

    if args.skip_host:
        record('host', 'NOT_RUN'); record('objects', 'NOT_RUN')
    else:
        run('host', ['bash', 'scripts/test_step259_host.sh'])
        run('objects', ['bash', 'scripts/build_step255e_objects.sh'])
    # Isolate each run's outputs: old images cannot satisfy a current gate.
    iso_dir = Path(tempfile.mkdtemp(prefix='iso-run-', dir=dest)) if args.full_build else None
    variants = {'normal': ('0','0','0',''), 'boot': ('1','0','0','-boot-test'),
                'gemma_numeric': ('1','1','0','-selftest'), 'gemma_smp': ('1','0','1','-boot-test-smp-test')}
    for name, (boot, gemma, smp, suffix) in variants.items():
        gate = 'build_'+name
        if not args.full_build:
            record(gate, 'NOT_RUN'); continue
        env = {**os.environ, 'BOOT_SELFTEST':boot, 'GEMMA_SELFTEST':gemma, 'GEMMA_SMP_TEST':smp}
        env.pop('ISO_CONFIG', None)
        env['UEFI_OUT_DIR'] = str(iso_dir)
        if run(gate, ['bash', '04-uefi-loader/build.sh'], env): continue
        path = iso_dir/('asm-llm-ext-v1.7.0-step259-rc3'+suffix+'.iso')
        if not path.is_file() or not path.stat().st_size:
            record(gate, 'FAIL', reason='expected ISO missing'); continue
        try:
            report = json.loads(path.with_suffix('.verified.json').read_text())
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            if report['iso_sha256'] != digest:
                raise ValueError('ISO hash differs from verification report')
        except (OSError, ValueError, KeyError) as e:
            record(gate, 'FAIL', reason=str(e), log=gate+'.log'); continue
        record(gate, 'PASS', artifact=str(path.relative_to(dest)), sha256=digest, verification=report, log=gate+'.log')
    if args.live_manifest:
        try:
            entries = json.loads(args.live_manifest.read_text(encoding='utf-8'))['models']
            if len(entries) != 3 or {x['model'] for x in entries} != set(MODELS):
                raise ValueError('exactly three distinct known models required')
            for x in entries:
                model = x['model']; log = (args.live_manifest.parent / x['log']).resolve()
                s = log.read_text(encoding='utf-8-sig', errors='replace')
                # The old STEP224 logs are not evidence of the new runtime.
                if 'asm-llm OS Extended v1.7.0-step259-rc3 | UEFI |' not in s or ('Kernel model FNV1a64: 0x'+MODELS[model]).lower() not in s.lower():
                    record(model+'_identity', 'FAIL', reason='current version or known model hash missing')
                else:
                    record(model+'_identity', 'PASS')
                run(model+'_serial', [sys.executable, 'scripts/check_step225_logs.py', str(log), '--source', x['source'], '--context', str(x['context']), '--cores', str(x['cores']), '--max-tokens', str(x['max_tokens'])])
                net_ok, net_reason = verify_network_log(s)
                record(model+'_network', 'PASS' if net_ok else 'FAIL', reason=net_reason)
                if 'url' in x:
                    run(model+'_api', [sys.executable, 'scripts/test_step255e_live.py', x['url'], '--model', model, '--max-tokens', str(min(16,x['max_tokens']))])
                else:
                    # Sequential boots: archive the API script's actual exit status
                    # and stdout at each boot; supplied evidence is not a rerun.
                    path = args.live_manifest.parent / x['api_log']
                    api = path.read_text(encoding='utf-8')
                    ok = x.get('api_exit') == 0 and all(m in api for m in ('PASS: health, model ID, browser page '+model, 'PASS: query-string root', 'PASS: 96 sequential short connections', 'PASS: multi-turn nonstream protocol', 'PASS: SSE content', 'PASS: invalid model rejection'))
                    record(model+'_api', 'PASS' if ok else 'FAIL', evidence='supplied log, not rerun', log=str(path))
                if 'trace_baseline' in x and 'trace_interleaved' in x:
                    run(model+'_trace', [sys.executable, 'scripts/compare_step257_serial.py', str((args.live_manifest.parent/x['trace_baseline']).resolve()), str((args.live_manifest.parent/x['trace_interleaved']).resolve()), '--model', model])
                else:
                    record(model+'_trace', 'NOT_RUN')
        except (OSError, ValueError, KeyError, TypeError) as e:
            record('live_manifest', 'FAIL', reason=str(e))
    else:
        record('live_models', 'NOT_RUN')
    record('manual_integration', 'NOT_RUN', reason='NIC/DMA, serial/Web interleaving, numeric reference and stability need independent evidence')
    # Never infer release readiness from a partial run.
    summary = checkpoint()
    return 1 if summary['all_executed_gates_pass'] is False else 0

if __name__ == '__main__':
    sys.exit(main())
