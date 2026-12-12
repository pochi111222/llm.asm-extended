# Extended implementation — v1.8.0

正式版の導入は [00_README_FINAL.md](00_README_FINAL.md)、受入判定は [TEST_STATUS_V180.md](TEST_STATUS_V180.md) を参照。

| STEP | 拡張 |
|---|---|
| [260](STEP260-INTEGRATION-LAB.md) | Gemmaプロファイル拡張、4Bテキスト、ASMBIN v4 |
| 261 | 既存MaxTokens設定を1024へ戻し長文生成確認。新規コード変更なし |
| [262](STEP262.md) | QEMU NIC引き継ぎ互換性 |
| [263a](STEP263a.md) | 物理メモリ・モデルロードの計画と検査 |
| [263b](STEP263b.md) | 動的恒等マッピング・物理アドレス境界 |
| [264](STEP264.md) | 動的CPU管理・最大32CPU設計 |
| [265](STEP265.md) | 推論Arena・ヘッド別scratch |
| [266](STEP266.md) | CPU命令使用可能性・診断・ベンチマーク |
| [267](STEP267.md) | FAST/実験的COMPAT射影演算 |
| [268](STEP268.md) | 数値演算ISA境界の分離 |

STEP文書には作成当時の未検証状態が残っています。受入結果は最新成績を優先します。以前のBIOS/Multiboot、メモリ診断、v1.7までの詳細な履歴は `ext-v1.7.0` タグの旧README_EXTENDED.mdとSTEP文書を参照してください。
