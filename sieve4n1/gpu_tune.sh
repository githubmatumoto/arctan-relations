#!/bin/bash
# gpu_tune.sh -- sieve4n1lim_cuda の調整用マクロを変えてコンパイルし、速度を比べる
# last updated : 2026年12月18日 (JST)
# 記入者 : [ClaudeCode加筆] (新規作成)
# SPDX-License-Identifier: GPL-2.0-or-later
#
# 使い方: ./gpu_tune.sh            (CUDA Toolkit と make 済みの sieve4n1lim_sub (SUB=0 では sieve4n1lim) が必要)
# 環境変数で変更できるもの (括弧内は既定値):
#   CUDA_ARCH (GPU 0 から自動)   NVCC (nvcc)
#                                   CUDA_ARCH を指定しなければ GPU 0 の compute capability から sm_XY を選ぶ
#                                   (A100 なら sm_80、RTX 30 系なら sm_86) [ClaudeCode加筆] (2026-12-18)
#   GSEG_LIST ("14 15 16")          GPU_GSEG_BITS: 区間 2^n
#   NT_LIST ("256 512 1024")        GPU_NT: 1ブロックのスレッド数
#   TASK1 (32)  PAT2_1 (3)  UNROLL1 (2)  段階1 で使う GPU_TASK_HITS, GPU_PAT2, GPU_SMALL_UNROLL
#   TASK_LIST ("32")                段階2 で試す GPU_TASK_HITS (小さい根の仕事の大きさ。0 は改良版2 の
#                                   方式で GPU_MID=512)
#   PAT2_LIST ("3")                 段階2 で試す GPU_PAT2 (第2のパターンの素数の個数)
#   UNROLL_LIST ("2")               段階2 で試す GPU_SMALL_UNROLL (小さい根の内側のループの展開)
#   HIBIT_LIST ("1")                段階2 で試す GPU_SCAN_HIBIT (閾値の判定の方式。1 = 最上位ビット)
#   FUSE1 (4)  FUSE_LIST ("0 2 4 8")  段階1 / 段階2 の閾値の判定と次のパターンのコピーの一体化:
#                                   0 = しない (GPU_FUSE_SCAN=0)、c > 0 = GPU_FUSE_SCAN=1 GPU_FUSE_CHUNK=c
#                                   (GPU_FUSE_SCAN=1 は GPU_SCAN_HIBIT=1 のときのみ。0 の組は省く)
#   WAVES_LIST ("4")                段階2 で試す GPU_WAVES
#   N (1e15)  M (10001e11)          速度を測る範囲 (既定は 10^11 個)
#   REPEAT (2)                      各設定の測定回数 (最小値を使う)
#   SUB (1)                         1 = 引いていく実装 (GPU 版の既定)、0 = 加算 (-DGPU_SUBTRACT=0 を付ける) [ClaudeCode加筆]
#                                   (引いていく実装は GPU_SCAN_HIBIT=1 が必要なので、HIBIT=0 の組は省く)
#
# 段階1: GPU_GSEG_BITS × GPU_NT × GPU_BLOCKS_PER_SM (共有メモリとスレッド数の上限から求めた最大値と
#        その1つ下) を GPU_TASK_HITS=TASK1, GPU_PAT2=PAT2_1 で測る。
# 段階2: 段階1 で最速の組で、GPU_TASK_HITS、GPU_PAT2、GPU_SMALL_UNROLL、GPU_SCAN_HIBIT、GPU_FUSE_SCAN/CHUNK、
#        GPU_WAVES を変えて測る。
# (2026-12-13 改良版2: 区間 2^16 と GPU_PAT2 を追加し、既定の試す値を前回の測定結果に合わせて変更) [ClaudeCode加筆]
# (2026-12-13 改良版3: GPU_MID の代わりに GPU_TASK_HITS を試す) [ClaudeCode加筆]
# (2026-12-13 改良版5: GPU_SMALL_UNROLL を追加。GPU_PAT2 (0 と 2 は3回の測定で毎回遅い) と GPU_TASK_HITS の
#  0, 8 (改良版3, 4 の測定で遅い) を既定の試す値から外した) [ClaudeCode加筆]
# (2026-12-13 改良版6: GPU_SCAN_HIBIT を追加。改良版5 の測定で最速でなかった GPU_TASK_HITS=16,64 と
#  GPU_SMALL_UNROLL=1 を既定の試す値から外した) [ClaudeCode加筆]
# (2026-12-13 改良版7: GPU_FUSE_SCAN / GPU_FUSE_CHUNK (FUSE_LIST) を追加。改良版6 の測定で最速でなかった
#  GPU_SMALL_UNROLL=4 と GPU_SCAN_HIBIT=0 を既定の試す値から外した) [ClaudeCode加筆]
# 各設定は 1e9..1.2e9 で sieve4n1lim_sub (SUB=0 では sieve4n1lim) と出力が一致することを確かめてから測る (不一致は NG と表示)。
# 結果は速い順の表と、最速の設定の make のコマンドを表示する。作業ディレクトリは最後に削除する。
# (2026-12-18: 段階1 の 1 SM のスレッド数・共有メモリ・ブロック数の上限を、sm_86 の固定値から GPU 0 の値に変更。
#  起動時に小さな CUDA のプログラムで cudaGetDeviceProperties を読む。A100 (sm_80) などでも正しく組を選ぶため) [ClaudeCode加筆]

