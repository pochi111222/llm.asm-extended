# asm-llm OS Extended

**v1.7.0 FINAL — STEP259 RC3 正式凍結版（2026年12月8日）** / Bears Education Lab.

[English](README.md) | [構築・操作](docs/v170/BUILD_AND_RUN.md) | [設計](docs/v170/DESIGN.md) | [試験成績](docs/v170/ACCEPTANCE.md) | [制約](docs/v170/LIMITATIONS.md)

Alexey Fateev氏の[llm.asm](https://github.com/alesha-pro/llm.asm)を基にした、x86-64ベアメタルLLM推論OSです。独立したゲストカーネルはLinux等の汎用OSや外部TCP/IPスタックを実行時に必要としません。UEFIはExitBootServices前に利用し、Windows/WSLは構築・試験ホストとして利用します。

## v1.7.0の研究成果

- 動的仮想ページマッピング・解放・再利用、複数物理領域、AP TLB同期。
- x86-64依存部のHAL分離（ARM対応ではありません）。
- Qwen3 1.7B、Gemma 3 270M、Gemma 3 1Bの起動時モデル選択。選択したモデルだけをロードします。
- CONFIG.INIの優先順位（外部ディスク→ISO→内部既定値）と異常時のフォールバック。
- e1000、ARP、IPv4、DHCP・固定IP、TCP、HTTP、JSON、SSE、ブラウザ日本語対話、限定的OpenAI互換API。
- シリアル対話、1〜4コア推論、ホスト・ビルド・実VM回帰試験。

## 利用方法

[構築・操作ガイド](docs/v170/BUILD_AND_RUN.md)を参照してください。VMware UEFI、Secure Boot OFF、8 GiB VM、4 vCPU、ホストオンリーe1000の構成で検証しました。SSE2、AVX、AVX2、FMA、F16C、XSAVEを必要とします。モデルデータ・VMDKは配布対象外です。

通常版ISOは[GitHub Release](https://github.com/pochi111222/llm.asm-extended/releases/tag/ext-v1.7.0)（公開後）から取得するか、`bash 04-uefi-loader/build.sh` で構築できます。

**ネットワークは既定OFFです。認証・TLSなしの研究用実装なので、隔離されたホストオンリー環境だけで使用してください。**

## 最終試験成績

ビルド6/6、3モデル統合84/84、起動時数値回帰384/384、Gemma専用数値回帰46/46、FP32サンプル11,822/11,822、Web UI 7/7、最終受入4/4。4種類のISOは試験ホストでハッシュ照合・保存しました。試験済みバイナリとの同一性を保つため、バナーとISO名はRC3のままです。

数値再現性と生成品質は別の評価です。独立したPyTorch/Hugging Face参照推論との再比較、長期耐久、物理PC、他NIC、ARMは未検証です。公開版には試験成績の集計を含め、生のログ・画像は含めません。

## 著作権・ライセンス

上流：[llm.asm](https://github.com/alesha-pro/llm.asm)（Alexey Fateev氏）。拡張研究の当初基準コミットは `48feccbfd57cb669440f31ff64958d95bb8b848e`。[LICENSE](LICENSE)の原著作者表示とMIT許諾文を保持します。モデルのライセンスは別途遵守してください。

研究開発：[Bears Education Lab.](https://www.bears-education-lab.com/)。研究用ソフトウェアであり、生成結果の正しさを保証しません。旧版の文書は過去の記録です。
