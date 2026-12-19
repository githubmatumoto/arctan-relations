#!/bin/bash
#
# bench.sh -- sieve4n1 (および -L で sieve4n1lim) の方式・小型の配列の大きさ・初期値パターン・スレッド数のベンチマーク
#
# last updated : 2026年12月12日 (JST)
# 記入者 : [ClaudeCode加筆] (新規作成)
#
# Copyright (C) 2026  松元隆二 (MATSUMOTO Ryuji)
#                     <matsumoto.ryuji959(AT)mail.kyutech.jp>
# SPDX-License-Identifier: GPL-2.0-or-later
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
#
# 概要 [ClaudeCode加筆]
#   最適な方式 (-t1: Segmented sieve, -t2: バケツ方式)、小型の配列の大きさ
#   (-t1 は SEG_SIZE、-t2 は SEG2_BITS)、初期値パターン (小型の配列を初期化する素数)、
#   スレッド数は CPU とフルイの範囲 (s, e)、max_prime に依存するため、
#   指定された条件で実測して推奨値を表示する。
#   段階1: 1スレッドで (方式, 配列の大きさ) x 代表的なパターン の全組合せを測定。
#   段階2: 段階1の上位 TOP 個の組合せについて、スレッド数を変えて測定
#          (スレッドを増やすとキャッシュの取り合いで最適な組合せが変わるため)。
#   段階3: 段階2で選んだ方式・配列の大きさ・スレッド数で、初期値パターンの全組合せ
#          (PATTERN_PRIMES=0..5 x PATTERN_POW5=1..3) を測定。
#   -m basic で段階1〜2のみ、-m pattern で段階3のみ (方式・配列の大きさ・スレッド数を指定) を行う。
#   全ての測定で同じ範囲 n..m-1 を処理し、「1秒あたりに処理した x の個数」で比較する。
#   各測定は REPEAT 回行い最小時間を採用する。作業ディレクトリは mktemp -d で作り、終了時に削除する。
#
#   組合せは内部で "方式:配列の大きさ:パターン" (例 1:65536:4_2, 2:15:4_2) で表す。
#   -L で max_prime=3733 限定版 sieve4n1lim (-DLIMITED_SEARCH、uint8 の配列) を測定する。[ClaudeCode加筆]

set -u

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
SRC="$SCRIPT_DIR/sieve4n1.c"

# ---- 既定値 [ClaudeCode加筆] ----
MODE=all                   # all: 段階1〜3, basic: 段階1〜2, pattern: 段階3のみ
REPEAT=2                   # 各測定の繰り返し回数 (最小値を採用)
TOP=3                      # 段階2に進める組合せの数
METHODS="1 2"              # 測定する方式 (-t1, -t2)
SEGS="65536 131072 262144" # -t1 の SEG_SIZE
BITS="14 15 16"            # -t2 の SEG2_BITS (区間 = 2^SEG2_BITS)
PATS="3_1 3_3 4_1 4_2"     # 段階1のパターン (PATTERN_PRIMES_PATTERN_POW5)
THREADS=""                 # 空なら自動 (1, 2, 4, ..., 物理コア数, 論理コア数)
MAXMB=64                   # 段階3で測定するパターンの大きさの上限 (MB)
SLOT_BYTES=2               # 小型の配列の要素の大きさ (uint16。-L では uint8 の 1)
LIM=0                      # 1: sieve4n1lim を測定 (-L) [ClaudeCode加筆]
PROG=sieve4n1              # 測定するプログラム名 [ClaudeCode加筆]
EXTRA=""                   # 追加のコンパイルオプション (-L では -DLIMITED_SEARCH) [ClaudeCode加筆]
DEF_SEG=65536              # sieve4n1.c の SEG_SIZE の既定値
PRIMES=(5 13 17 29 37)     # パターンに順に追加する素数

is_ja() {
    local v
    for v in "${LC_ALL:-}" "${LC_MESSAGES:-}" "${LANG:-}"; do
        if [ -n "$v" ]; then
            case "$v" in ja*) return 0 ;; *) return 1 ;; esac
        fi
    done
    return 1
}

