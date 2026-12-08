#!/usr/bin/env python3
"""Host tests only: synthetic evidence tests must never imply a VM boot."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from integration_v170 import build_check, digest, VARIANTS, ROOT

class EvidenceTests(unittest.TestCase):
    def test_build_gate(self):
        with tempfile.TemporaryDirectory() as t:
            d = Path(t)
            self.assertFalse(build_check(d)[0])
            gates = {k: {'status':'PASS'} for k in ('host','objects')}
            for v in VARIANTS:
                iso = d/(v+'.iso'); iso.write_bytes(v.encode())
                h = digest(iso)
                iso.with_suffix('.verified.json').write_text(json.dumps({'iso_sha256':h}))
                gates['build_'+v] = {'status':'PASS','artifact':iso.name,'sha256':h}
            summary = d/'summary.json'
            def save(ready=True):
                summary.write_text(json.dumps({'build_gate_ready':ready,'gates':gates}))
            save(False); self.assertFalse(build_check(d)[0])
            save(); self.assertTrue(build_check(d)[0]) # synthetic hash correspondence only
            (d/'normal.iso').write_bytes(b'corrupt'); self.assertFalse(build_check(d)[0])
            (d/'normal.iso').write_bytes(b'normal'); self.assertTrue(build_check(d)[0])
            gates['build_boot'] = gates['build_normal'].copy(); save(); self.assertFalse(build_check(d)[0])

    def test_initial_session_and_blocked_capture(self):
        with tempfile.TemporaryDirectory() as t:
            d = Path(t)/'session'
            cmd = [sys.executable, str(ROOT/'scripts/integration_v170.py'), str(d)]
            def run(*args):
                return subprocess.run(cmd+list(args), capture_output=True, text=True)
            self.assertEqual(run('init').returncode,0)
            self.assertNotEqual(run('init').returncode,0)
            self.assertNotEqual(run('capture-api','qwen3-1.7b','http://127.0.0.1:1').returncode,0)
            self.assertNotEqual(run('report').returncode,0)
            result=json.loads((d/'phase3-report.json').read_text())
            self.assertFalse(result['build_verified']); self.assertFalse(result['release_ready'])
            self.assertFalse(result['phase3_evidence_ready_for_review'])
            self.assertEqual(result['live_checks'],'NOT_RUN')
            state=json.loads((d/'session.json').read_text()); state['source_sha256']='invalid'; (d/'session.json').write_text(json.dumps(state))
            self.assertNotEqual(run('report').returncode,0)

if __name__=='__main__': unittest.main(verbosity=2)
