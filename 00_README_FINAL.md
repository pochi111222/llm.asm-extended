# v1.9.0 release documentation

See [RELEASE_V190.md](RELEASE_V190.md) and [network boot guide](scripts/netboot-v190/README.md).

<details>
<summary>v1.8.0 release reference</summary>

# asm-llm OS Extended v1.8.0 FINAL

2026-12-12 / STEP268 受入済みISOを凍結する方針 / 研究用途

[README](README.md) | [日本語](README.ja.md) | [リリース仕様](RELEASE_V180.md) | [試験成績](TEST_STATUS_V180.md)

## 配布ISO

正式配布名 `asm-llm-ext-v1.8.0.iso`。受入済み `build/step268/asm-llm-ext-v1.8.0-step260-lab.iso` をバイト単位で保存します。内部バナーとビルド名の `step260-lab` は意図して維持します。SHA-256:

`d626d87e2935e52d5cefc552fd308289acf986c75bfc554200b279908f240235`

実ISOの保存・公開は開発者の凍結手順によります。モデルディスク・設定ディスク・生ログは配布ISOに含めません。v1.7.0はタグ `ext-v1.7.0` と従来の `release_final/` に保持します（同ディレクトリの成績はv1.7の過去の検証資料）。

## 起動と設定

UEFI、Secure Boot無効、x86-64対応CPU、COM1シリアル。VMwareではまず270M、4GiB、4 vCPUを推奨。1B/4B/Qwenは連続物理メモリの確保状況を見て8GiBを検討してください。ホストの空きRAM・ディスクを確認し、他VMとの同時稼働を避けます。モデル形式は対応プロファイル・ASMBIN仕様に従い別途準備。4Bは [STEP260-VM-PREP.md](STEP260-VM-PREP.md) と [STEP260-INTEGRATION-LAB.md](STEP260-INTEGRATION-LAB.md) を参照（当時の未検証記述は開発の記録）。

標準CONFIGは `04-uefi-loader/CONFIG.INI.example`。

```ini
[Runtime]
ContextSize=2048
Cores=1
MaxTokens=1024
NumericBackend=FAST
[Boot]
ModelSelect=MENU
DefaultModel=AUTO
[Network]
Enabled=0
DHCP=1
IPAddress=0.0.0.0
SubnetMask=0.0.0.0
Gateway=0.0.0.0
[Web]
Enabled=0
Port=8080
```

設定専用ディスクがISO標準より優先されます。設定ディスクは一枚にしてください。COMPATは起動時設定のみ（ライブ切替なし）。ネットワーク/Webは隔離した信頼できる環境で明示的に有効化し、`/net` とIP情報を確認。APIの `GET /v1/models` から実際のモデルIDを取得し、`POST /v1/chat/completions` を利用します。認証・TLSなしのためインターネットへ公開しないでください。

シリアルで `/help`、`/cpu`、`/backend`、`/mem`、`/net`、`/cores N`、`/clear`、`/bench` を利用できます。生成長はMaxTokensと残りコンテキストに従います。

## 再ビルド・試験

```bash
UEFI_OUT_DIR=build/v180-rebuild bash 04-uefi-loader/build.sh
```

必要ツール: clang, lld-link, ld.lld, nasm, python3, awk, file, truncate, mkfs.vfat, mmd, mcopy, xorriso。再ビルドは別資産として扱い、受入済みISOを上書きしないこと（実行時は別の出力ディレクトリを指定してください）。旧累積ホスト試験はx86-64 Ubuntuで実施し、GCC/Clang・UBSan・NumPyを準備。ARMの新規共通処理試験はx86専用部分のSKIPを記録します。

研究用。生成回答の正しさ、長期耐久、物理PC、最大構成を保証しません。

</details>