usage() {
    if is_ja; then
        cat <<EOT
使い方: $0 [-L] [-m モード] [-r 回数] [-t 方式] [-j スレッド数] [-g SEG_SIZE] [-b SEG2_BITS]
          [-p パターン] [-M MB] n m max_prime

sieve4n1 の方式 (-t1/-t2)、小型の配列の大きさ、初期値パターン (小型の配列を初期化する素数)、
スレッド数を、フルイの範囲 n..m-1 と max_prime を指定してこの CPU で測定し、推奨値を表示します。
全ての測定で n..m-1 を処理します (1スレッドでも)。1スレッドで数秒程度の範囲を推奨します。
  例: $0 1000000000000000 1000001000000000 65536    (1e15 から 1e9 個。全体で約5分)
      $0 -L 1e15 1000001000000000 3733             (sieve4n1lim を測定)

引数:
  n           フルイを開始する値 (10^9 以上。1e15 のような指数形式も可)
  m           フルイを終了する値。m は含まない (2^64-1 以下, n < m。指数形式も可)
  max_prime   使用する最大の素数 (101 以上 65536 以下。-L では 3733 のみ)

モード (-m):
  all         段階1〜3 を行う (既定)
  basic       段階1〜2 のみ (方式・配列の大きさ・スレッド数を決める)
  pattern     段階3 のみ (初期値パターンを決める)。-t, -j と、-t1 なら -g、-t2 なら -b に
              値を1つずつ指定する (省略時は -t1、スレッド数=物理コア数、SEG_SIZE=65536、SEG2_BITS=15)
段階:
  段階1  1スレッドで (方式, 配列の大きさ) x 代表的なパターン (-p) の全組合せ
  段階2  段階1の上位3つ x スレッド数
  段階3  段階2で選んだ方式・配列の大きさ・スレッド数で、パターンの全組合せ
         (2 に 5,13,17,29,37 を順に追加 x 5 を 5^1〜5^3 まで)

オプション:
  -L          max_prime=3733 限定版 sieve4n1lim (uint8 の配列) を測定する
  -r 回数     各測定の繰り返し回数。最小時間を採用 (既定 $REPEAT)
  -t 一覧     測定する方式 (既定 "$METHODS")。1: Segmented sieve, 2: バケツ方式
  -j 一覧     測定するスレッド数 (例: "1 2 4 8")。既定は 1,2,4,...,物理コア数,論理コア数
  -g 一覧     -t1 の SEG_SIZE (既定 "$SEGS")。65536 未満は大幅に遅くなる
  -b 一覧     -t2 の SEG2_BITS (区間 = 2^SEG2_BITS, 10〜18。既定 "$BITS")
  -p 一覧     段階1のパターン PATTERN_PRIMES_PATTERN_POW5 (既定 "$PATS")
  -M MB       段階3でこれより大きいパターンは測定しない (既定 $MAXMB)
  -h          このヘルプを表示
EOT
    else
        cat <<EOT
Usage: $0 [-L] [-m mode] [-r repeat] [-t methods] [-j threads] [-g SEG_SIZE] [-b SEG2_BITS]
          [-p patterns] [-M MB] n m max_prime

Measures the method (-t1/-t2), the segment size, the initial pattern (the primes
that initialize the segment array) and the number of threads of sieve4n1 on this
CPU for the given range n..m-1 and max_prime, and prints the recommended values.
Every run processes n..m-1 (even with one thread); a range that takes a few
seconds with one thread is recommended.
  e.g. $0 1000000000000000 1000001000000000 65536   (1e9 values from 1e15; about 5 min)
       $0 -L 1e15 1000001000000000 3733            (measure sieve4n1lim)

Arguments:
  n           first value of x (>= 10^9; a form like 1e15 is also accepted)
  m           end of the range, excluded (<= 2^64-1, n < m; exponential form accepted)
  max_prime   largest prime used by the sieve (101 .. 65536; 3733 only with -L)

Modes (-m):
  all         stages 1-3 (default)
  basic       stages 1-2 only (decide the method, segment size and threads)
  pattern     stage 3 only (decide the pattern); give one value each to -t, -j and
              -g (for -t1) or -b (for -t2)
              (default: -t1, threads = physical cores, SEG_SIZE = 65536, SEG2_BITS = 15)
Stages:
  1  single thread, every (method, segment size) x typical patterns (-p)
  2  top 3 of stage 1 x thread counts
  3  every pattern with the method, segment size and threads chosen in stage 2
     (add 5,13,17,29,37 to 2 in this order x put 5 up to 5^1..5^3)

Options:
  -L          measure sieve4n1lim, the version limited to max_prime = 3733 (uint8 array)
  -r repeat   repetitions of each run; the minimum time is used (default $REPEAT)
  -t list     methods (default "$METHODS"). 1: segmented sieve, 2: bucket sieve
  -j list     thread counts (e.g. "1 2 4 8").
              default: 1,2,4,..., physical cores, logical cores
  -g list     SEG_SIZE values for -t1 (default "$SEGS"); below 65536 is much slower
  -b list     SEG2_BITS values for -t2 (segment = 2^SEG2_BITS, 10..18; default "$BITS")
  -p list     patterns of stage 1, PATTERN_PRIMES_PATTERN_POW5 (default "$PATS")
  -M MB       skip patterns larger than this in stage 3 (default $MAXMB)
  -h          show this help
EOT
    fi
}

