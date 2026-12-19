#!/bin/bash
# gpu_sub_bench.sh -- GPU 版の加算 (sieve4n1lim_cuda_add) と引いていく実装 (sieve4n1lim_cuda、既定) の速度比較
# last updated : 2026年12月18日 (JST)
# 記入者 : [ClaudeCode加筆] (新規作成)
# SPDX-License-Identifier: GPL-2.0-or-later
#
# 使い方: make cuda cuda-add && ./gpu_sub_bench.sh [繰り返し回数 (既定 3)]
# (2026-12-14: GPU 版の既定を引いていく実装にしたため、比べる2つのプログラム名を変更) [ClaudeCode加筆]
# 10^17 以上の範囲 (各 10^11 個) で、加算と引く版を交互に実行し、フルイの時間 (out000.txt の sieve=) と
# 候補の数を表示する。作業ディレクトリは mktemp -d で作り、最後に削除する。
# CUDA_ARCH は make (cuda / cuda-add) がこのマシンの GPU に合わせて選ぶ。2つのプログラムのどちらかが別の GPU 向け
# (no kernel image) の場合は、作り直しの方法を表示して止める (2026-12-18) [ClaudeCode加筆]

set -u
here=$(cd "$(dirname "$0")" && pwd)
ADD=$here/sieve4n1lim_cuda_add
SUB=$here/sieve4n1lim_cuda
REP=${1:-3}
for b in "$ADD" "$SUB"; do
    [ -x "$b" ] || { echo "error: $b not found (run make cuda cuda-add)"; exit 1; }
done
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

run() {  # dir prog args...
    local d=$1; shift
    rm -rf "$d"; mkdir -p "$d"
    (cd "$d" && "$@") || { echo "error: $* failed"; cat "$d/out000.txt" 2>/dev/null; exit 1; }
}
sieve_time() { sed -n 's/^# time: .*sieve=\([0-9.]*\)s.*/\1/p' "$1/out000.txt"; }
ncand() { cat "$1"/out*.dat | wc -l; }

# 2つのプログラムがこの GPU で動くかの確認 (CUDA_ARCH の不一致の検出) [ClaudeCode加筆] (2026-12-18)
for b in "$SUB" "$ADD"; do
    rm -rf "$W/k"; mkdir "$W/k"
    if ! (cd "$W/k" && "$b" 1 1000000000 1000100000 3733 > /dev/null 2> "$W/k/err.txt"); then
        cat "$W/k/err.txt"
        if grep -q 'no kernel image' "$W/k/err.txt"; then
            echo "error: $b was built for another GPU (CUDA_ARCH). Rebuild it for this GPU:"
            echo "       rm -f $ADD $SUB && make cuda cuda-add      (CUDA_ARCH is chosen from the GPU automatically)"
        else
            echo "error: $b failed"
        fi
        exit 1
    fi
done

run "$W/w" "$SUB" 1 1e17 100000001e9 3733 >/dev/null   # 慣らし (GPU の初期化を測定から除く。結果は使わない)

echo "# GPU add vs subtract (10^11 values each, $REP runs)"
while read -r n m; do
    [ -z "$n" ] && continue
    ta=""; ts=""
    for r in $(seq "$REP"); do
        run "$W/a" "$ADD" 1 "$n" "$m" 3733
        run "$W/s" "$SUB" 1 "$n" "$m" 3733
        ta="$ta $(sieve_time "$W/a")"; ts="$ts $(sieve_time "$W/s")"
    done
    echo "n=$n m=$m  add:$ta  sub:$ts  candidates add=$(ncand "$W/a") sub=$(ncand "$W/s")"
done <<'EOS'
1e17 1000001e11
1e18 10000001e11
1e19 100000001e11
18446743973709551615 18446744073709551615
EOS
grep '^# GPU\|^# kernel\|^# tune\|^# subtract' "$W/s/out000.txt"
