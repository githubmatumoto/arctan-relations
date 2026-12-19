#!/bin/bash
# gpu_profile.sh -- sieve4n1lim_cuda のカーネルを Nsight Compute (ncu) で測定し、結果を文字で保存する
# last updated : 2026年12月18日 (JST)
# 記入者 : [ClaudeCode加筆] (新規作成)
# SPDX-License-Identifier: GPL-2.0-or-later
#
# 使い方: ./gpu_profile.sh [出力名]          (既定の出力名 ncu-report)
#   出力名.txt      ncu の詳細 (各セクションの表。これを送ってください)
#   出力名-cuda.csv, 出力名-sass.csv  ソースの行 / SASS の命令ごとの数値の全体 (2026-12-13 追加 [ClaudeCode加筆])
#   出力名.ncu-rep  ncu の結果ファイル (Nsight Compute の GUI で開ける)。新しい ncu では圧縮形式の
#                   出力名.ncu-repz になる (2026-12-13 修正 [ClaudeCode加筆])
# 環境変数:
#   GPU_TUNE ("")  調整用マクロ (2026-12-13 改良版4 で既定の GPU_BLOCKS_PER_SM が 1 になったため空 [ClaudeCode加筆])
#   CUDA_ARCH (GPU 0 から自動)   NVCC (nvcc)   NCU (ncu)
#     CUDA_ARCH を指定しなければ、CUDA から見た GPU 0 の compute capability から sm_XY を選ぶ
#     (A100 なら sm_80、RTX 30 系なら sm_86。読めない場合は sm_86) [ClaudeCode加筆] (2026-12-18)
#   N (1e15)  M (1000002e9 = 1e15+2e9)   範囲 (カーネル2回分の 2×10^9 個。測定は最初の1回のみ)
#
# 注意:
#   - GPU の性能カウンタを読むため、管理者権限が必要な場合がある。
#     "ERR_NVGPUCTRPERM" と表示されたら sudo で実行するか、ドライバの設定
#     (options nvidia NVreg_RestrictProfilingToAdminUsers=0) を変更する。
#   - --set full は各カウンタのためにカーネルを数十回再実行するので、1分程度かかる。

