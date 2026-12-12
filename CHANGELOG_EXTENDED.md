# 変更履歴

## v1.8.0 FINAL — 2026-12-12
- Gemma 1B/4B対応（4Bテキストのみ）、既存Qwen3/Gemma 270Mの回帰確認。
- STEP261: 既存CONFIGのMaxTokens=1024で長文生成確認。コンテキスト拡張なし。
- STEP262: QEMU NICのPCI I/O引き継ぎとBAR許容条件の改善。
- STEP263a/b: メモリ計画、物理領域管理、最大128GiB物理アドレス空間の動的恒等マップ。
- STEP264: 最大32CPU設計、動的APメタデータ/スタックと推論コア設定。
- STEP265: 動的ワークスペース計画・ヘッド別scratch。
- STEP266–268: CPU診断、FAST/COMPAT射影、ISA境界分離。
- ホスト試験スクリプト6本のビルド条件整備。x86累積41/41、ARM新規7/7（SKIPあり）、VM統合・モデル回帰91/91。
- 受入済みSTEP268 ISOを再ビルドせず採用する方針。既存v1.7タグを維持。

## v1.7.0 FINAL — 2026-12-08
- CONFIG、起動時モデル選択、メモリ管理・HAL、TCP/IP、Web、OpenAI互換API、SSE・排他・回帰試験。旧正式版の詳細は `ext-v1.7.0` タグおよび `release_final/`。

## 過去の開発履歴（原文）


## v0.4.0
- 最大64領域のBump Allocator、最大領域優先と空き領域探索。
- /mem の領域別・合計表示、/memtest の領域別割当と復元試験。
- 有効なメモリマップを必須化。ページングと推論エンジンは変更なし。

## v0.3.0
- 上位RAMを単一連続Heapの候補に追加。
- /memtest のHeap重複防止、メモリマップ長・割当サイズの検査追加。
- モデルロード、ページング、推論アルゴリズムは変更なし。

## v0.2.0
- 16GiB identity map、従来のAPIC MMIO属性を維持。
- /memtest で4GiBの単一アドレスを検証。
- Heap・推論処理は変更なし。

## v0.1.0
- /mem 診断を追加。
- 起動画面の名称と固定0.6B表記を修正。
- ページング、アロケータ、推論処理は変更なし。

## v0.0.0
- オリジナルを分離した基準版。

## v1.7.0 STEP255e — development integration
- Restore STEP224b + cumulative STEP255d; add real Qwen/Gemma backend adapters, history, shared inference lock, KV replay, live SSE, BSP NIC/TCP/HTTP runtime and host regression.
- Host suite executed. Full ISO and actual VM/model inference not verified; see STEP255e.md and logs. No v1.6.0 change.

## STEP256
DHCP T1/T2, reacquisition, TCP TIME_WAIT slots, UART receive staging, /net diagnostics and unified regression runner. C/GAS object builds and cumulative host regression passed; full ISO blocked by missing NASM. See STEP256.md.

## STEP257（RC1ソース候補）
STEP256から累積統合。接続世代・異常RST、NIC監視/DMA隔離、AP fault固定、4構成試験とELF検証を追加。host/objects PASS、完全ビルド4構成FAIL（NASMなし）、VM/実モデル未実施。詳細はSTEP257.md、統合手順はINTEGRATION_V170_RC1.md。第3・4回は未消費。

## v1.7.0 STEP257b
- ビルド前ツール確認・独立ステージ、ELF stripとmap、ISO/FAT/PE/ELFの検査、構成別ハッシュ記録を追加。
- 実行時ソース変更なし。完全ビルドは環境依存の未達ゲート。

## STEP257c
第3回試験準備完了（ソース候補）。詳細は STEP257c.md。

## STEP258 — v1.7.0 RC2 candidate
- UEFI PCI I/O exclusive NIC handoff, reset with bus master off, BAR/UC/identity revalidation, DMA rings installed before bus mastering.
- Source-bound phase 4 evidence, RC2 network log gate, preserved phase 3 VM results. Host GCC/Clang and C/GAS/PE gates passed; full ISO/VM not run here.

- STEP259 RC3: feature freeze; terminal response ordering, busy validation, bounded TCP tombstones, model-aware trace, consolidated testbed. See STEP259.md.
