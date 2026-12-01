# v0.5.4 独自GDT/IDT
v0.5.3を基に、独自GDT、256個のIDTゲート、例外番号・エラーコード・RIP（#PFではCR2）の出力を追加。UD2とINT3からの復帰を検証する。その他の例外は停止する。IF=0を維持し、外部IRQ、TSS/IST、SMP、AVX状態保存は未対応。例外処理は現行スタックとFXSAVEに依存する。モデルディスクは変更不要。
ビルド: bash 04-uefi-loader/build.sh
