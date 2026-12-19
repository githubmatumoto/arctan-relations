#!/bin/bash
# run_tests.sh -- pell4n1-gmp / pell4n1-pari (マルチスレッド版) の簡易テスト
#
# [ClaudeCode加筆] このファイルは全体を ClaudeCode が作成した。
#
# last updated : 2026年12月17日 (JST)
#
# Copyright (C) 2026 The pell4n1 authors
# License: GNU GPL version 2 or (at your option) any later version.
#
# tests/expected_41_3.txt は "1 41 3 0" (max_prime=41, depth=3, 打ち切りなし) の
# 結果で, PARI/GP による素因数分解の照合と x<=10^6 の全探索で検証済み。
# マルチスレッド版では行の順序がスレッドの進み具合で変わるので, ソートして比べる。
# 各テストは一時ディレクトリで実行する (out000.txt があるとエラーになるため)。

set -u
cd "$(dirname "$0")/.." || exit 1
TOP=$(pwd)
WORK=$(mktemp -d "${TMPDIR:-/tmp}/pell4n1-test.XXXXXX") || exit 1
trap 'rm -rf "$WORK"' EXIT
fail=0

check() { # $1: 説明, $2: 終了コード (0 = 成功)
    if [ "$2" -eq 0 ]; then echo "ok   : $1"; else echo "FAIL : $1"; fail=1; fi
}

# run DIR PROG ARGS... : 空のディレクトリ DIR で実行し, 終了コードを返す
run() {
    local dir=$1; shift
    rm -rf "$dir"; mkdir -p "$dir"
    (cd "$dir" && "$@" >/dev/null 2>&1)
}

# results DIR : 全 .dat の結果行 (ログ行を除く) をソートして出力
results() { cat "$1"/out*.dat | grep -v '^#' | sort; }

sort tests/expected_41_3.txt > "$WORK/expected.sorted"

for prog in "$TOP/pell4n1-gmp" "$TOP/pell4n1-pari"; do
    name=$(basename "$prog")
    d="$WORK/$name"

    # 既知の結果 (打ち切りなし), T=1 と T=4
    for T in 1 4; do
        run "$d" "$prog" $T 41 3 0
        check "$name T=$T 41 3 0 exit code 0" $?
        diff -q <(results "$d") "$WORK/expected.sorted" >/dev/null
        check "$name T=$T 41 3 0 matches expected" $?
        [ "$(tail -1 "$d/out000.txt")" = "# exit status : normal end" ]
        check "$name T=$T last line of out000.txt is normal end" $?
        [ "$(ls "$d" | tr '\n' ' ')" = "out000.txt $(seq -f 'out%03g.dat' 1 $T | tr '\n' ' ')" ]
        check "$name T=$T creates out000.txt and out001..out00$T.dat" $?
    done

    # 既定の max_len=100 でも R なしの行は打ち切りなしと同じ
    run "$d" "$prog" 3 41 3
    diff -q <(results "$d" | grep -v R) <(grep -v R "$WORK/expected.sorted") >/dev/null
    check "$name default max_len keeps all lines without R" $?
    grep -q '^# args: T=3 .* max_len=100 (default)$' "$d/out000.txt"
    check "$name default max_len=100 logged" $?

    # 記事の例: 素数 {2,5,13} で x = 2,3,5,7,8,18,57,239 (R なし)
    run "$d" "$prog" 2 13 2
    got=$(results "$d" | grep -v R | cut -d: -f1 | sort -nu | tr '\n' ' ')
    [ "$got" = "2 3 5 7 8 18 57 239 " ]
    check "$name 13 2 finds 2 3 5 7 8 18 57 239 (got: $got)" $?

    # out000.txt が既にあればエラー (終了コード 1, 既存ファイルは変更しない)
    echo "keep" > "$d/out000.txt"
    (cd "$d" && LANG=C "$prog" 2 13 2 >/dev/null 2>"$d/err.txt")
    [ $? -eq 1 ] && [ "$(cat "$d/out000.txt")" = "keep" ] && grep -q 'already exists' "$d/err.txt"
    check "$name refuses to run when out000.txt exists" $?
    (cd "$d" && LANG=ja_JP.UTF-8 "$prog" 2 13 2 >/dev/null 2>"$d/err.txt")
    grep -q 'すでに存在します' "$d/err.txt"
    check "$name Japanese message when out000.txt exists" $?

    # 既存の .dat は上書きし, その旨を記録する
    rm -rf "$d"; mkdir -p "$d"; echo "stale" > "$d/out002.dat"
    (cd "$d" && "$prog" 2 13 2 >/dev/null 2>&1)
    ! grep -q stale "$d/out002.dat" && grep -q '^# note: out002.dat existed and was overwritten$' "$d/out000.txt"
    check "$name overwrites existing .dat and logs it" $?

    # 引数エラーは終了コード 1 で, out000.txt を作らない
    run "$d" env LANG=C "$prog" 1 2 3
    [ $? -eq 1 ] && [ ! -e "$d/out000.txt" ]
    check "$name rejects max_prime=2 without creating files" $?
    run "$d" env LANG=C "$prog" 1000 13 2
    [ $? -eq 1 ]
    check "$name rejects T=1000" $?

    # max_len による打ち切り (件数のみ summary に出る)
    run "$d" "$prog" 4 100 3 20
    grep -Eq '^# summary: D cut by max_len=20: [1-9][0-9]*$' "$d/out000.txt"
    check "$name cuts by max_len" $?
    [ "$(cat "$d"/out* | grep -c '^# cut')" -eq 0 ]
    check "$name prints no per-D cut lines" $?

    # [ClaudeCode加筆] -q: 組合せ以外の素因数を含む行 (R 付きを含む) を出さない。
    # 結果は「R なし, かつ 2 以外の異なる素因数が depth 個以下」の行の重複を除いたものと一致する
    run "$d" "$prog" -q 3 41 3 0
    check "$name -q 41 3 0 exit code 0" $?
    diff -q <(results "$d") <(grep -v R "$WORK/expected.sorted" | sort -u | awk -F'[:.]' '{
        n = split($2, f, ","); c = 0; delete s
        for (i = 1; i <= n; i++) if (f[i] != 2 && !(f[i] in s)) { s[f[i]] = 1; c++ }
        if (c <= 3) print }') >/dev/null
    check "$name -q 41 3 0 prints exactly the canonical solutions" $?
    [ "$(results "$d" | cut -d: -f1 | sort | uniq -d | wc -l)" -eq 0 ]
    check "$name -q prints each x only once" $?
    grep -Eq '^# summary: lines hidden by -q=[1-9][0-9]*$' "$d/out000.txt"
    check "$name -q logs number of hidden lines" $?
    run "$d" "$prog" 2 13 2 -q
    got=$(results "$d" | cut -d: -f1 | sort -n | tr '\n' ' ')
    [ "$got" = "2 3 5 7 8 18 57 239 " ]
    check "$name 13 2 -q prints exactly 2 3 5 7 8 18 57 239 (got: $got)" $?
    run "$d" env LANG=C "$prog" -x 2 13 2
    [ $? -eq 1 ] && [ ! -e "$d/out000.txt" ]
    check "$name rejects unknown option" $?

    # max_len が小さすぎると警告が出る
    run "$d" "$prog" 4 200 4 10
    grep -q '^# warning: longest period without R' "$d/out000.txt"
    check "$name warns when max_len is small" $?
