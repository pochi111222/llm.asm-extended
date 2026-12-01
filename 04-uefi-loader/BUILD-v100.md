# v1.0.0 構築・操作手順
## 既存v0.7.0環境から更新
WindowsのWSL Ubuntu上で実行。v0.7.0がコミット済みであることをgit statusで確認する。
```bash
cd ~/llm.asm-extended
unzip -o /mnt/c/work/llm-extended-v1.0.0.zip
bash 04-uefi-loader/build.sh
cp build/uefi/asm-llm-ext-v1.0.0.iso /mnt/c/work/ISO/extended/
```
必要ツール: clang, lld, nasm, dosfstools, mtools, xorriso, qemu-utils, python3, unzip, file。既存環境では再導入不要。新規環境では上流とExtendedの全ソースが必要（本ZIPは差分）。
```bash
sudo apt install clang lld nasm dosfstools mtools xorriso qemu-utils python3 unzip file
```
## モデルディスク
v0.7.0で確認済みのmodel-split-v070.vmdkをそのまま使用する。再生成不要。新規生成する場合のみ以下を実行。
```bash
bash 04-uefi-loader/make-split-model-disk.sh models/qwen3-1.7b-q8_0.asmbin
```
MODEL.SPLは8バイトlittle endian総サイズ、M000.BINから1GiBずつ、最終片は残り。既存出力がある場合はスクリプトが停止する。RAW/VMDK比較後、Windowsへコピーし両側のSHA256を比較する。従来のMODEL.ASMBINディスクも使用可能だが、同時に複数のモデルディスクを接続しない。
## VMware
Other 64-bit、UEFI、Secure Boot無効、8GiB RAM、1 processor × 4 cores、既存SATAモデルディスク、COM1 named pipe `\\.\pipe\llmasm-uefi`（server/application、connect at power on、yield CPU）。ISOのみ差し替える。実機ではCOM1やファームウェアの互換性確認が必要。CPUはSSE2/AVX/AVX2/FMA/F16CおよびXSAVEを必要とする。
Windows GUIは既存llmasm_chat_v021.py/EXEを使用。接続後、小文字aを送信。全起動試験がPASSし、v1.0.0のプロンプトが出ることを確認。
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
期待値: model FNV 9211CD97A9DF4B7C、prefill FNV 16B4B963A38ED86E、入力23・生成775、ctx800、matmul90376、attention22400、空き容量はmodel_init後と同じ。FAILや停止がないこと。性能は合否条件にしない。ログを保存し、確認後のみコミット・タグ付け。
```bash
git add 04-uefi-loader/
git commit -m "Extended v1.0.0: First stable research release"
git tag -a ext-v1.0.0 -m "First formal research release"
git bundle create /mnt/c/work/llm-extended-v100.bundle --all
```
Git bundleはモデルや未追跡ファイルを含まない。モデル、GUI、試験ログ、VMDKを別途バックアップする。
