#!/bin/sh
#  search2 の簡単な動作確認 (make test で実行する)
#  License: GNU General Public License v2.0 or later
#  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
#  初版作成: 2026年12月18日 (JST)
#  last updated : 2026年12月19日 (JST)
#
#  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。
#  一時ディレクトリで search2 を実行し、既知の関係式の数と内容を確かめる。

set -u
SRC=$(cd "$(dirname "$0")" && pwd)
PROG="$SRC/search2"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
fail=0

check() { # check 説明 期待値 実際の値
  if [ "$2" = "$3" ]; then
    echo "ok:   $1"
  else
    echo "FAIL: $1 (expected $2, got $3)"
    fail=1
  fi
}

run() { # run 出力ディレクトリ 引数...
  dir=$1
  shift
  mkdir -p "$dir"
  (cd "$dir" && LANG=C "$PROG" "$@" > /dev/null 2>&1)
}

# 1. Machin の公式などの2項の公式 (depth 1)
run "$TMP/t1" 2 30 1 -i "$SRC/nC3_64k-64bit-sort.dat"
check "depth 1: 4 formulas" 4 "$(cat "$TMP"/t1/out0*.dat | wc -l | tr -d ' ')"
check "depth 1: Machin" 1 "$(grep -c '^2, 9256, 9256, 5, 1, +4\*a(1/5)-1\*a(1/239)., \[13\].$' "$TMP"/t1/out001.dat "$TMP"/t1/out002.dat | awk -F: '{s+=$2} END {print s}')"
check "depth 1: normal end" "# exit status : normal end" "$(tail -1 "$TMP/t1/out000.txt")"

# 2. 分子が2の項を含む (depth 2, 標準入力から)
# [ClaudeCode加筆] 2026/12/19 x/u < 2 の項を捨てるようにしたので 245 -> 216 (旧プログラム AtanList と同じ)
mkdir -p "$TMP/t2"
(cd "$TMP/t2" && cat "$SRC/nC3_64k-64bit-sort.dat" "$SRC/nC3-e2-p32-m65536.dat" | LANG=C "$PROG" 4 1000 2 > /dev/null 2>&1)
check "depth 2 (u=1,2): 216 formulas" 216 "$(cat "$TMP"/t2/out0*.dat | wc -l | tr -d ' ')"
check "depth 2 (u=1,2): no term with x/u < 2" 0 "$(cat "$TMP"/t2/out0*.dat | grep -c 'a(2/3)')"

# [ClaudeCode加筆] 2026/12/19 -z: k=0 の関係式も出力する (216 + 69 = 285, 旧プログラムの -z 2 と同じ)
cat "$SRC/nC3_64k-64bit-sort.dat" "$SRC/nC3-e2-p32-m65536.dat" > "$TMP/in12.dat"
run "$TMP/t2z" 4 1000 2 -z -i "$TMP/in12.dat"
check "-z: 285 relations" 285 "$(cat "$TMP"/t2z/out0*.dat | wc -l | tr -d ' ')"
check "-z: 69 relations with k=0" 69 "$(cat "$TMP"/t2z/out0*.dat | grep -c '^[0-9]*, [0-9]*, [0-9]*, [0-9]*, 0, +')"

# [ClaudeCode加筆] 2026/12/19 -l: 評価値の上限 (旧プログラムの -l 10000 と同じ 63 個)
run "$TMP/t2l" 4 65521 3 -l 10000 -i "$TMP/in12.dat"
check "-l 10000: 63 formulas" 63 "$(cat "$TMP"/t2l/out0*.dat | wc -l | tr -d ' ')"
check "-l 10000: all costs < 10000" 0 "$(cat "$TMP"/t2l/out0*.dat | awk -F', ' '$2 >= 10000' | wc -l | tr -d ' ')"

# 3. スレッド数によらず同じ結果 (depth 3)
run "$TMP/t3a" 1 1000 3 -i "$SRC/nC3_64k-64bit-sort.dat"
run "$TMP/t3b" 7 1000 3 -i "$SRC/nC3_64k-64bit-sort.dat"
a=$(cat "$TMP"/t3a/out0*.dat | sort | md5sum)
b=$(cat "$TMP"/t3b/out0*.dat | sort | md5sum)
check "depth 3: same result with 1 and 7 threads" "$a" "$b"

# [ClaudeCode加筆] 2026/12/19 5. kill で中断し、search2_re -r で再スタートを繰り返しても結果が同じ
#   (中断のタイミングによらないよう、正常終了するまで繰り返して、最後に結果を比べる)
PROG_RE="$SRC/search2_re"
run "$TMP/t5ref" 1 1000 4 -i "$TMP/in12.dat"
mkdir -p "$TMP/t5"
(
  cd "$TMP/t5" || exit 1
  LANG=C "$PROG_RE" 1 1000 4 -i "$TMP/in12.dat" > /dev/null 2>&1 &
  pid=$!
  sleep 0.3
  kill -USR2 $pid 2> /dev/null
  sleep 0.1
  kill $pid 2> /dev/null
  wait $pid
  n=0
  while [ "$(tail -1 out000.txt)" = "# exit status : interrupted the program" ] && [ $n -lt 100 ]; do
    rp=$(grep '^# restart point: ' out000.txt | tail -1 | sed 's/^# restart point: //; s/ (.*//')
    LANG=C "$PROG_RE" 1 1000 4 -r "$rp" -i "$TMP/in12.dat" > /dev/null 2>&1 &
    pid=$!
    sleep 0.2
    kill $pid 2> /dev/null
    wait $pid
    n=$((n + 1))
  done
  echo $n > restarts.txt
)
a=$(cat "$TMP"/t5ref/out0*.dat | sort | md5sum)
b=$(cat "$TMP"/t5/out0*.dat | sort | md5sum)
check "restart: same result after interrupts ($(cat "$TMP/t5/restarts.txt") restarts)" "$a" "$b"
check "restart: normal end" "# exit status : normal end" "$(tail -1 "$TMP/t5/out000.txt")"
check "restart: no duplicates" 0 "$(cat "$TMP"/t5/out0*.dat | sort | uniq -d | wc -l | tr -d ' ')"
(cd "$TMP/t5" && LANG=C "$PROG_RE" 1 1000 4 -r 5 -i "$TMP/in12.dat" > /dev/null 2>&1)
check "restart: error after a normal end" 2 "$?"

# 4. out000.txt が既にあるとエラー
(cd "$TMP/t1" && LANG=C "$PROG" 2 30 1 -i "$SRC/nC3_64k-64bit-sort.dat" > /dev/null 2>&1)
check "error if out000.txt exists" 2 "$?"

if [ $fail -eq 0 ]; then
  echo "all tests passed"
else
  echo "some tests FAILED"
  exit 1
fi