die() {   # $1: 日本語, $2: English
    if is_ja; then echo "$(basename "$0"): エラー: $1" >&2; else echo "$(basename "$0"): error: $2" >&2; fi
    exit 1
}

METHODS_SET=0; SEGS_SET=0; BITS_SET=0
while getopts "Lm:r:t:j:g:b:p:M:h" opt; do
    case $opt in
        L) LIM=1 ;;
        m) MODE=$OPTARG ;;
        r) REPEAT=$OPTARG ;;
        t) METHODS=$OPTARG; METHODS_SET=1 ;;
        j) THREADS=$OPTARG ;;
        g) SEGS=$OPTARG; SEGS_SET=1 ;;
        b) BITS=$OPTARG; BITS_SET=1 ;;
        p) PATS=$OPTARG ;;
        M) MAXMB=$OPTARG ;;
        h) usage; exit 0 ;;
        *) usage >&2; exit 1 ;;
    esac
done
shift $((OPTIND - 1))
[ $# -eq 3 ] || { usage >&2; die "引数の個数が正しくありません。" "wrong number of arguments."; }
S=$1; E=$2; MAXP=$3

case $MODE in
    all|basic|pattern) ;;
    *) die "モードは all, basic, pattern のいずれかです: '$MODE'" "mode must be all, basic or pattern: '$MODE'" ;;
esac
# sieve4n1lim (-L) の設定 [ClaudeCode加筆]
if [ "$LIM" = 1 ]; then
    PROG=sieve4n1lim; EXTRA="-DLIMITED_SEARCH"; SLOT_BYTES=1
    [ "$MAXP" = 3733 ] || die "-L では max_prime は 3733 のみです: '$MAXP'" "with -L, max_prime must be 3733: '$MAXP'"
fi
# 数値の検査 (範囲の詳細な検査は sieve4n1 が行う)。n, m は指数形式 (例 1e15) も可 [ClaudeCode加筆]
for v in "$S" "$E"; do
    [[ "$v" =~ ^[0-9]+([eE][0-9]+)?$ ]] || die "数値が正しくありません: '$v'" "invalid number: '$v'"
done
for v in "$MAXP" "$REPEAT" "$MAXMB" $THREADS $SEGS $BITS; do
    [[ "$v" =~ ^[0-9]+$ ]] || die "数値が正しくありません: '$v'" "invalid number: '$v'"