set -u
here=$(cd "$(dirname "$0")" && pwd)
NVCC=${NVCC:-nvcc}
CUDA_ARCH=${CUDA_ARCH:-}        # 空なら GPU 0 から自動 (下記) [ClaudeCode加筆]
GSEG_LIST=${GSEG_LIST:-"14 15 16"}
NT_LIST=${NT_LIST:-"256 512 1024"}
TASK1=${TASK1:-32}
PAT2_1=${PAT2_1:-3}
TASK_LIST=${TASK_LIST:-"32"}
PAT2_LIST=${PAT2_LIST:-"3"}
UNROLL1=${UNROLL1:-2}
UNROLL_LIST=${UNROLL_LIST:-"2"}
HIBIT1=${HIBIT1:-1}
HIBIT_LIST=${HIBIT_LIST:-"1"}
FUSE1=${FUSE1:-4}
FUSE_LIST=${FUSE_LIST:-"0 2 4 8"}
WAVES_LIST=${WAVES_LIST:-"4"}
N=${N:-1e15}
M=${M:-10001e11}
REPEAT=${REPEAT:-2}
SUB=${SUB:-1}                  # [ClaudeCode加筆] (2026-12-14)
if [ "$SUB" = 1 ]; then REF=$here/sieve4n1lim_sub; SUBOPT=""; else REF=$here/sieve4n1lim; SUBOPT="-DGPU_SUBTRACT=0 "; fi
SMALL_BYTES=$((2 * 576 * 2))   # 小さい根の位置 (uint16 × 2組 × GPU_MAX_SMALL)

command -v "$NVCC" > /dev/null || { echo "error: $NVCC not found"; exit 1; }
[ -x "$REF" ] || { echo "error: $REF not found (run make / make cuda)"; exit 1; }
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

# GPU 0 の上限を読む (cudaGetDeviceProperties) [ClaudeCode加筆] (2026-12-18)
#   MAX_THREADS_SM  1 SM のスレッド数の上限 (sm_86: 1536、sm_80: 2048)
#   SMEM_SM         1 SM の共有メモリの上限 (sm_86: 100KB、sm_80: 164KB)
#   SMEM_RESERVED   1ブロックあたりにシステムが予約する共有メモリ (sm_8x: 1KB)
#   MAX_BLOCKS_SM   1 SM のブロック数の上限 (sm_8x: 16〜32)
cat > "$W/query.cu" <<'EOQ'
#include <cstdio>
#include <cuda_runtime.h>
int main(void)
{
    cudaDeviceProp p;
    if (cudaGetDeviceProperties(&p, 0) != cudaSuccess)
        return 1;
    printf("%d %d %zu %zu %d %d %d %s\n", p.major, p.minor, p.sharedMemPerMultiprocessor,
           p.reservedSharedMemPerBlock, p.maxThreadsPerMultiProcessor, p.maxBlocksPerMultiProcessor,
           p.multiProcessorCount, p.name);
    return 0;
}
EOQ
if "$NVCC" -arch=native -o "$W/query" "$W/query.cu" 2> "$W/query.log" && "$W/query" > "$W/query.txt"; then
    read -r CC_MAJOR CC_MINOR SMEM_SM SMEM_RESERVED MAX_THREADS_SM MAX_BLOCKS_SM NSM GPU_NAME < "$W/query.txt"
    [ -z "$CUDA_ARCH" ] && CUDA_ARCH="sm_${CC_MAJOR}${CC_MINOR}"
    echo "# GPU 0: $GPU_NAME  compute capability=$CC_MAJOR.$CC_MINOR  SMs=$NSM  threads/SM<=$MAX_THREADS_SM  shared memory/SM=$SMEM_SM bytes (reserved/block $SMEM_RESERVED)  blocks/SM<=$MAX_BLOCKS_SM  CUDA_ARCH=$CUDA_ARCH"