set -u
here=$(cd "$(dirname "$0")" && pwd)
OUTNAME=${1:-ncu-report}
case $OUTNAME in /*) ;; *) OUTNAME=$(pwd)/$OUTNAME ;; esac
NVCC=${NVCC:-nvcc}
NCU=${NCU:-ncu}
CUDA_ARCH=${CUDA_ARCH:-}        # 空なら GPU 0 から自動 (下記) [ClaudeCode加筆]
GPU_TUNE=${GPU_TUNE-}
N=${N:-1e15}
M=${M:-1000002e9}

for c in "$NVCC" "$NCU"; do
    command -v "$c" > /dev/null || { echo "error: $c not found (CUDA Toolkit / Nsight Compute)"; exit 1; }
done
for f in "$OUTNAME.txt" "$OUTNAME.ncu-rep" "$OUTNAME.ncu-repz" "$OUTNAME-cuda.csv" "$OUTNAME-sass.csv"; do
    [ -e "$f" ] && { echo "error: $f exists (remove it or give another name)"; exit 1; }
done
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

# CUDA_ARCH の自動選択: GPU 0 (CUDA の番号) の compute capability (gpu_tune.sh と同じ方法) [ClaudeCode加筆] (2026-12-18)
if [ -z "$CUDA_ARCH" ]; then
    cat > "$W/query.cu" <<'EOQ'
#include <cstdio>
#include <cuda_runtime.h>
int main(void)
{
    cudaDeviceProp p;
    if (cudaGetDeviceProperties(&p, 0) != cudaSuccess)
        return 1;
    printf("%d%d %s\n", p.major, p.minor, p.name);
    return 0;
}
EOQ
    if "$NVCC" -arch=native -o "$W/query" "$W/query.cu" 2> "$W/query.log" && "$W/query" > "$W/query.txt"; then
        read -r CC GPU_NAME < "$W/query.txt"
        CUDA_ARCH="sm_$CC"
        echo "# GPU 0: $GPU_NAME  CUDA_ARCH=$CUDA_ARCH (auto)"
    else
        echo "warning: could not read the GPU compute capability; using sm_86"; head -3 "$W/query.log"
        CUDA_ARCH=sm_86
    fi
fi

echo "# build: GPU_TUNE=\"$GPU_TUNE\" CUDA_ARCH=$CUDA_ARCH"
gcc -O2 -Wall -Wextra $GPU_TUNE -c -o "$W/host.o" "$here/sieve4n1lim_cuda.c" &&
"$NVCC" -O3 -arch="$CUDA_ARCH" -lineinfo $GPU_TUNE -c -o "$W/gpu.o" "$here/sieve4n1lim_gpu.cu" &&
"$NVCC" -arch="$CUDA_ARCH" -o "$W/sieve4n1lim_cuda" "$W/host.o" "$W/gpu.o" -lm -lpthread || exit 1

echo "# profile: $NCU --set full (first kernel launch only)"
mkdir "$W/run"
# --import-source (ソースを結果に含める) が無い古い ncu では、それを外して再実行する
(cd "$W/run" && "$NCU" --set full --import-source yes -k sieve_kernel -c 1 -o "$W/prof" \
    "$W/sieve4n1lim_cuda" 1 "$N" "$M" 3733) ||
(echo "# retry without --import-source"; rm -rf "$W/run" "$W"/prof.ncu-rep*; mkdir "$W/run" && cd "$W/run" &&
 "$NCU" --set full -k sieve_kernel -c 1 -o "$W/prof" "$W/sieve4n1lim_cuda" 1 "$N" "$M" 3733) ||
{ echo "error: ncu failed"; exit 1; }
# 結果ファイル: 古い ncu は prof.ncu-rep、新しい ncu は圧縮形式の prof.ncu-repz [ClaudeCode加筆]
REP=""
for f in "$W/prof.ncu-rep" "$W/prof.ncu-repz"; do
    [ -f "$f" ] && { REP=$f; break; }
done
[ -n "$REP" ] || { echo "error: ncu report not found:"; ls "$W"; exit 1; }
cp "$REP" "$OUTNAME.${REP##*.}" || exit 1

# ソースの行ごとの表 (CSV) を作る [ClaudeCode加筆] (2026-12-13)
for v in cuda sass; do
    "$NCU" --import "$REP" --page source --csv --print-source "$v" > "$W/src_$v.csv" 2> "$W/src_$v.err" ||
        echo "# warning: ncu --page source --print-source $v failed: $(head -1 "$W/src_$v.err")"
done
# CSV から warp の待ちの標本 (Warp Stall Sampling (All Samples)) の多い順に 60 行を表示する [ClaudeCode加筆]
# 1行目以外に表の見出し ("File Name" など) が入る場合にも対応する。python3 が無ければ先頭を表示する。
top_lines() {
    if command -v python3 > /dev/null; then
        python3 - "$1" <<'PYEOF'
import csv, sys
rows = list(csv.reader(open(sys.argv[1], encoding="utf-8", errors="replace")))
hdr, data, fname = None, [], ""
for r in rows:
    if len(r) >= 2 and r[0] == "File Name":
        fname = r[1]
        continue
    if any("Source" == c or "Address" == c for c in r) and hdr is None or (hdr is not None and r == hdr):
        hdr = r
        continue
    if hdr is not None and len(r) == len(hdr):
        data.append((fname, r))
if hdr is None:
    print("(no table)"); sys.exit(0)
key = None
for i, c in enumerate(hdr):
    if c.startswith("Warp Stall Sampling (All"):
        key = i; break
if key is None:
    print("(no 'Warp Stall Sampling' column) columns: " + ", ".join(hdr)); sys.exit(0)
def num(x):
    try: return float(x.replace(",", ""))
    except ValueError: return 0.0
tot = sum(num(r[key]) for _, r in data) or 1.0
want = [i for i, c in enumerate(hdr) if c in ("#", "Line No", "Address", "Source") or
        c.startswith("Warp Stall Sampling") or c.startswith("Instructions Executed") or
        c.startswith("L1 Wavefronts Shared Excessive") or c.startswith("Divergent Branches") or
        c.startswith("stall_")]
print("file\t%\t" + "\t".join(hdr[i] for i in want))
for f, r in sorted(data, key=lambda fr: -num(fr[1][key]))[:60]:
    if num(r[key]) == 0: break
    print("%s\t%.1f\t%s" % (f.rsplit("/", 1)[-1], 100 * num(r[key]) / tot, "\t".join(r[i].strip() for i in want)))
PYEOF
    else
        head -100 "$1"
    fi
}
for v in cuda sass; do
    [ -s "$W/src_$v.csv" ] && cp "$W/src_$v.csv" "$OUTNAME-$v.csv"
done

{
    echo "# gpu_profile.sh  GPU_TUNE=\"$GPU_TUNE\"  range $N .. $M"
    grep '^# GPU \|^# tune\|^# kernel\|^# speed' "$W/run/out000.txt"
    echo
    # 各セクションの詳細 (表を含む)。古い ncu で --print-details が無い場合は省略して出力する
    "$NCU" --import "$REP" --page details --print-details all 2> /dev/null ||
        "$NCU" --import "$REP" --page details
    echo
    # ソースの行ごとの集計 (2026-12-13 修正 [ClaudeCode加筆]): 以前は .cu の先頭 200 行 (ソースの文字のみ) しか
    # 出ず、カーネル本体 (sieve4n1lim_kernel.h) の数値が得られなかったため、CUDA の行と SASS の命令の
    # 全体を別のファイルに保存し、ここには warp の待ちの標本の多い順の上位を表示する。
    echo "# source: lines with the most warp stall samples (full tables: $(basename "$OUTNAME")-cuda.csv, -sass.csv)"
    for v in cuda sass; do
        echo
        echo "## $v (top 60)"
        top_lines "$W/src_$v.csv"
    done
} > "$OUTNAME.txt"
echo "# saved: $OUTNAME.txt  $OUTNAME.${REP##*.}  $OUTNAME-cuda.csv  $OUTNAME-sass.csv"
