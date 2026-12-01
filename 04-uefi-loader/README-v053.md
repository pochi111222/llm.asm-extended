# v0.5.3
v0.5.2aに上書きする差分。既存モデルディスクを再利用する。
16GiB identity map（2MiBページ）、64KiBスタックをLoaderDataとして予約し、ExitBootServices後にCR3/RSPを切り替える。診断カーネルは同じEFIイメージ内にリンクする。GDT/IDT、割り込み、SMP、推論は次期以降。4段ページングとUEFI identity mappingを前提とする。モデルのFNV1a64を再確認する。
