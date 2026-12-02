# asm-llm OS Extended

**v1.0.0 — 初回正式研究リリース** / Bears Education Lab.

[English](README.md) | [構築手順](04-uefi-loader/BUILD-v100.md) | [検証記録](04-uefi-loader/VALIDATION-v100.md)

Alexey Fateev氏の[llm.asm](https://github.com/alesha-pro/llm.asm)を基に、ゲスト内でLinux等の汎用OSを使用せずにLLM推論を実行するx86-64ベアメタルOSの研究開発版です。既存NASM推論エンジンを再利用しています。

## 主な研究成果

- **4GiB物理メモリ境界の突破**：64ビット複数領域アロケータ、高位RAMへのモデル・KVキャッシュ配置を8GiB VMで確認。2MiBページで先頭16GiBの物理アドレス空間を恒等マッピングします。
- **UEFIネイティブ化**：独立ELFカーネル、ExitBootServices、独自ページテーブル・スタック・GDT・IDT。
- **マルチコア推論**：1～4コア選択、xAPIC/MADT、メールボックス、行列演算とAttentionの並列化。
- **分割モデルロード**：FAT32の単一ファイル制限を回避する1GiB単位の分割ロード。

## 対応状況と制約

| 項目 | 状況 |
|---|---|
| VMware UEFI / 8GiB / 4 vCPU | 動作確認済み |
| 4GiB以上の物理アドレス利用 | 動作確認済み |
| 16GiB未満の物理アドレス空間マッピング | 実装済み・全域未検証 |
| 16GiB搭載環境 | 動作未確認 |
| 16GiB以上の物理アドレス | 未対応 |
| Qwen3-1.7B Q8_0 FP16 scale ASMBIN v2 | 動作確認済み |
| 分割ロード（1,838,448,832バイト） | 動作確認済み |
| 4GiB超モデルデータロード | 対応実装済み・動作未確認 |
| 4GiB超モデル推論 | 未検証・モデル形状固定等の制約あり |
| x86-64物理実機 | 対応を想定した実装済み・動作未確認 |
| ARM / Raspberry Pi | 将来の研究課題 |

16GiBは搭載RAM容量ではなく物理アドレスの上限です。予約領域を除くため全RAMの利用は保証しません。ローダーは最大12GiBのサイズを受理しますが、4～16GiB内の単一連続RAM領域が必要です。任意モデル対応ではありません。アロケータの解放・並行割当・領域横断割当は未実装です。

## 構築と検証

[構築手順](04-uefi-loader/BUILD-v100.md)を参照してください。モデルは別途準備します。v1.0.0の4コア試験では生成775トークン、19.15 tok/sを記録しました。単発測定であり、統制された性能評価ではありません。

## 著作権とライセンス

上流は[llm.asm](https://github.com/alesha-pro/llm.asm)、基準コミットは `48feccbfd57cb669440f31ff64958d95bb8b848e` です。[LICENSE](LICENSE)の原著作者表示とMIT許諾文を保持しています。モデルのライセンスは別途確認してください。

研究開発：[Bears Education Lab.](https://www.bears-education-lab.com/)。研究用ソフトウェアであり、生成内容の正確性は保証しません。
