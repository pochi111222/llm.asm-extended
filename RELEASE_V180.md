# v1.8.0 FINAL release notes / リリース仕様

2026-12-12。受入試験完了、正式公開は凍結・配布作業による。ベース `3e5d7cb` (v1.7.0 FINAL)。STEP268受入済みISO SHA-256 `d626d87e2935e52d5cefc552fd308289acf986c75bfc554200b279908f240235`。内部バナー `v1.8.0-step260-lab` とビルド名を保持する。実行コード・ビルド入力の変更を伴う表示名更新は行わない。

## 仕様と既知の制限

- x86-64 UEFI、FAST NASMの既存CPU要件維持。ARM64ネイティブ、NPU、x2APICモード、CPUホットプラグは未対応。
- 動的identity mapは2MiBページ、CPU物理アドレス幅・128GiB物理アドレス上限。RAM搭載容量や全域利用の保証ではない。メモリモデルの連続領域制約、12GiBモデルファイル上限は維持。実際の12GiBロード・128GiB構成は未検証。
- CPU_LIMIT=32（BSP含む）、xAPIC ID 0..254のみ、実VM検証は4 vCPUまで。CONFIG Cores=1..32をオンライン数に制限。32CPUの動作・性能は未検証。
- ContextSize=512..2048（16の倍数）、MaxTokens<=1024。ライブcontext変更やrolling KV、コンテキスト延長なし。Gemma 4Bはテキストのみ、既知のプロファイルに限定。
- COMPATはFP32に展開したQ8重みとFP32活性値のスカラー射影。RMSNorm、RoPE、Attention、Softmax、Tokenizer等は従来実装。HF/PyTorchの全演算互換性は未達。速度低下あり。数値差・生成差は研究対象。
- シリアル/Web/API排他の既存仕様を維持。クライアント切断後の復帰は確認したが、カーネル側キャンセル時点を保証しない。Web/APIは認証・TLSなし、既定OFF。
- 270Mで通信統合・連続推論を検証。他モデルで同等の長期耐久、全バックエンド・全モデルの組合せ、物理PC、大容量最大構成は未検証。
- モデルウェイト、ローカルIP・会話を含む生試験ログ、個人用VMDKは公開資産に含めない。v1.7の凍結タグ・配布物を変更しない。

詳細は [STEP268.md](STEP268.md)、[TEST_STATUS_V180.md](TEST_STATUS_V180.md)。v1.9のネット起動・読み取り専用FS・稼働中モデル入替、v2のARM64/NPUは次期研究であり本版には含まない。
