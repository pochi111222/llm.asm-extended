> **v2.0.0（2026-12-25）: ARM64・Snapdragon NPU実機対応（実験的・ソース公開版）。** [リリースノート](docs/v200/RELEASE_NOTES.md) / [ビルド条件](docs/v200/BUILD_AND_RUN.md)

# asm-llm OS Extended v1.9.0（ベアメタちゃん）

[llm.asm](https://github.com/alesha-pro/llm.asm) を拡張し、x86-64 UEFIの独立OS上で
ローカルLLMを動作させる研究開発プロジェクトです。

v1.9.0では、完全ディスクレス起動、設定・モデルの読み取り専用RAMファイル、
ファームウェア引継ぎ後の独自ネットワーク処理、Gemma3 270M/1Bの稼働中切替を追加しました。
従来のISO・モデルディスク起動とハイブリッド起動も利用できます。

- [v1.9.0 リリースノート・検証結果](RELEASE_V190.md)
- [ネットワークブートの設定・運用](scripts/netboot-v190/README.md)
- [v1.8.0 リリースノート](RELEASE_V180.md)

通常ISOの再生成は UEFI_OUT_DIR=build/v190 bash 04-uefi-loader/build.sh です。
配布物にモデル重みは含まれません。検証環境はARM64 Windows/WSL2上のx86-64 QEMU/OVMFです。
ARM64ゲスト、Raspberry Pi GWの実機運用は次の検証課題です。

<details>
<summary>v1.8.0の開発・検証記録とプロジェクトの背景</summary>

# asm-llm OS Extended

**v1.8.0 FINAL — 2026-12-12 / Bears Education Lab.**

[English](README.md) | [導入・操作](00_README_FINAL.md) | [リリースノート](RELEASE_V180.md) | [試験成績](TEST_STATUS_V180.md)

Alexey Fateev氏の[llm.asm](https://github.com/alesha-pro/llm.asm)を基に、ゲスト内でLinux等の汎用OSを使用せずにLLM推論を実行するx86-64ベアメタルOSの研究開発版です。既存NASM推論エンジンをFAST標準バックエンドとして維持します。

## 主な研究成果

- Qwen3 1.7B、Gemma 3 270M・1B・4Bの対話型テキスト推論。
- UEFI、独立ELFカーネル、物理メモリ管理、CPU物理アドレス幅と128GiBの上限に従う動的恒等マッピング。
- xAPIC/MADTに基づく最大32CPU（BSP含む）の管理、オンラインCPU内での推論コア選択。
- モデル形状・コンテキストに応じたワークスペース計画、ヘッド単位のAttention scratch。
- シリアル・Web UI・OpenAI互換API、SSE、推論排他、起動時のモデル選択・CONFIG.INI、QEMU NIC互換性改善。
- `/cpu`、`/bench`、`/backend`、`/mem`、`/net` の診断、実験的COMPAT演算バックエンド。

## 検証結果

| 試験 | 合格 |
|---|---:|
| VMware通信統合（270M） | 43/43 |
| VMwareモデル回帰（270M FAST/COMPAT・1B FAST） | 24/24 |
| ARMホスト上QEMU x86-64（270M・Qwen 1.7B・4B FAST） | 24/24 |
| x86-64 WSL1累積ホスト試験 | 41/41（初回34＋再試験7） |
| ARM64 WSL2新規ホスト試験 | 7/7（x86固有部分SKIPあり） |

VMでの実推論は1・2・4コア。128GiBは物理アドレス空間の設計上限であり搭載RAM容量の保証ではありません。32CPU・大容量境界はホストシミュレーションでの確認です。ARM上のQEMUはx86エミュレーションであり、ARMネイティブOSではありません。

## 導入

[正式版利用手順](00_README_FINAL.md)を参照してください。受入済みISOのSHA-256:

`d626d87e2935e52d5cefc552fd308289acf986c75bfc554200b279908f240235`

標準設定はContextSize=2048、Cores=1、MaxTokens=1024、NumericBackend=FAST、ネットワーク/Web無効です。実際の生成長は残りコンテキストにも依存します。モデルは別途準備し、ライセンスを遵守してください。認証・TLSのない研究用Web/APIは隔離環境でのみ利用してください。

## 数値演算の再現性と公式推論環境との互換性

v1.3.0 STEP178bで同一C/NASM実装のLinux・独自OS間46生成位置の全Logitsハッシュ一致を確認しました。v1.8.0のCOMPATはQ8重みをFP32展開した射影演算の参照バックエンドで、公式Hugging Face/PyTorch推論全体の互換実装ではありません。FASTとの差は研究対象です。数値再現性・生成品質・速度・メモリ・電力効率を分けて評価します。詳細な研究開発の記録は旧タグ `ext-v1.7.0` に保存されています。

## 制約

Gemma 4Bはテキストのみ。モデルロードには連続物理メモリ領域が必要です。任意モデル対応、ARM64/NPU、実行中のモデル入替、コンテキスト拡張、物理PCでの動作保証はありません。詳しくは[リリースノート](RELEASE_V180.md)。

## 著作権とライセンス

上流は[llm.asm](https://github.com/alesha-pro/llm.asm)、基準コミット `48feccbfd57cb669440f31ff64958d95bb8b848e`。[LICENSE](LICENSE)の原著作者表示とMIT許諾文を保持します。モデルのライセンスは別途確認してください。

研究開発：[Bears Education Lab.](https://www.bears-education-lab.com/)。研究用ソフトウェアであり生成内容の正確性は保証しません。

</details>
