# v1.0.0 検証記録と開発履歴
## 開発履歴
| 版 | 到達点 |
|---|---|
| 0.1–0.4 | BIOSメモリ診断、16GiBマップ、高位RAM、複数領域管理 |
| 0.5.0–0.5.4 | UEFI、BootInfo、モデル高位ロード、独立CR3/stack/GDT/IDT |
| 0.5.5–0.5.9 | ELF分離、allocator、SIMD、NASM model_init/forward |
| 0.6.0–0.6.1 | UTF-8対話、BIOS/UEFIトークン回帰 |
| 0.6.2–0.6.4 | AP起動、mailbox、並列行列演算試験 |
| 0.6.5–0.6.7 | 2コア推論、Attention並列化、最大4コア |
| 0.6.8 | SMP計測、未使用APポーリング調整 |
| 0.7.0 | FAT32分割ロードと推論確認 |
| 1.0.0 | 機能固定、正式版文書整備 |

## v0.7.0実測ログ
出典: v0.7.0開発時のシリアルログ（非同梱）。モデル1,838,448,832 bytes、2分割（1,073,741,824 + 764,707,008 bytes）。ロード後・カーネル移行後FNV1a64=9211CD97A9DF4B7C。4コア起動、各コア構成のForwardハッシュ一致、入力23、生成775、ctx800、prefill FNV=16B4B963A38ED86E。v0.6.8ログとの入力・生成CSVおよびprefillハッシュ一致。空き容量0x173C68500は推論前後同じ。

## 性能参考値（decode tok/s）
| 版 | 1コア | 2コア | 3コア | 4コア |
|---|---:|---:|---:|---:|
| 0.6.5 | 7.81 | 13.46 | — | — |
| 0.6.6 | 7.58 | 14.46 | — | — |
| 0.6.7 | 7.51 | 13.49 | 17.15 | 19.41 |
| 0.6.8 | — | 11.85 | — | 18.42 |
| 0.7.0 | — | — | — | 17.00 |
出典: v0.6.5～v0.6.8開発時のシリアルログ（非同梱）および上記v0.7.0ログ。同一質問、775生成トークン。バッテリー駆動、ホスト負荷、計測ON/OFFなどの条件が統一されていない。単発測定のため版間性能の優劣は確定しない。v0.6.8の4コア待ち時間5.037秒、2コア2.604秒（prefill/decode/closing合計）。AP残演算を含み純粋な同期コストではない。

## 残る課題
モデル形状固定解除、4GiB超実データロード、より大きなモデルの推論、物理実機、長時間安定性、異常入力・OOM網羅試験、電源条件を統一した性能評価、ARM移植。順序は機材・時間に応じて決める。現行の高位RAM連続割当制約、最大4コア、ポーリング待機、割り込み無効、一般OS機能なしを明記する。

## 正式版の検証 / Final release validation

VMware UEFI, 8 GiB, 4 vCPUs; Qwen3-1.7B Q8_0 FP16 scales. Final serial log: [v1.0.0](../validation/v1.0.0-uefi.txt).

| Metric | Observed |
|---|---|
| PASS / FAIL markers | 62 / 0 |
| Model FNV1a64 | 9211CD97A9DF4B7C |
| Model address | 0x140086000 |
| Prefill FNV1a64 | 16B4B963A38ED86E |
| Input / generated tokens | 23 / 775 |
| Prefill | 905 ms / 25.40 tok/s |
| Decode | 40466 ms / 19.15 tok/s |
| Context | 800 / 2048 |
| Free allocator bytes before / after | 0x173C68500 / 0x173C68500 |

Four fixed forward-step hashes agree across 1–4 cores. The final run is a single observation, not a controlled benchmark. The first 16 GiB physical address range is mapped; neither a 16 GiB VM nor physical hardware has been validated. Actual >4 GiB model data loading remains untested.