else
    # 読めない場合は従来の sm_86 の値 [ClaudeCode加筆]
    echo "warning: could not read the GPU properties; using the sm_86 limits"; head -3 "$W/query.log"
    MAX_THREADS_SM=1536; SMEM_SM=$((100 * 1024)); SMEM_RESERVED=1024; MAX_BLOCKS_SM=16
    [ -z "$CUDA_ARCH" ] && CUDA_ARCH=sm_86
fi

# 一致検査の基準
mkdir "$W/ref" && (cd "$W/ref" && "$REF" 2 1000000000 1200000000 3733) || exit 1
cat "$W"/ref/out*.dat | LC_ALL=C sort > "$W/ref.s"

RESULTS="$W/results.txt"
: > "$RESULTS"

# 1つの設定を測る: tune 文字列 (-D...)
measure() {
    local tune="$SUBOPT$1" tag bin t best=""
    tag=$(echo "$tune" | tr -d ' =' | tr -c 'A-Za-z0-9_\n' '_')
    bin="$W/bin_$tag"
    gcc -O2 -w $tune -c -o "$W/host.o" "$here/sieve4n1lim_cuda.c" &&
    "$NVCC" -O3 -arch="$CUDA_ARCH" $tune -c -o "$W/gpu.o" "$here/sieve4n1lim_gpu.cu" 2> "$W/nvcc.log" &&
    "$NVCC" -arch="$CUDA_ARCH" -o "$bin" "$W/host.o" "$W/gpu.o" -lm -lpthread || {
        echo "BUILD-ERROR  $tune"; head -3 "$W/nvcc.log"; return; }
    rm -rf "$W/c" && mkdir "$W/c"
    if ! (cd "$W/c" && "$bin" 1 1000000000 1200000000 3733) ||
       ! cat "$W"/c/out*.dat | LC_ALL=C sort | cmp -s - "$W/ref.s"; then
        echo "NG (mismatch or error)  $tune"; return
    fi
    for ((r = 0; r < REPEAT; r++)); do
        rm -rf "$W/c" && mkdir "$W/c"
        (cd "$W/c" && "$bin" 1 "$N" "$M" 3733) || { echo "RUN-ERROR  $tune"; return; }
        t=$(sed -n 's/^# time: .*sieve=\([0-9.]*\)s.*/\1/p' "$W/c/out000.txt")
        if [ -z "$best" ] || awk -v a="$t" -v b="$best" 'BEGIN{exit !(a < b)}'; then best=$t; fi
    done
    local k
    k=$(sed -n 's/^# kernel: active blocks\/SM=\([0-9]*\)  registers\/thread=\([0-9]*\)  local memory=\([0-9]*\).*/blocks\/SM=\1 regs=\2 local=\3/p' "$W/c/out000.txt")
    printf "%8.3fs  %-90s %s\n" "$best" "$tune" "$k" | tee -a "$RESULTS"
}

# FUSE の値 → マクロ (0 = 一体化しない、c = 一体化して GPU_FUSE_CHUNK=c) [ClaudeCode加筆]
fuse_opt() {
    if [ "$1" = 0 ]; then echo "-DGPU_FUSE_SCAN=0"; else echo "-DGPU_FUSE_SCAN=1 -DGPU_FUSE_CHUNK=$1"; fi
}

