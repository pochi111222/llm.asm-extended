# asm-llm OS Extended v1.0.0
初回正式リリース（研究開発版） / 2026-12-02

## 目的と適用範囲
Linux等のホストOSをゲスト内で使用せず、x86-64 UEFIから独立カーネルを起動してLLM推論を行う。上流は https://github.com/alesha-pro/llm.asm （MIT）。既存NASM推論エンジンを再利用する。上流LICENSEを保持すること。
本版は検証済みv0.7.0の機能を固定し、表示・ISO名・コメント・文書のみ変更する。正式版は8GiB・4 vCPUのVMware UEFI環境で実行確認済み。BIOS版v0.4.0は別系統として保持する。

## 構成
```
Windows GUI -- VMware COM1 named pipe -- 独立ELFカーネル
                                              | NASM tokenizer / transformer
                                              | BSP + 最大3 AP (mailbox)
UEFI ISO -> BOOTX64.EFI -> BootInfo -> ExitBootServices -> CR3/stack切替
                |                          |
         FAT32 model disk             64bit RAM map
         MODEL.ASMBIN または MODEL.SPL + M000.BIN ...
```
UEFIローダーは1MiBの低位bounce bufferから高位RAMへコピーする。モデルは連続領域に再構成。カーネルは独自GDT/IDT、2MiBページによる16GiB identity map、最大64領域のbump allocatorを使用。解放・並行割当・領域横断割当は未実装。APはxAPIC/ACPI MADTから最大3個起動し、行列の行およびAttentionのヘッドを分担する。割り込み駆動の待機や一般OSのスケジューラは実装しない。

## 対応状況
| 項目 | 状況 |
|---|---|
| VMware UEFI / 8GiB / 4 vCPU | v1.0.0で動作確認済み |
| 4GiB以上の物理アドレス利用 | 動作確認済み |
| 先頭16GiB未満の物理アドレス空間マッピング | 実装済み、全域未検証 |
| 1～4コア推論 | 動作確認済み（起動時回帰試験含む） |
| Qwen3-1.7B Q8_0 FP16 scale ASMBIN | 動作確認済み |
| 分割FAT32ロード | 約1.71GiBで動作確認済み |
| 4GiB超モデルデータロード | 対応実装済み、実際の4GiB超で動作未確認 |
| 4GiB超モデル推論 | モデル形状制約・必要RAM等の検証が残る |
| x86-64物理実機 | 対応を想定した実装済み、動作未確認 |
| ARM/Raspberry Pi | 将来の研究課題 |

ローダーは最大12GiBのサイズを受理する設計だが、4～16GiBの範囲内に十分な単一連続Conventional RAMが必要であり、12GiBの実ロードを保証しない。カーネルはASMBIN v2、flags=7、dim=2048、hidden=6144、28 layers、16 heads、8 KV heads、head dim=128、vocab=151936、HT mask=524287等を固定検査する。context=2048、生成上限1024。任意モデル対応ではない。日本語出力の品質はモデルと推論方式に依存し、正確性は保証しない。

## 文書
- BUILD-v100.md: 構築・操作・最終試験
- VALIDATION-v100.md: 開発履歴・検証記録・今後の課題

16GiB以上の物理アドレスは現行実装では未対応。16GiB搭載環境も未検証であり、搭載RAM全量を利用できる保証はない。
