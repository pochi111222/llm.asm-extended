# v1.7.0 構築・導入・操作ガイド

## 1. 公開ISOとモデル準備

GitHub Release `ext-v1.7.0`（公開後）から通常版ISOと `SHA256SUMS.txt` を取得し、同一ディレクトリで `sha256sum -c SHA256SUMS.txt` を実行する（全4 ISOが必要）。名称と内部バナーはSTEP259 RC3のまま。ネットワークは既定OFF。再ビルドする場合は以下を使用する。

モデルファイル・VMDKは含まれない。対応するQ8_0 ASMBINの生成とFAT32モデルディスクの準備は旧版のモデル準備資料 [BUILD-v160](../../04-uefi-loader/BUILD-v160.md)、[BUILD-v130](../../04-uefi-loader/BUILD-v130.md)、[ASMBIN v3](../../ASMBIN-v3-gemma.md) を参照する（旧版のISO生成コマンドや名称は現版と異なる）。`scripts/export_weights.py`、`scripts/export_gemma_weights.py`、`04-uefi-loader/make-*-model-disk.sh` 等の引数は各スクリプトを確認する。任意のモデル形状を保証しない。

通常版だけの構築：`bash 04-uefi-loader/build.sh`。出力は `build/uefi/asm-llm-ext-v1.7.0-step259-rc3.iso`。

## 2. 再現ビルド（必要な場合のみ）

WSL Ubuntu等のビルドホストでclang, lld, nasm, Python3, awk, file, truncate, dosfstools, mtools, xorrisoを準備。ホスト回帰用にgcc等も必要。VMDKの新規作成にはqemu-img（qemu-utils）が必要。Ubuntu等のビルドホストを使用する。

```bash
python3 scripts/integration_v170.py evidence-final-rebuild init --phase 4
python3 scripts/integration_v170.py evidence-final-rebuild build
cat evidence-final-rebuild/build/summary.json
```

`build_gate_ready:true` を確認。新規セッション名を使い、旧証跡を上書きしない。新規ISOのハッシュはツールチェーンやFAT/ISO生成時刻で変わり得る。既存の受入済みバイナリの同一性は `freeze_iso.py` で確認し、新規ビルドを同一の実行証跡で無条件に合格扱いしない。

| ISO末尾 | 用途 |
|---|---|
| `step259-rc3.iso` | 通常利用 |
| `step259-rc3-boot-test.iso` | Qwen起動・SMP回帰 |
| `step259-rc3-boot-test-smp-test.iso` | Gemma両モデルのSMP回帰 |
| `step259-rc3-selftest.iso` | Gemma270M専用数値試験、終了後VM停止 |

## 3. VMware設定

- x86_64 UEFI、Secure Boot OFF、8 GiB VM、4 vCPU、e1000ホストオンリー、COM1 named pipe（既存GUIと同じ設定）、起動時接続有効。
- CD/DVDに通常版ISO、既存モデルVMDK 3台をSATAに接続。設定ディスクは最大1台。切替はVM電源OFF時のみ。
- ホストのRAMにも十分な余裕を確保する。8GBホストで8GB VMを使うとホストのメモリ逼迫・ページングが起き得る。試験時は不要アプリを閉じる。無理な増量はしない。
- 起動後シリアルGUIで必要に応じて `a` を入力。MENU時に表示されるモデル番号を選択。AUTO時は指定モデルが選択される。既存ディスクの順序は固定番号として保証しない。
- `READY` または対話プロンプトを確認して入力する。

## 4. CONFIG.INI

外部設定ディスクにCONFIG.INIを配置するとISO設定より優先される。元の `04-uefi-loader/CONFIG.INI.example` はネットワーク無効。受入時のDHCP設定例：

```ini
[Runtime]
ContextSize=2048
Cores=4
MaxTokens=64
[Boot]
ModelSelect=MENU
DefaultModel=AUTO
[Network]
Enabled=1
DHCP=1
IPAddress=0.0.0.0
SubnetMask=0.0.0.0
Gateway=0.0.0.0
[Web]
Enabled=1
Port=8080
```

固定IPの場合はDHCP=0とし、IPAddressとSubnetMaskを実ネットワークの未使用値に設定する。192.0.2.10は文書用の例示アドレスであり、実際に割り当てない。Gateway=0.0.0.0は隔離サブネット用。自動選択するにはModelSelect=AUTO、DefaultModel=GEMMA270等を指定。新規の設定ディスクは、既存出力がないことを確認して `bash 04-uefi-loader/make-config-disk.sh /path/to/CONFIG.INI`。出力 `build/uefi/config-disk.vmdk`。既存ディスクを保存し、複数外部設定を同時接続しない。

## 5. シリアル操作

| コマンド | 動作 |
|---|---|
| /help | 使用可能コマンド確認 |
| /clear | 会話コンテキストをクリア |
| /mem | モデル・arena・VM・context等の診断 |
| /net | ネットワーク状態・エラー診断 |
| /cores | コア数の設定/確認（詳細は/help） |
| /trace, /notrace | 数値トレースの切替 |
| /think, /nothink | Qwenの思考モード切替 |
| /halt | 停止（モデルごとの/helpを確認） |

## 6. Web操作とAPI

`[net] IPv4 ... port ...` に表示されたアドレスをブラウザで開く。会話欄は上限まで伸び、その後内部スクロール。送信、入力クリア（未送信テキストのみ）、履歴クリア、ログ保存（UTF-8）、中止・再試行。回答の品質はモデルによる。ブラウザ中止の表示と再推論は検証したがカーネル中止遅延は未測定。

Windows PowerShellでの例（IPは実際の値に変更）：

```powershell
$base='http://192.0.2.10:8080'
curl.exe "$base/health"
curl.exe "$base/v1/models"
$body=@{model='gemma3-270m';messages=@(@{role='user';content='Hello'});max_tokens=16;stream=$false} | ConvertTo-Json -Depth 5
Invoke-RestMethod -Uri "$base/v1/chat/completions" -Method Post -ContentType 'application/json' -Body $body
```

モデルIDは `/v1/models` の結果を使用。stream=trueでSSE。APIは限定互換。過負荷503時は先行処理の完了を待って再試行。400時はモデルID、JSON、入力条件を確認。

## 7. 診断・復旧

`/net` のstate=3、source=1(DHCP)または2(固定IP)を確認。DMA_quarantine、rx_drop、tx_fail、tcp_admission_fullが増加したときはログを保存。ネットワークが利用できなくてもシリアル動作を確認し、安全チェックは解除しない。設定警告の場合は外部CONFIG.INIを取り外し、ISO/内部既定値へ切り替える。重大なFAIL/FATALやAP faultではVMを停止して証跡を保全する。

## 8. 公開版での回帰試験

`bash scripts/test_step259_host.sh` でホスト側の累積試験を実行できる。実VMとの接続試験用ソースは `tools/phase4-release/` に収録。Windows側の依存は `python -m pip install pywin32 psutil`。実IP・モデルIDを指定し、シリアルGUIとテストツールが同時に同じpipeを占有しないようにする。内部基準ログや生証跡を必要とする比較ツールは公開版だけでは元の監査を再実行できない。新しい試験結果を採取するか必要な基準データを別途準備すること。