done

# GMP 版と PARI 版の結果一致
run "$WORK/g" "$TOP/pell4n1-gmp" 4 100 4
run "$WORK/p" "$TOP/pell4n1-pari" 3 100 4
diff -q <(results "$WORK/g") <(results "$WORK/p") >/dev/null
check "gmp (T=4) and pari (T=3) results identical (100 4)" $?

# [ClaudeCode加筆] シグナル (USR2 の表示, TERM/INT での中断) と再スタート版 (*_re)。
# "2 300 4 3000" は 1 秒では終わらない程度の計算 (Ryzen 7 5800X で 3.8 秒)。
# 0.6 秒後に USR2, 1.2 秒後に TERM/INT を送るので, 計算が 1.2 秒より短く終わる速いマシンでは
# 中断のテストが失敗する (そのときは SIGARGS をより大きな計算にする)
SIGARGS="300 4 3000"
run "$WORK/ref" "$TOP/pell4n1-gmp" 8 $SIGARGS
results "$WORK/ref" > "$WORK/ref.sorted"

# wellformed DIR : 全 .dat が改行で終わり, 結果行がすべて正しい形
wellformed() {
    local f
    for f in "$1"/out*.dat; do [ "$(tail -c1 "$f" | od -An -c | tr -d ' ')" = '\n' ] || return 1; done
    ! cat "$1"/out*.dat | grep -v '^#' | grep -qvE '^[0-9]+:[0-9]+(,[0-9]+)*(,R)?\.$'
}

# interrupt DIR SIG PROG ARGS... : 背景で起動し, 0.6 秒後に USR2, 1.2 秒後に SIG を送る
interrupt() {
    local dir=$1 sig=$2; shift 2
    rm -rf "$dir"; mkdir -p "$dir"
    (cd "$dir" && exec "$@" >/dev/null 2>&1) & local pid=$!
    sleep 0.6; kill -USR2 $pid 2>/dev/null
    sleep 0.6; kill -$sig $pid 2>/dev/null
    wait $pid
}

