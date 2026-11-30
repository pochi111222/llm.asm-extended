
import json
import struct
from pathlib import Path

# 対象モデルのディレクトリ
model_dir = Path("models/qwen3-1.7b-bf16")

# 分割モデルと出力ファイル
sources = sorted(model_dir.glob("model-*-of-*.safetensors"))
output = model_dir / "model.safetensors"
temp = model_dir / "model.safetensors.tmp"

# コピー単位：16MiB
CHUNK_SIZE = 16 * 1024 * 1024

if not sources:
    raise RuntimeError("分割モデルが見つかりません")

merged_header = {}
source_info = []
total_size = 0

# 各ファイルのヘッダーを読み込み、
# 統合後のデータ位置を再計算する
for path in sources:
    with path.open("rb") as f:
        header_size = struct.unpack("<Q", f.read(8))[0]
        header = json.loads(f.read(header_size))
        data_start = 8 + header_size
        data_size = path.stat().st_size - data_start

        print(f"ヘッダー解析: {path.name}")

        for name, info in header.items():
            if name == "__metadata__":
                continue

            if name in merged_header:
                raise RuntimeError(f"テンソル名重複: {name}")

            start, end = info["data_offsets"]

            merged_header[name] = {
                "dtype": info["dtype"],
                "shape": info["shape"],
                "data_offsets": [
                    start + total_size,
                    end + total_size
                ]
            }

        source_info.append((path, data_start, data_size))
        total_size += data_size

# 統合ヘッダーを生成（8バイト境界に調整）
header_bytes = json.dumps(
    merged_header,
    separators=(",", ":")
).encode("utf-8")

header_bytes += b" " * ((-len(header_bytes)) % 8)

# モデルデータを順次コピー
copied = 0

with temp.open("wb") as dst:
    dst.write(struct.pack("<Q", len(header_bytes)))
    dst.write(header_bytes)

    for path, data_start, data_size in source_info:
        print(f"\n統合中: {path.name}")

        with path.open("rb") as src:
            src.seek(data_start)
            remaining = data_size

            while remaining > 0:
                chunk = src.read(min(CHUNK_SIZE, remaining))

                if not chunk:
                    raise IOError("予期しないファイル終端")

                dst.write(chunk)
                copied += len(chunk)
                remaining -= len(chunk)

                print(
                    f"\r進捗: {copied / total_size * 100:.1f}%",
                    end="",
                    flush=True
                )

# 正常終了後に正式なファイル名へ変更
temp.replace(output)

print("\n\n統合完了")
print(f"出力: {output}")
print(f"テンソル数: {len(merged_header)}")
print(f"容量: {output.stat().st_size / 1024**3:.2f} GiB")

