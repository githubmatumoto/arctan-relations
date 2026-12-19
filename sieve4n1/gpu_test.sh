#!/bin/bash
# gpu_test.sh -- sieve4n1lim_cuda (GPU 版) の一致検査と速度測定
# last updated : 2026年12月18日 (JST)
# 記入者 : [ClaudeCode加筆] (新規作成)
# SPDX-License-Identifier: GPL-2.0-or-later
#
# 使い方: ./gpu_test.sh [GPUの版 [CPUのスレッド数]]
#   GPUの版       既定 ./sieve4n1lim_cuda (動作確認だけなら ./sieve4n1lim_gpuemu も可)
#   CPUのスレッド数 sieve4n1lim の速度測定に使うスレッド数 (既定: 物理コア数)
#   環境変数 CPU_BIN  比べる CPU 版。既定は GPU 版の方式に合わせて自動で選ぶ [ClaudeCode加筆] (2026-12-14):
#                     引いていく実装 (GPU 版の既定) なら ./sieve4n1lim_sub、加算 (-DGPU_SUBTRACT=0) なら ./sieve4n1lim。
# 作業ディレクトリは mktemp -d で作り、最後に削除する。
# 1. 一致検査: いくつかの範囲で sieve4n1lim と出力 (既定、-f) を比べる。
# 2. 速度測定: 同じ範囲 (各 10^11 個) を sieve4n1lim と GPU 版で実行し、フルイの時間
#    (out000.txt の sieve=) を表示。SPEED=0 ./gpu_test.sh で省略。
#    sieve4n1lim は 4コアで1範囲 15秒程度かかる。

set -u
here=$(cd "$(dirname "$0")" && pwd)
GPU=${1:-$here/sieve4n1lim_cuda}
case $GPU in /*) ;; *) GPU=$(pwd)/$GPU ;; esac
CPUT=${2:-$(lscpu -p=core 2>/dev/null | grep -v '^#' | sort -u | wc -l)}
[ "$CPUT" -ge 1 ] 2>/dev/null || CPUT=4
[ -x "$GPU" ] || { echo "error: $GPU not found (run make cuda)"; exit 1; }
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
# 比べる CPU 版: GPU 版のログに "# subtract sieve" があれば引いていく実装 [ClaudeCode加筆]
# (2026-12-18) GPU 版がこの GPU 向けでない (CUDA_ARCH が違う) 場合は、作り直しの方法を表示して止める [ClaudeCode加筆]
mkdir "$W/d"
if ! (cd "$W/d" && "$GPU" 1 1000000000 1000100000 3733 > /dev/null 2> "$W/d/err.txt"); then
    cat "$W/d/err.txt"
    if grep -q 'no kernel image' "$W/d/err.txt"; then
        echo "error: $GPU was built for another GPU (CUDA_ARCH). Rebuild it for this GPU:"
        echo "       rm -f $GPU && make cuda      (CUDA_ARCH is chosen from the GPU automatically)"
    else
        echo "error: $GPU failed"
    fi
    exit 1
fi
if grep -q '^# subtract sieve' "$W/d/out000.txt"; then CPU=${CPU_BIN:-$here/sieve4n1lim_sub}; else CPU=${CPU_BIN:-$here/sieve4n1lim}; fi
case $CPU in /*) ;; *) CPU=$(pwd)/$CPU ;; esac
[ -x "$CPU" ] || { echo "error: $CPU not found (run make / make cuda)"; exit 1; }
echo "# GPU: $GPU  reference: $CPU"

run() {  # dir prog args...
    local d=$1; shift
    rm -rf "$d"; mkdir -p "$d"
    (cd "$d" && "$@") || { echo "error: $* failed"; cat "$d/out000.txt" 2>/dev/null; exit 1; }
}
sieve_time() { sed -n 's/^# time: .*sieve=\([0-9.]*\)s.*/\1/p' "$1/out000.txt"; }

echo "# 1. compare with $(basename "$CPU")"
fail=0
while read -r t n m opt; do
    [ -z "$t" ] && continue
    run "$W/c" "$CPU" $opt "$t" "$n" "$m" 3733
    run "$W/g" "$GPU" $opt "$t" "$n" "$m" 3733
    cat "$W"/c/out*.dat | LC_ALL=C sort > "$W/c.s"
    cat "$W"/g/out*.dat | LC_ALL=C sort > "$W/g.s"
    lines=$(wc -l < "$W/c.s")
    if cmp -s "$W/c.s" "$W/g.s"; then
        echo "OK    $opt $t $n $m  lines=$lines"
    else
        echo "DIFF  $opt $t $n $m  lines=$lines/$(wc -l < "$W/g.s")"; fail=1
        diff "$W/c.s" "$W/g.s" | head -5
    fi
    for f in "$W"/g/out*.dat; do sort -n -c "$f" || { echo "unsorted $f"; fail=1; }; done
    tail -1 "$W/g/out000.txt" | grep -q '^# exit status: normal end$' || { echo "no exit status line"; fail=1; }
done <<'EOF'
1 1000000000 1100000000
2 1000000007 1300000001
1 1000000000 1100000000 -f
1 1000000000000 1010000000000
2 1000000000000000 1000020000000000
1 18446744063709551615 18446744073709551615
2 18446744063709551615 18446744073709551615 -f
EOF
[ $fail = 0 ] && echo "# all OK" || echo "# MISMATCH (see above)"

[ "${SPEED:-1}" = 0 ] && exit $fail
echo "# 2. speed (sieve time from out000.txt)"
while read -r n m; do
    [ -z "$n" ] && continue
    run "$W/c" "$CPU" "$CPUT" "$n" "$m" 3733
    run "$W/g" "$GPU" 1 "$n" "$m" 3733
    tc=$(sieve_time "$W/c"); tg=$(sieve_time "$W/g")
    awk -v n="$n" -v m="$m" -v t="$CPUT" -v tc="$tc" -v tg="$tg" 'BEGIN {
        printf "n=%s m=%s  sieve4n1lim(%d threads) %.3fs  GPU %.3fs  ratio %.1fx\n", n, m, t, tc, tg, (tg > 0 ? tc / tg : 0) }'
done <<'EOF'
1e12 11e11
1e15 10001e11
1e18 10000001e11
EOF
grep '^# GPU\|^# unit\|^# speed' "$W/g/out000.txt"
exit $fail
