# v0.5.5
v0.5.4 の診断カーネルを ELF64 ET_EXEC に分離。Microsoft x64 ABI を維持し、handoff.S から ELF entry を呼ぶ。BootInfo v3 に CR3 と stack_base を追加。既存モデルディスクは変更不要。
KERNEL.ELF は EFI FAT イメージのルートに配置。単一 PT_LOAD、固定物理アドレス 32MiB、最大2MiB、BSSゼロ初期化。固定領域を確保できなければ停止。診断用のため RWX、16GiB identity map、ローダー内 BootInfo/map を維持。再配置、メモリ回収、TSS/IST、外部割り込み、推論は未実装。
PE/ELF コンパイル・リンク確認済み。ISO生成とVM実行は未確認（mkfs.vfat が検証環境にない）。
