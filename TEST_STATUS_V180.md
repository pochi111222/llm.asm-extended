# v1.8.0 FINAL acceptance / 最終試験成績

2026-12-12、受領済み試験結果と実行報告に基づく判定。以下のファイル名は開発者保管証跡の識別子であり、公開配布物への同梱を意味しない。

| 試験 | 判定 | 証跡 |
|---|---:|---|
| Core VMware 270M 通信統合 | 43/43 | 20261212-162944-679644.zip |
| Core VMware 270M FAST | 8/8 | 20261212-190033-654881-FAST-gemma3-270m.zip |
| Core VMware 270M COMPAT | 8/8 | 20261212-191211-439371-COMPAT-gemma3-270m.zip |
| Core VMware 1B FAST | 8/8 | 20261212-193226-659361-FAST-gemma3-1b.zip |
| ARM QEMU x86 270M/Qwen/4B FAST | 24/24 | 20261212-194731-442277.zip |
| Core WSL1 x86累積 | 41/41 | 20261212-212856-core-regression.zip（34/41）、20261212-214439-core-retry.zip（残り7/7） |
| ARM WSL2 新規ホスト | 7/7 | 20261212-203541-hostfix.zip のSTEP260,263a,b,264,265,266,267（x86固有SKIPあり） |

VM試験91/91、x86ホスト41/41、ARM新規7/7。重複を含む判定件数139/139。初期ARMの旧累積試験はx86命令等により未完了であり、x86ホストで別途確認した。Core初回の7件はClang UBSanライブラリ不足、追加後の同じソースで7/7。初回エラーを消去したという意味ではない。

## 条件と結果の範囲

- Core VMware: Intel Core i5-1035G1、RAM8GBホスト、270M 4GiB、1B 8GiBゲスト。通信統合、連続20回、API/SSE、排他、クライアント切断復帰、長文生成（MaxTokens=1024）。
- Snapdragon X Elite ARM64ホスト、WSL2/QEMU TCG x86-64、270M 4GiB、Qwen/4B 8GiBゲスト、短文試験MaxTokens=64。1/2/4推論コア、FAST、API、メモリ/NICカウンタ比較。
- Core/ARMの270M FASTで同一プロンプトのprefill logitsハッシュが一致。各モデル・各バックエンド内の1/2/4コアの再現性を確認した範囲。すべての生成位置の全Logits比較や公式参照実装との完全一致ではない。
- ARM共通ホスト試験はx86固有命令をSKIPする場合がある。Core x86でGCC/Clang・UBSanおよびネイティブベクトル命令を確認。大容量・多CPUの境界は合成データによる検証。
- 受入済みISOのSHA-256はARM一括結果に記録されている。Coreの個別結果にISOハッシュがない場合は利用者の運用記録に依存する。ソース完全一致の独立再ビルド監査ではない。

詳細な限界は [RELEASE_V180.md](RELEASE_V180.md)。

## 証跡ZIP SHA-256（受領時）

```text
d3a856cb9709ffedf31e0bd95376406773dae53200bc547b3a39f046cc64db54  20261212-162944-679644.zip
dfa9afe5a0115d0f0abaf3e0417d8422773978d74b0c8cf4a98f16201b8bf88a  20261212-190033-654881-FAST-gemma3-270m.zip
2ea1f5fa1a48e803dde7823717ab5772d466cea2ae1e3273a3cd8d55ca3defdb  20261212-191211-439371-COMPAT-gemma3-270m.zip
40e25a56b973806111cab3aa9fd05a65b5ecd2ed4a72a0933471593c15911c3b  20261212-193226-659361-FAST-gemma3-1b.zip
3d44a680cecdef7bcf43137ac9e0510b9d58eb5df48609f5f5d23f0be6e61b63  20261212-194731-442277.zip
954469b7e3c74bc7a6d05021cef8cbafad787f06372b20e23da21a267eed1097  20261212-212856-core-regression.zip
27e03232073152edfa31db36824efc14d49a895b5fb4e0415f1d3720581f8a6f  20261212-214439-core-retry.zip
bb7449befbd3712885372a4a3f0d3219c3e8354f361b326b41ed0f3be7d4145f  20261212-203541-hostfix.zip
```
