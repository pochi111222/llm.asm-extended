#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step257b_host.sh
python3 scripts/test_step257c_tools.py
echo 'PASS: STEP257c integration evidence host tests (no VM)'