echo "# stage 1: GPU_GSEG_BITS x GPU_NT x GPU_BLOCKS_PER_SM (GPU_TASK_HITS=$TASK1 GPU_PAT2=$PAT2_1 GPU_SMALL_UNROLL=$UNROLL1 GPU_SCAN_HIBIT=$HIBIT1 fuse=$FUSE1)  range $N .. $M"
for g in $GSEG_LIST; do
    for nt in $NT_LIST; do
        smem=$(( (1 << g) + SMALL_BYTES + SMEM_RESERVED ))   # 予約分は GPU から [ClaudeCode加筆]
        bmax=$(( SMEM_SM / smem ))
        tmax=$(( MAX_THREADS_SM / nt ))
        [ $tmax -lt $bmax ] && bmax=$tmax
        [ $bmax -gt $MAX_BLOCKS_SM ] && bmax=$MAX_BLOCKS_SM
        [ $bmax -lt 1 ] && continue
        for b in $bmax $((bmax - 1)); do
            [ $b -lt 1 ] && continue
            measure "-DGPU_GSEG_BITS=$g -DGPU_NT=$nt -DGPU_BLOCKS_PER_SM=$b -DGPU_TASK_HITS=$TASK1 -DGPU_PAT2=$PAT2_1 -DGPU_SMALL_UNROLL=$UNROLL1 -DGPU_SCAN_HIBIT=$HIBIT1 $(fuse_opt "$FUSE1")"
        done
    done
done
best1=$(sort -n "$RESULTS" | head -1 | awk '{ for (i = 2; i <= NF; i++) if ($i ~ /^-D/) printf "%s ", $i }' |
        sed 's/-DGPU_TASK_HITS=[0-9]* //; s/-DGPU_PAT2=[0-9]* //; s/-DGPU_SMALL_UNROLL=[0-9]* //; s/-DGPU_SCAN_HIBIT=[0-9]* //; s/-DGPU_FUSE_SCAN=[0-9]* //; s/-DGPU_FUSE_CHUNK=[0-9]* //')
[ -z "$best1" ] && { echo "no successful build"; exit 1; }

echo "# stage 2: GPU_TASK_HITS x GPU_PAT2 x GPU_SMALL_UNROLL x GPU_SCAN_HIBIT x FUSE x GPU_WAVES with: $best1"
for w in $WAVES_LIST; do
    for th in $TASK_LIST; do
        for p2 in $PAT2_LIST; do
            for un in $UNROLL_LIST; do
                for hb in $HIBIT_LIST; do
                    for fu in $FUSE_LIST; do
                        [ "$hb" = 0 ] && [ "$fu" != 0 ] && continue                 # 一体化は HIBIT=1 のみ
                        [ "$hb" = 0 ] && [ "$SUB" = 1 ] && continue                 # 引いていく実装は HIBIT=1 のみ
                        [ "$w" = 4 ] && [ "$th" = "$TASK1" ] && [ "$p2" = "$PAT2_1" ] && [ "$un" = "$UNROLL1" ] &&
                            [ "$hb" = "$HIBIT1" ] && [ "$fu" = "$FUSE1" ] && continue   # 段階1 で測定済み
                        measure "${best1}-DGPU_TASK_HITS=$th -DGPU_PAT2=$p2 -DGPU_SMALL_UNROLL=$un -DGPU_SCAN_HIBIT=$hb $(fuse_opt "$fu") -DGPU_WAVES=$w"
                    done
                done
            done
        done
    done
done

echo "# results (fastest first)"
sort -n "$RESULTS"
best=$(sort -n "$RESULTS" | head -1 | awk '{ for (i = 2; i <= NF; i++) if ($i ~ /^-D/) printf "%s ", $i }')
echo "# fastest: make cuda CUDA_ARCH=$CUDA_ARCH GPU_TUNE=\"${best% }\""   # CUDA_ARCH を追加 [ClaudeCode加筆] (2026-12-18)