done
for v in $METHODS; do
    [[ "$v" =~ ^[12]$ ]] || die "方式は 1 または 2 です: '$v'" "method must be 1 or 2: '$v'"
done
for v in $BITS; do
    [ "$v" -ge 10 ] && [ "$v" -le 18 ] || die "SEG2_BITS は 10〜18 です: '$v'" "SEG2_BITS must be 10..18: '$v'"
done
for v in $PATS; do
    [[ "$v" =~ ^[0-5]_[1-3]$ ]] || die "パターンが正しくありません: '$v' (例 4_2)" "invalid pattern: '$v' (e.g. 4_2)"
done
[ -f "$SRC" ] || die "$SRC が見つかりません。" "$SRC not found."
command -v gcc >/dev/null || die "gcc が見つかりません。" "gcc not found."

NLOG=$(nproc)
NPHY=$(lscpu -p=core,socket 2>/dev/null | grep -v '^#' | sort -u | wc -l)
[ "$NPHY" -ge 1 ] 2>/dev/null || NPHY=$NLOG
if [ "$MODE" = pattern ]; then
    [ "$METHODS_SET" = 1 ] || METHODS=1
    [ -n "$THREADS" ] || THREADS=$NPHY
    [ "$SEGS_SET" = 1 ] || SEGS=65536
    [ "$BITS_SET" = 1 ] || BITS=15
    set -- $METHODS; [ $# -eq 1 ] || die "pattern モードでは -t に値を1つ指定してください。" "give one value to -t in pattern mode."
    set -- $THREADS; [ $# -eq 1 ] || die "pattern モードでは -j に値を1つ指定してください。" "give one value to -j in pattern mode."
    if [ "$METHODS" = 1 ]; then
        set -- $SEGS; [ $# -eq 1 ] || die "pattern モードでは -g に値を1つ指定してください。" "give one value to -g in pattern mode."
    else
        set -- $BITS; [ $# -eq 1 ] || die "pattern モードでは -b に値を1つ指定してください。" "give one value to -b in pattern mode."
    fi
elif [ -z "$THREADS" ]; then
    t=1
    while [ "$t" -lt "$NLOG" ]; do THREADS="$THREADS $t"; t=$((t * 2)); done
    THREADS=$(echo "$THREADS $NPHY $NLOG" | tr ' ' '\n' | grep -v '^$' | sort -n -u | tr '\n' ' ')
fi

WORK=$(mktemp -d) || die "作業ディレクトリを作れません。" "cannot create a work directory."
trap 'rm -rf "$WORK"' EXIT

# 個数 m-n (m は含まない。awk の倍精度で十分) [ClaudeCode加筆]
COUNT=$(awk -v s="$S" -v e="$E" 'BEGIN{ printf "%.6g", e - s }')

echo "# $(basename "$0") for $PROG  mode=$MODE"
echo "# cpu: $(lscpu | sed -n 's/^Model name: *//p' | head -1)"
echo "# cores: physical=$NPHY logical=$NLOG"
lscpu | grep -E '^L[123]' | sed 's/^/# /'
echo "# n=$S m=$E (count=$COUNT) max_prime=$MAXP repeat=$REPEAT"
echo "# methods: $METHODS"
case " $METHODS " in *" 1 "*) echo "# -t1 SEG_SIZE: $SEGS" ;; esac
case " $METHODS " in *" 2 "*) echo "# -t2 SEG2_BITS: $BITS" ;; esac
[ "$MODE" = pattern ] || echo "# stage 1 patterns (PATTERN_PRIMES_PATTERN_POW5): $PATS"
echo "# threads: $THREADS"

# ---- 組合せ "方式:配列の大きさ:パターン" の扱い [ClaudeCode加筆] ----
cfg_method() { echo "${1%%:*}"; }
cfg_seg()    { local r=${1#*:}; echo "${r%%:*}"; }
cfg_pat()    { echo "${1##*:}"; }
# 配列の大きさの表示名
seg_name() {   # $1: cfg
    local m; m=$(cfg_method "$1")
    if [ "$m" = 1 ]; then echo "-t1 $(cfg_seg "$1")"; else echo "-t2 2^$(cfg_seg "$1")"; fi
}
# 実際の SEG_SIZE (パターンの延長分の長さ。-t2 で 2^SEG2_BITS が既定値を超える場合は合わせる)
seg_size() {   # $1: cfg
    local m b; m=$(cfg_method "$1")
    if [ "$m" = 1 ]; then cfg_seg "$1"; return; fi
    b=$((1 << $(cfg_seg "$1")))
    if [ "$b" -gt "$DEF_SEG" ]; then echo "$b"; else echo "$DEF_SEG"; fi
}
# コンパイル時の -D オプション
cfg_flags() {  # $1: cfg
    local m pat; m=$(cfg_method "$1"); pat=$(cfg_pat "$1")
    local f="-DPATTERN_PRIMES=${pat%_*} -DPATTERN_POW5=${pat#*_}"
    if [ "$m" = 1 ]; then
        echo "-DSEG_SIZE=$(cfg_seg "$1")u $f"
    else
        local ss; ss=$(seg_size "$1")
        if [ "$ss" != "$DEF_SEG" ]; then f="-DSEG_SIZE=${ss}u $f"; fi
        echo "-DSEG2_BITS=$(cfg_seg "$1") $f"
    fi
}

# パターンの表示名と周期 (引数は PATTERN_PRIMES_PATTERN_POW5) [ClaudeCode加筆]
pat_name() {
    local np=${1%_*} p5=${1#*_} s="2" i
    if [ "$np" -ge 1 ]; then
        if [ "$p5" = 1 ]; then s="$s,5"; else s="$s,5^$p5"; fi
    fi
    for ((i = 1; i < np; i++)); do s="$s,${PRIMES[$i]}"; done
    echo "$s"
}
pat_period() {
    local np=${1%_*} p5=${1#*_} per=2 i
    if [ "$np" -ge 1 ]; then per=$((per * 5 ** p5)); fi
    for ((i = 1; i < np; i++)); do per=$((per * PRIMES[i])); done
    echo "$per"
}

# ---- ビルド [ClaudeCode加筆] ----
bin_of() { echo "$WORK/bin_$(echo "$1" | tr ':' '_')"; }
build() {   # $1: cfg
    local bin; bin=$(bin_of "$1")
    [ -x "$bin" ] && return 0
    # shellcheck disable=SC2046
    gcc -O2 -march=native $EXTRA $(cfg_flags "$1") -o "$bin" "$SRC" -lm -pthread \
        || die "コンパイルに失敗しました。" "compilation failed."
}

# ---- 1回の測定: "x/秒 時間" を表示 [ClaudeCode加筆] ----
run() {     # $1: cfg, $2: threads
    local bin best="" r t m
    bin=$(bin_of "$1"); m=$(cfg_method "$1")
    for ((r = 0; r < REPEAT; r++)); do
        rm -rf "$WORK/run"; mkdir "$WORK/run"
        (cd "$WORK/run" && "$bin" -t"$m" "$2" "$S" "$E" "$MAXP") || die "$PROG の実行に失敗しました。" "$PROG failed."
        t=$(sed -n 's/^# time:.*sieve=\([0-9.]*\)s.*/\1/p' "$WORK/run/out000.txt")
        [ -n "$t" ] || die "時間を読めません。" "cannot read the time."
        if [ -z "$best" ] || awk "BEGIN{exit !($t < $best)}"; then best=$t; fi
    done
    awk -v n="$COUNT" -v t="$best" 'BEGIN{ if (t <= 0) t = 0.001; printf "%.4g %.3f\n", n / t, t }'
}

# 方式と配列の大きさの組 "方式:大きさ" の一覧 [ClaudeCode加筆]
SEGCFGS=""
for m in $METHODS; do
    if [ "$m" = 1 ]; then for g in $SEGS; do SEGCFGS="$SEGCFGS 1:$g"; done
    else for b in $BITS; do SEGCFGS="$SEGCFGS 2:$b"; done; fi
done

: > "$WORK/all"     # 全測定結果: "x/秒 cfg threads"

if [ "$MODE" != pattern ]; then
    # ---- 段階1: 1スレッドで (方式, 配列の大きさ) x パターン [ClaudeCode加筆] ----
    echo "#"
    echo "# stage 1: single thread"
    printf "# %-11s %-20s %12s %8s\n" "method/seg" "pattern" "x/sec" "time"
    : > "$WORK/stage1"
    for sc in $SEGCFGS; do
        for pat in $PATS; do
            cfg="$sc:$pat"
            build "$cfg"
            read -r rate t < <(run "$cfg" 1)
            printf "  %-11s %-20s %12s %7ss\n" "$(seg_name "$cfg")" "$(pat_name "$pat")" "$rate" "$t"
            echo "$rate $cfg" >> "$WORK/stage1"
        done
    done
    sort -g -r "$WORK/stage1" | head -n "$TOP" > "$WORK/top"

    # ---- 段階2: 上位の組合せ x スレッド数 [ClaudeCode加筆] ----
    echo "#"
    echo "# stage 2: threads (top $TOP of stage 1)"
    printf "# %-11s %-20s %7s %12s %8s\n" "method/seg" "pattern" "threads" "x/sec" "time"
    : > "$WORK/stage2"
    while read -r _ cfg; do
        for th in $THREADS; do
            read -r rate t < <(run "$cfg" "$th")
            printf "  %-11s %-20s %7s %12s %7ss\n" "$(seg_name "$cfg")" "$(pat_name "$(cfg_pat "$cfg")")" "$th" "$rate" "$t"
            echo "$rate $cfg $th" >> "$WORK/stage2"
        done
    done < "$WORK/top"
    cat "$WORK/stage2" >> "$WORK/all"

    # 最速の 2% 以内なら、より少ないスレッド数を選ぶ (測定誤差の範囲であり、CPU を他の作業に残せる)
    read -r brate _ _ < <(sort -g -r "$WORK/stage2" | head -1)
    read -r _ CFG3 TH3 < <(awk -v b="$brate" '$1 >= b * 0.98' "$WORK/stage2" | sort -k3,3n -k1,1gr | head -1)
    SC3=$(cfg_method "$CFG3"):$(cfg_seg "$CFG3")
else
    if [ "$METHODS" = 1 ]; then SC3="1:$SEGS"; else SC3="2:$BITS"; fi
    TH3=$THREADS
fi

if [ "$MODE" != basic ]; then
    # ---- 段階3: 初期値パターンの全組合せ [ClaudeCode加筆] ----
    echo "#"
    echo "# stage 3: initial patterns ($(seg_name "$SC3:0_1") threads=$TH3)"
    printf "# %-5s %-5s %-20s %10s %9s %12s %8s\n" "PRIM" "POW5" "pattern" "period" "size" "x/sec" "time"
    for np in 0 1 2 3 4 5; do
        for p5 in 1 2 3; do
            # PATTERN_PRIMES=0 では 5 を使わないので POW5 は 1 のみ
            [ "$np" = 0 ] && [ "$p5" != 1 ] && continue
            pat=${np}_${p5}
            cfg="$SC3:$pat"
            per=$(pat_period "$pat")
            bytes=$(( (per + $(seg_size "$cfg")) * SLOT_BYTES ))
            size=$(awk -v b="$bytes" 'BEGIN{ if (b >= 1048576) printf "%.1fMB", b/1048576; else printf "%.0fKB", b/1024 }')
            if [ "$bytes" -gt $((MAXMB * 1048576)) ]; then
                printf "  %-5s %-5s %-20s %10s %9s %12s\n" "$np" "$p5" "$(pat_name "$pat")" "$per" "$size" "(skip)"
                continue
            fi
            build "$cfg"
            read -r rate t < <(run "$cfg" "$TH3")
            printf "  %-5s %-5s %-20s %10s %9s %12s %7ss\n" "$np" "$p5" "$(pat_name "$pat")" "$per" "$size" "$rate" "$t"
            echo "$rate $cfg $TH3" >> "$WORK/all"
        done
    done
fi

# ---- 推奨値の表示 [ClaudeCode加筆] ----
# 段階3を行った場合は、段階2の結果も含めて最速のもの (同じ組合せは段階2と段階3で2回測られることがある)
read -r brate bcfg bth < <(sort -g -r "$WORK/all" | head -1)
if [ "$MODE" = basic ]; then
    read -r rrate rcfg rth < <(awk -v b="$brate" '$1 >= b * 0.98' "$WORK/all" | sort -k3,3n -k1,1gr | head -1)
else
    # 段階3は方式・配列の大きさ・スレッド数を固定しているので、その条件で最速のものを推奨
    read -r rrate rcfg rth < <(awk -v th="$TH3" -v sc="$SC3" 'index($2, sc ":") == 1 && $3 == th' "$WORK/all" | sort -g -r | head -1)
fi
rm_=$(cfg_method "$rcfg"); rpat=$(cfg_pat "$rcfg")
TUNE=$(cfg_flags "$rcfg")
if [ "$rm_" = 1 ]; then SEGDESC="SEG_SIZE=$(cfg_seg "$rcfg")"; else SEGDESC="SEG2_BITS=$(cfg_seg "$rcfg") ($((1 << $(cfg_seg "$rcfg"))))"; fi
echo "#"
if is_ja; then
    echo "推奨値 (n=$S m=$E max_prime=$MAXP の場合):"
    echo "  方式                          : -t$rm_  ($([ "$rm_" = 1 ] && echo "Segmented sieve" || echo "バケツ方式"))"
    echo "  小型の配列の大きさ            : $SEGDESC"
    echo "  初期値パターン                : $(pat_name "$rpat")  (PATTERN_PRIMES=${rpat%_*}, PATTERN_POW5=${rpat#*_})"
    echo "  スレッド数                    : $rth  (物理コア数 $NPHY, 論理コア数 $NLOG)"
    echo "  性能                          : $rrate x/秒  (全測定の最速 $brate x/秒: $(seg_name "$bcfg") $(pat_name "$(cfg_pat "$bcfg")") ${bth}スレッド)"
    echo "ビルド方法:"
    if [ "$LIM" = 1 ]; then echo "  make clean; make sieve4n1lim TUNE=\"$TUNE\""; else echo "  make clean; make TUNE=\"$TUNE\""; fi
    echo "実行例:"
    echo "  ./$PROG -t$rm_ $rth $S $E $MAXP"
    echo "注意: 測定には数%〜十数%の誤差があります (特にノートPCは温度で速度が変わります)。"
    echo "      差が小さい場合は -r で繰り返し回数を増やして確認してください。"
else
    echo "Recommended (for n=$S m=$E max_prime=$MAXP):"
    echo "  method          : -t$rm_  ($([ "$rm_" = 1 ] && echo "segmented sieve" || echo "bucket sieve"))"
    echo "  segment size    : $SEGDESC"
    echo "  initial pattern : $(pat_name "$rpat")  (PATTERN_PRIMES=${rpat%_*}, PATTERN_POW5=${rpat#*_})"
    echo "  threads         : $rth  (physical cores $NPHY, logical cores $NLOG)"
    echo "  performance     : $rrate x/sec  (fastest of all runs $brate x/sec: $(seg_name "$bcfg") $(pat_name "$(cfg_pat "$bcfg")") $bth threads)"
    echo "Build:"
    if [ "$LIM" = 1 ]; then echo "  make clean; make sieve4n1lim TUNE=\"$TUNE\""; else echo "  make clean; make TUNE=\"$TUNE\""; fi
    echo "Run:"
    echo "  ./$PROG -t$rm_ $rth $S $E $MAXP"
    echo "Note: measurements vary by several percent or more (laptops slow down when hot)."
    echo "      If the differences are small, increase the repetitions with -r."
fi
