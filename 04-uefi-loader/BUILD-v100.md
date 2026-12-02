# Build and run v1.0.0 / 構築・操作手順

From the repository root on Ubuntu or WSL Ubuntu:

```bash
sudo apt update
sudo apt install clang lld nasm dosfstools mtools xorriso qemu-utils python3 python3-venv file
bash 04-uefi-loader/build.sh
```

ISO: `build/uefi/asm-llm-ext-v1.0.0.iso`.

Prepare Qwen3-1.7B BF16 weights, config.json and tokenizer.json separately in `models/qwen3-1.7b-bf16/`. Respect the model license. If the weights are sharded, the included merge script expects `model-*-of-*.safetensors` in that directory. Do not run it on an already merged model.

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install numpy
# Only for sharded weights:
# python scripts/merge_safetensors.py
python scripts/export_weights.py --model-dir models/qwen3-1.7b-bf16 --out models/qwen3-1.7b-q8_0.asmbin --scale-dtype fp16
bash 04-uefi-loader/make-split-model-disk.sh models/qwen3-1.7b-q8_0.asmbin
```

The script creates `build/uefi/model-split-v070.raw` and `.vmdk`, compares them and prints SHA256. Existing outputs must be moved before retrying. Verify SHA256 again after copying the VMDK to the host. The manifest MODEL.SPL contains the total size as an 8-byte little-endian integer; M000.BIN onward contain 1 GiB chunks (last chunk may be shorter). A single MODEL.ASMBIN disk is also supported. Attach only one model disk.

VMware: Other 64-bit, UEFI, Secure Boot off, 8 GiB RAM, one processor with four cores, SATA model VMDK, boot ISO, COM1 named pipe `\\.\pipe\llmasm-uefi` (server/application, connect at power on, yield CPU). Connect the [Windows client](../tools/windows/README.md), send lowercase `a`, wait for `asm-llm>` and check startup tests. CPU must expose SSE2, AVX, AVX2, FMA, F16C and XSAVE. Physical hardware is untested.

Commands: `/clear`, `/think`, `/nothink`, `/cores 1` through `/cores 4`, `/cores`, `/trace`, `/notrace`, `/profile`, `/noprofile`, `/mem`, `/help`, `/halt`.

Regression: `/trace`, `/nothink`, `/cores 4`, `/clear`, then `ちらし寿司の作り方を教えてください。`, then `/mem`. For the exact tested model, expected model FNV1a64 `9211CD97A9DF4B7C`, prefill hash `16B4B963A38ED86E`, 23 input / 775 generated tokens, context 800, matmul 90376 and attention 22400 dispatch groups. Free allocator bytes should be unchanged. Speed is not a pass criterion.

## 日本語補足

上記コマンドをリポジトリ直下で実行します。モデルの取得は別途行い、分割safetensorsの場合のみ統合スクリプトを使用します。変換・ディスク作成には十分なRAMとディスク空き容量が必要です。モデルディスクをWindowsへコピーした後はSHA256を照合してください。

## VMware
Other 64-bit、UEFI、Secure Boot無効、8GiB RAM、1 processor × 4 cores、既存SATAモデルディスク、COM1 named pipe `\\.\pipe\llmasm-uefi`（server/application、connect at power on、yield CPU）。ISOを接続して起動する。実機ではCOM1やファームウェアの互換性確認が必要。CPUはSSE2/AVX/AVX2/FMA/F16CおよびXSAVEを必要とする。
Windows GUIは tools/windows/llmasm_chat_v021.py を使用し、Pipe欄を上記UEFI用パスに変更する。接続後、小文字aを送信。全起動試験がPASSし、v1.0.0のプロンプトが出ることを確認。
## コマンド
| コマンド | 動作 |
|---|---|
| /clear | 会話履歴リセット |
| /think /nothink | 思考モード切替 |
| /cores /cores 1～4 | 使用コア確認・設定（オンライン数以内） |
| /trace /notrace | トークン列・prefillハッシュ表示切替 |
| /profile /noprofile | 並列処理時間計測切替（既定OFF） |
| /mem | モデル・arena・空き容量・context表示 |
| /help | ヘルプ |
| /halt | 停止 |
## 最終試験（1ショット）
起動後 `/trace` → `/nothink` → `/cores 4` → `/clear` → `ちらし寿司の作り方を教えてください。` → `/mem`。
期待値: model FNV 9211CD97A9DF4B7C、prefill FNV 16B4B963A38ED86E、入力23・生成775、ctx800、matmul90376、attention22400、空き容量はmodel_init後と同じ。FAILや停止がないこと。性能は合否条件にしない。ログを保存して検証結果を確認する。性能は合否条件にしない。
