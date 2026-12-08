# システム設計・実装仕様（v1.7.0 FINAL）

対象：STEP259 RC3の実装。詳細な開発記録・生の試験証跡は内部保管。

## 全体構成

```text
Windows host / VMware (UEFI, x86_64)
  ├─ COM1 named pipe ← serial GUI / testbed
  ├─ host-only NIC ← HTTP client / browser
  └─ VM
      UEFI loader (probe.c / handoff.S / uefi_nic.inc)
        FAT boot media / CONFIG.INI / model disks
        model detection → select → load/check → BootInfo
        firmware NIC handoff → ExitBootServices
      Independent kernel (kernel.c / kernel_entry.S)
        x86_64 HAL / GDT / IDT / AP startup / SMP
        physical_memory.c → memory_manager.c → page mapping
        Qwen3 NASM or Gemma3 runtime + tokenizer/template
        BSP serial / network polling → HTTP/JSON → inference ownership
        e1000 DMA → Ethernet → ARP/IPv4 → DHCP/ICMP/TCP → Web/API
```

Linux、Windows、WSL、Pythonはホスト・ビルド・試験環境であり、ゲストの独立推論カーネルにおける実行時依存ではない。UEFIサービスはExitBootServicesより前に使用する。モデルロードはUEFIファイルシステムを使用し、独立カーネルに汎用ストレージドライバを実装したという意味ではない。

## 起動・メモリ・CPU

- `04-uefi-loader/probe.c`, `bootinfo.h`, `handoff.S`: FATメディア探索、モデルファイル検査、設定解決、カーネルELFロード、BootInfo、CR3/stack引継ぎ。
- `physical_memory.*`, `memory_manager.*`, `hal/x86_64/`: 予約領域を除外した複数物理領域、ページ単位の仮想割当・解放・再利用、x86_64のページテーブルとTLB操作。モデルは連続ロード方式を維持。上位RAMを使用できることと任意のRAM容量の対応は別。
- `smp_probe.inc`, `ap_trampoline.S`: xAPIC AP起動、メールボックス、AP park/wake、最大4コア。AP障害時の安全側停止。CPU命令要件 SSE2/AVX/AVX2/FMA/F16C。
- `shared/*.asm`: Qwen3系NASM推論。`gemma_runtime.c`, `gemma_tokenizer*.c`, `gemma_chat.c`: Gemma3 ASMBIN v3、Q8_0、テンプレート・トークン処理。数値再現性を基準ログで確認。

## モデル管理

| モデル | 受入時のディスク | モデルFNV1a64 |
|---|---|---|
| Qwen3 1.7B | model-split-v070.vmdk | 9211CD97A9DF4B7C |
| Gemma3 270M | gemma-model-disk-v166.vmdk | C4C07230A15D2675 |
| Gemma3 1B | gemma-1b-model-disk-v199.vmdk | 7F963E8E6502EE2F |

FNV1a64はモデルの同一性確認用で暗号学的署名ではない。FAT単一MODEL.ASMBINまたはMODEL.SPL＋分割ファイルの既存方式を使用する。選択番号は検出順で変わり得る。起動後のモデル切替はない。

## 設定管理

`boot_config.h` は最大4096バイトの設定を階層ごとに検証。外部ディスク > Boot ISO > 内部既定値。異常・複数候補の同一優先階層は無効。未知のキーを拒否し、選択した階層全体を採用（階層間の部分マージではない）。未指定キーは内部既定値。値は次の範囲でパースされる。

| セクション/項目 | 値 | 既定 |
|---|---|---|
| Runtime.ContextSize | 512–2048、16の倍数 | 2048 |
| Runtime.Cores | 1–4（利用可能CPUに依存） | 1 |
| Runtime.MaxTokens | 1–1024（残りcontext等にも制約） | 1024 |
| Boot.ModelSelect | MENU / AUTO | MENU |
| Boot.DefaultModel | AUTO / QWEN17 / GEMMA270 / GEMMA1B | AUTO |
| Network.Enabled | 0 / 1 | 0 |
| Network.DHCP | 0 / 1 | 1 |
| Network.IPAddress, SubnetMask, Gateway | IPv4 dotted decimal | 0.0.0.0 |
| Web.Enabled | 0 / 1 | 0 |
| Web.Port | 1–65535 | 8080 |

## 通信・アプリケーション

`uefi_nic.inc`, `network_runtime.inc`, `net/`: UEFI NIC専有化・リセット、PCIコマンドとBAR、UC MMIO、DMA領域、NICポーリングを分離。対応外や安全条件不成立時は通信を無効化する。TCPは有限な接続管理、TIME_WAIT保持512件（120秒）、容量不足のSYN拒否を `/net` の `tcp_admission_full` で診断。DHCP・固定IPv4、ARP・ICMP、TCP、HTTPを段階処理する。一般UDPソケット・DNS/NTPなどは提供しない。

| API | 用途 |
|---|---|
| GET / | Web UI |
| GET /health | 稼働確認 |
| GET /v1/models | 現在のモデルID |
| POST /v1/chat/completions | 限定的OpenAI形式、非stream/SSE |

HTTP header 4096B / body 32768B、最大32 messages（さらにコンテキスト・内部バッファ制約あり）。正しいモデルID、文字列content、対応role、max_tokens、streamを使用。任意のOpenAIパラメータは保証しない。SSEはdataイベントと[DONE]。推論はシリアルとWebで排他し、RC3はバックエンド終了・AP park後に所有権を解除して終端応答を送信。妥当な競合推論は503、不正chat要求は400。busy時のrootなども503の場合あり。Web履歴とシリアル履歴の内部管理はモデルに依存し、GemmaはWeb介入後に履歴を再構築する場合がある。

## セキュリティ境界

無認証HTTP、TLSなし、単一推論所有権。隔離されたVMware環境用。入力検証・有限バッファ・MMIO/DMA安全確認はあるが、外部公開に耐えるセキュリティ監査の代替ではない。詳細はソースコードと既知の制約を参照。
