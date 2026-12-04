# llm.asm Japanese Chat V0.2.3

V0.2.2 の Windows 名前付きパイプ通信、ログ保存・消去、Pipe 設定保存を維持。
起動ログから Gemma3 / Qwen3 を判定。Gemma3 の Think ボタンを無効化し、メモリボタンを追加。
送信・再接続・切断時に生成速度をリセット。旧 Gemma 初期化専用版と診断終了表示にも対応。
READY 単独では入力可能と判定しない。asm-llm> の行を待つ。
途中接続でモデル識別ログがない場合は未判定（Think ボタンは従来通り）。

Windows: python llmasm_chat_v023.py
EXE: python -m PyInstaller --onefile --windowed --name llmasm_chat_v023 llmasm_chat_v023.py

Python 構文確認済み。Windows GUI / VMware 接続は未検証。