for name in gmp pari; do
    prog="$TOP/pell4n1-$name"
    re="$TOP/pell4n1-${name}_re"
    d="$WORK/sig-$name"

    # 通常版: SIGTERM で中断 (終了コード 128+15), 行が途中で切れない
    interrupt "$d" TERM "$prog" 2 $SIGARGS
    rc=$?
    [ $rc -eq 143 ] && [ "$(tail -1 "$d/out000.txt")" = "# exit status : interrupted the program" ]
    check "pell4n1-$name SIGTERM -> interrupted (rc=$rc)" $?
    grep -q '^# status (SIGUSR2): .*last completed combination: ' "$d/out000.txt"
    check "pell4n1-$name SIGUSR2 writes the last completed combination" $?
    grep -q "^# to resume: pell4n1-${name}_re -r [0-9,]* 2 300 4 3000 " "$d/out000.txt"
    check "pell4n1-$name writes the resume command" $?
    wellformed "$d"
    check "pell4n1-$name result files are not cut in the middle of a line" $?

    # 通常版は -r を受け付けない
    run "$d" env LANG=C "$prog" -r 5 2 13 2
    [ $? -eq 1 ]
    check "pell4n1-$name rejects -r" $?

    # 再スタート版: SIGINT で中断 -> -r で再開 (T を変える) -> 合わせると中断なしの結果と一致
    interrupt "$d" INT "$re" 2 $SIGARGS
    rc=$?
    [ $rc -eq 130 ] && [ "$(tail -1 "$d/out000.txt")" = "# exit status : interrupted the program" ]
    check "pell4n1-${name}_re SIGINT -> interrupted (rc=$rc)" $?
    rp=$(sed -n 's/^# to resume: .* -r \([0-9,]*\) .*/\1/p' "$d/out000.txt")
    (cd "$d" && "$re" -r "$rp" 3 $SIGARGS >/dev/null 2>&1)
    [ $? -eq 0 ] && [ "$(tail -1 "$d/out000.txt")" = "# exit status : normal end" ]
    check "pell4n1-${name}_re resumes with -r $rp" $?
    grep -q '^# ---- resumed run (appended) ----$' "$d/out000.txt" && [ -s "$d/out003.dat" ]
    check "pell4n1-${name}_re appends to out000.txt and creates new .dat" $?
    # 配った組合せは最後まで計算するので, 重複も欠けもなく中断なしの結果と同じ行の集まりになる
    diff -q <(results "$d") "$WORK/ref.sorted" >/dev/null
    check "pell4n1-${name}_re interrupted + resumed results equal the uninterrupted run (no extra duplicates)" $?

    # 再スタート版のエラー: 正常終了したログ, 引数の違い, -r の誤り (いずれも終了コード 1)
    (cd "$d" && LANG=C "$re" 2 $SIGARGS >/dev/null 2>"$d/err.txt")
    [ $? -eq 1 ] && grep -q 'is not "# exit status : interrupted the program"' "$d/err.txt"
    check "pell4n1-${name}_re refuses out000.txt that ended normally" $?
    printf '# params: max_prime=300 depth=4 max_len=100 quiet=0\n# exit status : interrupted the program\n' > "$d/out000.txt"
    (cd "$d" && LANG=C "$re" -r 5 2 300 4 3000 >/dev/null 2>"$d/err.txt")
    [ $? -eq 1 ] && grep -q 'arguments differ from the previous run' "$d/err.txt"
    check "pell4n1-${name}_re refuses different arguments" $?
    run "$d" env LANG=C "$re" -r 5,7 2 13 2
    [ $? -eq 1 ] && [ ! -e "$d/out000.txt" ]
    check "pell4n1-${name}_re rejects -r with a prime not of the form 4n+1" $?

    # max_len=0 (打ち切りなし) で中断すると, 停止まで時間がかかりうる旨をログに書く
    rm -rf "$d"; mkdir -p "$d"
    (cd "$d" && exec "$prog" 2 100 4 0 >/dev/null 2>&1) & pid=$!
    sleep 0.3; kill $pid 2>/dev/null; wait $pid
    grep -q '^# note: max_len=0 (unlimited), so finishing the current combinations (and stopping) may take a long time$' "$d/out000.txt" &&
        [ "$(tail -1 "$d/out000.txt")" = "# exit status : interrupted the program" ]
    check "pell4n1-$name notes that stopping may take long with max_len=0" $?
done

if [ $fail -eq 0 ]; then echo "all tests passed"; else echo "some tests FAILED"; fi
exit $fail
