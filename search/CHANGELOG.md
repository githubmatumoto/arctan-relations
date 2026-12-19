<!-- -*- text -*- -->
# Changelog:

# 2026/11/27
(内部メモ) ClaudeCode修正前。subversion rev.2280ごろの版。ClaudeCode修正前のフォルダは./search。 claudecode調査依頼後は ./search.claude。

ClaudeCodeで調査用の修正をした。

- pari_atan_solve.c で include していたファイルの場所を"PARI-GP"からカレントディレクトリに修正した。

  atan_solve.c

- AtanList.cc でinclude していたファイルの場所を"../makekumi"からカレントディレクトリに修正した。

  plist-10m.h,  AtanList.h, two_squares.h, two_squares-big.h

- MakefileよりClaudeCode検査対象外の定義を削除した。

- 下記ファイルをMakefileで自動生成するようにした。この作業に伴いmake実行時にgpとgp2cが必要になった。

  plist-10m.h, plist-64k.h , two_squares-64k.h, two_squares-10m.h, atan_solve.c

# 2026/12/03
<!-- [ClaudeCode加筆] 2026/12/03 20250613 版との差分をもとに記載 -->
ClaudeCodeに調査・修正を依頼した。修正前のファイル (2025/06/13ごろの版) と比べた、以下の5ファイルの変更点をまとめる。

  AtanList.cc, AtanListInp.cc, AtanListOut.cc, AtanList.h, pari_atan_solve.c

特に断りのない限り、結果行 (「#」で始まらない行) の出力は修正前と同じである。
修正のたびに、修正前のバイナリと新しいバイナリの標準出力を比べ、一致することを確認した。
比べたのは25通りのオプションの組み合わせで、有理数を含むデータ nC3-e256-p32-m65536.dat も使った。

## 1. 高速化 (-t0 と -s2、どちらもデフォルト)

計測環境は Intel Core i5-1135G7 で、入力は nC3_64k-64bit-sort.dat である。
2026/11/27 の高速化が終わった時点の実行時間は次のとおり。

| オプション | 修正前 | 修正後 | 倍率 |
|---|---|---|---|
| -m 30 | 0.23秒 | 0.04秒 | 約6倍 |
| -m 1000 | 6.21秒 | 0.37秒 | 約17倍 |
| -m 2000 | 18.07秒 | 0.42秒 | 約43倍 |
| -m 4000 | 150.10秒 | 0.51秒 | 約290倍 |
| -m 200 -d5 | 77.68秒 | 4.62秒 | 約17倍 |
| -m 100 -c 2 -d 6 | 509.36秒 | 28.4秒 | 約18倍 |
| -m 65536 (最大) | 未計測 (長時間) | 47.3秒 | - |

-z0、-s0、-s1、-t1、-t2、-t3 は従来の処理のままなので、効果は小さい。
たとえば -m 300 -z0 は 3.52秒が 1.04秒、-m 300 -s1 は 5.38秒のまま変わらない。

### 1.1. PARI 側の計算結果をキャッシュ (pari_atan_solve.c, AtanListOut.cc)

修正前は、組み合わせごとに項 (term) を文字列にして PARI/GP に渡していた。
そのたびに atan(1/X) や log(X) を計算し直していた。-m 1000 では、実行時間の約82%が PARI の呼び出しだった。

- 新しい関数 atan_term_register() で、項ごとの値を初回に1回だけ計算する。値は gclone で保存して使い回す。
  保存する値は次の4つ。
  - X
  - atan(1/X)
  - 5000*log(10)/log(X)
  - 整数の逆数でない項の重みの分 (-w)
- 計算の式と精度は、gp2c が生成したコード (atan_solve.c) と同じにした。そのため結果はビット単位で一致する。
- 新しい関数 atan_solver2_idx() は、atan_solver2_str() と atan_solver_aux() を合わせたものと同じ処理をする。
  ただし項を文字列ではなく、上のキャッシュの番号で受け取る。
  -s2 (デフォルト) のときは、atan_solve_wap() からこの関数を呼ぶ。
- キャッシュの配列 g_term_cache は1024要素から始め、足りなくなるたびに2倍に広げる。
- 出力に使う「項の逆数の文字列」(ginv(X)) も、登録時に1回だけ作る。
- 円周率/4 と定数 0.01 も、初期化時に1回だけ計算する。

### 1.2. 核ベクトルを C で厳密に計算 (pari_atan_solve.c)

修正前は、arctan の係数を求めるために、毎回 PARI の matkerint (LLL) で整数行列の核を求めていた。

- 新しい関数 small_kernel() で、核の次元を厳密に求める。
  方法は、分数を使わない消去法 (Bareiss 法) である。
  - まず int64 で計算し、すべての演算でオーバーフローを検査する。
  - オーバーフローしたら __int128 でやり直す。
  - それでも値が 2^100 を超える場合や、割り切れない場合は「判定できない」とし、従来の matkerint を使う。
- -z が1以上のとき、atan_solver_aux は核が1次元の場合しか結果を出力しない。
  そこで、核の次元が0なら PARI を呼ばずに0を返し、2以上なら1を返す。
- 核が1次元なら、原始的な整数ベクトルを C で求めて matkerint の代わりに使う。
  matkerint の結果とは符号が違うことがあるが、s<0 のときの符号の正規化で打ち消されるので、出力は同じになる。
- 例外が1つある。s が厳密に0で、かつ1番目の係数が0の場合は、符号が出力に残ってしまう。
  この場合は何も出力せず、matkerint でやり直す。
- -z0 のときは、Z 行と V 行で基底そのものを出力するので、従来どおり matkerint を使う。
- 行列 M は、matkerint が必要な場合にだけ作る。

### 1.3. 結果行の出力を C で組み立てる (pari_atan_solve.c)

- 新しい関数 print_line_fast() で、結果行を C の snprintf で組み立て、pari_puts で出力する。
  結果行の形式は次のとおり。

  `n, logu, logo, min_x, k, +c*a(1/x)..., [p, ...].`

  PARI と同じ出力の経路を使うので、cout の出力との順序も変わらない。
- 値が long に収まらない場合や、NG 行 (k が整数にならない場合) は、従来の pari_printf を使う。

### 1.4. -t0 の項の集め方を trie の探索に変更 (AtanListOut.cc)

修正前の print_l() は、素数の組み合わせのすべての部分集合 (2^r 個) について、std::map を検索していた。

- 新しい関数 print_l_collect_trie() で、項の素数列から作った trie を深さ優先で辿り、実在する部分集合だけを調べる。
- 集める順番は変わる。しかし print_l2() で term 番号順にソートするので、結果は同じである。

### 1.5. -t0 の組み合わせ生成で枝刈り (AtanListOut.cc)

arctan の関係式になるには、組み合わせ中のすべての素数が、2個以上の項に現れる必要がある。
修正前は、組み合わせをすべて作ってから print_l() で判定していた。
新しい関数 main_loop_fixdepth_prune() と prune_rec() で、関係式になりえない組み合わせを途中でまとめて飛ばす。

- 先頭 d 個の素数 (prefix) が決まった時点で、prefix の各素数を含む使える項が2個未満なら、その先をすべて飛ばす。
  ここで「使える項」とは、他の素数が prefix 内か、それより大きい素数だけからなる項である。
- 中間の段では、次の素数 i の上限を一括で計算し、候補になる i だけ再帰する。
  上限は、prefix の素数を含む項ごとに求めた「prefix 外の最小の素数」の、2番目に大きい値である。
  候補の判定には、各素数を最小の素数として持つ項の数 G_pr_min_count を使う。
- 最後の段では、trie の各ノードの「子の素数とその項の数」(leaf) から、候補になる最後の素数を直接集める (prune_leaf_level)。
  prefix を B ∪ {q} に分け、B の部分集合の分は q のループの外で1回だけ数える (prune_base_build)。
- 組み合わせには素数 r 個の枠がある。prefix の外にある素数が残りの枠より多い項は、数えない。
- 飛ばした組み合わせの数は、二項係数で計算して進捗表示用のカウンタ (total、bitmap_skip) に加える。
  二項係数は binom_u64() で計算し、uint64 に収まらない場合は UINT64_MAX にする。
  進捗表示に出す組み合わせは、順位から復元する (prune_unrank()、二分探索)。

## 2. メモリ使用量の削減

大きなデータで、メモリ不足のため動かない問題があった。
例は `cat 3k-all-10m-e10-un3.dat | ./AtanList-big -m9999973` である。範囲内の項は約2452万個ある。

| 時点 | メモリ使用量 |
|---|---|
| 修正前 | 約8.7GB (見込み) |
| 1章の高速化の後 | 約16.6GB (見込み) |
| 以下の修正の後 | 約4.45GB (実測) |

修正後は、メモリ6GBのマシンで、スワップを使わずに探索を始められるようになった。
nC3_64k-64bit-sort.dat -m 65536 の最大メモリは、48.6MB から 26.7MB に減った。

### 2.1. -t0 では g_rev_bunkai_map を作らない (AtanListInp.cc)

-t0 は1.4の trie を使うので、std::map<vector<int>, vector<int>> の g_rev_bunkai_map を使わない。
そこで -t0 のときは作らないようにした。-t1 では従来どおり作る。

### 2.2. X を gmp ではなく uint64 で持つ (AtanListInp.cc, AtanList.h)

修正前は、デバッグ用のフラグ flag_debug_all_gmp が true のままだった。
そのため、すべての項の X がヒープ上の mpq_class になっていた。

- flag_debug_all_gmp を false にし、UINT64_MAX 以下の X と u は uint64 で持つようにした。
- 結果が従来と同じになるように、uint64 側の処理を gmp 側に合わせた。
  - 分子付きの項 (x/u) は、mpq と同じく約分してから持つ。
  - calc_log() は、mpq の get_d() と同じ方法 (0方向への切り捨て) で double にし、u=1 とする。
    gmp 側では u=1 なので、C++ 側の評価値には -w の重みが掛からない。これは従来と同じ動作である。
    PARI 側では、-w の重みが従来どおり掛かる。
  - AtanTerm::to_str() は、分母が1なら "x" と出力する。gmp の "%Qd" と同じ形式である。
  - -f の判定 (g_min_num > x/u) は、__int128 の整数比較で行う。

### 2.3. -t0 用の trie を配列で持つ (AtanList.h, AtanListInp.cc, AtanListOut.cc)

新しいクラス SubsetTrie を追加した。
1.4と1.5の trie を、std::map のノードではなく、読み込み後に作る配列 (CSR 形式) で持つ。

- 読み込み中は add_term() で、各項の素数の番号の列を貯めるだけにする。
- 読み込み後に build() で、次のものを作る。
  - 素数から項を引く表
  - 項を素数列の辞書順に並べて作った trie のノード
  - 各ノードの子と項
- 子の検索には、std::map の代わりに二分探索を使う。

### 2.4. 配列を伸ばすときの一時的な倍増を防ぐ (AtanList.h)

std::vector は、伸ばすときに古い領域と新しい領域を同時に確保するので、一時的にメモリが倍になる。

- テンプレート ChunkVector<T> を追加した。2^16 要素ずつのブロックで確保する配列で、伸ばすときに既存の要素をコピーしない。
- g_atanux_map の型 (AtanUXMap) を、vector<AtanTerm> から ChunkVector<AtanTerm> に変えた。
- SubsetTrie の一部の配列も ChunkVector にした。

## 3. 機能の追加

### 3.1. オプション -g を実装 (AtanList.cc, AtanListOut.cc)

修正前は、オプション -g を受け付けてフラグを立てるだけで、何もしていなかった。

- -g を付けると PARI/GP を呼び出さず、PARI/GP の関数呼び出しを1行ずつ標準出力に出す。
  使う関数は -s で決まる。

  ```
  -s0: atan_solver0([X...], [P...]);
  -s1: atan_solver1([X...], [P...]);
  -s2: atan_solver2([X...], [P...], [S...]);
  ```

  X は atan(1/X) の X (分数も可)、P は素数の組み合わせ、S は符号の表である。

- -z と -w は無効になる。代わりに atan_solve.gp の flag_zero と flag_non_inv_integer_weight_log が使われる。
  修正前のヘルプには「(-t/-zは無効)」とあったが、実装では -t は有効で、無効なのは -z と -w である。
- -g のときは、標準出力のコメント行の先頭を「#」ではなく gp のコメント「\\」にする。
  そのため、出力をそのまま gp に読ませることができる。

  ```
  (echo 'default(realbitprecision,64);read("atan_solve.gp");';
   ./AtanList -g ... < 素因数分解表) | gp -q -f
  ```

  このように実行すると、-g なしの場合と同じ結果行が得られることを確認した。
- gp の既定の精度のままだと、K=0 で先頭の係数が0の「z:」行で、符号が逆になる行が出ることがある。
  realbitprecision を64にすると、-g なしの結果と一致する。
- 項が整数の逆数でないのに -s0 を指定すると、従来どおりエラーで終了する。

### 3.2. オプション -h と英語のヘルプ (AtanList.cc)

- -h を付けると、ヘルプを標準出力に出して正常終了 (終了コード0) する。
  修正前は -h も不正なオプション扱いで、"invalid option" と表示していた。
- 不正なオプションのときは、従来どおりヘルプを標準エラー出力に出して、終了コード1で終了する。
- ヘルプに英語版を追加した。
  環境変数 LC_ALL、LC_MESSAGES、LANG の順で最初に空でないものを見て、"ja" で始まれば日本語、それ以外は英語で表示する。
- ヘルプの冒頭に、プログラムの説明を2行追加した。
- 末尾に、シグナルハンドラ (kill -USR1 と kill -USR2) の説明を追加した。
- ヘルプの1行は、日本語は40文字以下、英語は80文字以下 (端末の表示幅で80桁以下) に折り返した。

### 3.3. 進捗表示は kill -USR2 を受けたときだけにした (AtanList.cc, AtanList.h, AtanListOut.cc)

修正前は「# checkpoint, ...」行を自動で表示していた。表示する間隔は -t ごとに違っていた。

| -t | 修正前の表示間隔 |
|---|---|
| -t0 | 2, 4, ..., 262144 回ごと |
| -t1 | 1000回ごと、または項が20個以上のとき |
| -t2/-t3 | 上の -t1 の条件に加えて60秒以上の間隔 |

大きな -m ではこの行が非常に多くなった。-m 9999973 では、7分で約2億行 (21GB) に達した。

- 標準では進捗の行を表示しないようにした。
- `kill -USR2 PID` を受けたときだけ、次の処理のタイミングで1回表示する。
- 行の名前を checkpoint から progress に変えた (「# progress, ...」)。

### 3.4. シグナルハンドラの登録を main() の先頭に移動 (AtanList.cc)

- SIGUSR1 (標準出力のフラッシュ) と SIGUSR2 (進捗表示) のハンドラを、main() の先頭で登録するようにした。
  修正前は、SIGUSR1 を入力の読み込みの後に登録していた。そのため、読み込み中に USR1 を受けるとプログラムが終了した。
- どちらも SA_RESTART を指定し、読み込み中の read() がシグナルで中断されて入力が途切れないようにした。

## 4. 不具合の修正

### 4.1. -e の判定を修正 (AtanListInp.cc, AtanList.cc)

修正前の -e には、次の2つの問題があった。

- 判定の向きが逆だった (`g_MAX_UX >= u` なら捨てる)。
- 2.2 の flag_debug_all_gmp=true のために、分子 u が常に gmp 扱いになっていた。
  そのため -e を指定すると、分子が2以上の項 (u>=2) がすべて捨てられていた。

修正後は、分子 u (約分前の入力値) が num より大きい項を、読み込み時に捨てる。
u が uint64 に収まらない場合は、必ず捨てる。ヘルプの説明もこの動作に合わせた。

### 4.2. AtanList-uint の -t1 で結果が欠ける不具合を修正 (AtanListOut.cc)

AtanList-uint (UINT_BUNKAI_PRIME) は、素数の組を次の1つの整数にして表を引く。

`番号[0] + 番号[1]*BASE + 番号[2]*BASE^2 + ...`

BASE を何乗するかは、その素数が組の中で何番目かで決まる。
ところが -t1 の main_loop_collect_aux() は、探索の深さ (BASE^depth) を掛けていた。
そのため、前の素数を含まない組で整数が食い違い、項が見つからなかった。
例えば -m 300 では、-t0 が246893行出すのに対して、-t1 は1987行しか出さなかった。

組の要素数 (popcount) で BASE を何乗するかを決めるように直した。
修正後は、AtanList-uint と AtanList-uint-big の -t1 の出力が -t0 と一致する。

### 4.3. -t3 の進捗表示の値のずれを修正 (AtanListOut.cc)

main_loop_trie2_aux() の trie_skip_counter の計算で、引き算する2つの値の基準が違っていた。
G_n は -n の分を引いた個数で、last は絶対番号だった。
そのため、-n を付けると進捗表示の値がずれ、場合によっては負の値を足していた。基準をそろえて直した。

H26.11.16 のコメントにある「-t3 で -n13 を付けると結果がおかしい」不具合も調べたが、現在のコードでは再現しなかった。
-n より小さい素数を含む項は読み込み時に捨てるので、探索結果は正しい。
-n 5 と -n 13 で、-t0、-t2、-t3 の出力が一致することを確認した。

### 4.4. ヘルプの文面の誤りを修正 (AtanList.cc, AtanList.h)

- -L: 修正前の「単項で上記の-l numに満たないのをinput時に切り捨てる」は、動作と逆の意味だった。
  修正後は「評価値が num 以上の項は入力の読み込み時に捨てる」とした。
- -c と -d: 「素数の組合せの最小値/最大値」を「組み合わせる素数の個数の最小値/最大値」とした。
- -f: 「分子の切り捨て基準」を「arctan(u/x) で u が2以上の項は、x/u >= num のものだけ残す」とした。
- -z: 内部メモ「(2014/11/24改訂)」を削除し、2と3の説明文を整えた。
- -T: 「trieその2」を「-t3 (trieその2)」と明記した。
- 説明文の atan を arctan に統一した。
- AtanList.h の DEFAULT_MAX_DEPTH のコメント「最小値」を「最大値」に直した。

### 4.5. その他 (AtanList.h, pari_atan_solve.c)

- BunkaiTrieRev::find(const int[], int) は、判定が逆だった (見つかると NULL を返し、見つからないと end を参照する)。
  これを直した。ただし未使用なので、コメントにしてある (5章)。
- pari_atan_solve.c をテスト用の -DMAIN や -DMAIN_EXT 付きでビルドすると、gcc-15 で型エラーになっていた。
  char ** を const char *const * に渡していたためで、キャストを追加して直した。

## 5. 出力に影響しない変更

- 各ファイルの冒頭に、ライセンス (GPL v2 以降)、作者、最終更新日のコメントを追加した。
- インクルードするファイル名を変えた。
  - two_squares.h を two_squares-64k.h に、two_squares-big.h を two_squares-10m.h にした。
  - PARI-GP/atan_solve.c をカレントディレクトリの atan_solve.c にした。
- PARI のスタックを 1000000 から 10000000 に拡大した (pari_init)。
- コンパイル警告をなくした。
  - readseq() の引数の const を外すキャストを追加した。
  - gp2c の生成コード atan_solve.c を include する部分だけ、#pragma で未使用変数の警告を抑えた。
- 不要なヘッダを整理した。
  - <functional> と <stdbool.h> は使っていないので削除した。
  - <stdlib.h> と <stdexcept> は使っているので明示した。
- printf と fprintf を cout と cerr に統一した。pari_atan_solve.c は C なので対象外である。
- 未使用の関数と宣言をコメントにした。
  - AtanTerm::to_str(char*, char*, int)
  - BunkaiTrieRev::insert(const int[], int, IndexType)
  - BunkaiTrieRev::find の2つ
  - atan_solver2_64bit()
  - extern int *g_plist と extern int g_plist_offset
  - マクロ MAP_TRIE と DEFAULT_GMP_BIT
- 大域変数 g_MAX_UX を g_MAX_U に改名した。
- ClaudeCode が加筆した箇所には、コメントで [ClaudeCode加筆] と記載した。

## 6. 注意点

- 1.5 の枝刈りで飛ばした組み合わせでは、print_l() を呼ばない。
  そのため、修正前なら "ERROR: Overflow : term_count" (MAX_TERM_SIZE 超過) で終了したはずの組み合わせが飛ばされた場合、
  修正後は終了せずに処理を続ける。
  ただし、同梱のデータでは MAX_TERM_SIZE を超える組み合わせは存在しないことを確認した。
- 進捗の行の形式は、修正前の「# checkpoint, ...」から「# progress, ...」に変わった (3.3)。
  この行を処理の再開などに使っていた場合は注意が必要である。

## 2026/12/03 オプション -i を追加 (AtanList.cc)
<!-- [ClaudeCode加筆] 2026/12/03 -->
これまで素因数分解表は標準入力からしか読み込めなかった。オプション -i を追加し、ファイルからも読み込めるようにした。

```
./AtanList [OPTIONS] < 素因数分解表      (従来どおり)
./AtanList [OPTIONS] -i 素因数分解表     (追加)
```

- `-i ファイル名` を指定すると、素因数分解表をそのファイルから読み込む。
- `-i -` は標準入力から読み込む。-i を指定しない場合と同じである。
- ファイルを開けない場合は、次のように表示して終了コード1で終了する。

  `ERROR: cannot open input file: ファイル名: 理由`

  ファイルを開くのはオプションを解析した直後なので、ヘッダ (# 行) を出力する前にエラーになる。
- 指定できるファイルは1つだけである。複数のファイルを読み込ませる場合は、従来どおり cat でつなげて標準入力から渡す。

  `cat nC3_64k-64bit-sort.dat nC3-e2-p32-m65536.dat | ./AtanList ...`

- 実装: オプションの解析後に freopen() で、標準入力を指定のファイルに付け替える。
  読み込み処理の ReadBunkaiMap() は従来どおり stdin から読むので、変更していない。
  -t0 から -t3 までのどの方式でも、AtanList-uint などのどのバイナリでも同じように使える。
- ヘルプに -i の説明と、usage の2行目 (`-i 素因数分解表` を使う形) を追加した (日本語・英語)。
- 出力は、-i でファイルを指定した場合と、同じファイルを標準入力から渡した場合とで完全に一致する。
  次の3通りで確認した。
  - AtanList -m 300 (-t0)
  - AtanList-uint -m 100 -t1
  - AtanList -m 100 -t3

## 2026/12/03 素因数分解表の読み込みを高速化 (AtanListInp.cc, AtanList.cc, AtanList.h)
<!-- [ClaudeCode加筆] 2026/12/03 -->
素因数分解表の読み込み (起動から「# Total reading term = 数字」が表示されるまで) を4〜6倍速くした。
読み込んだ項とその後の探索結果は変わらない。

### 速度 (8コアのマシンで1本ずつ実行)

| データ | オプション | 変更前 | 変更後 | 倍率 |
|---|---|---|---|---|
| 3k-all-10m-e10-un3.dat (全6182万行) | AtanList-big -m 9999973 | 118.3秒 | 20.9秒 | 約5.7倍 |
| 3k-all-1m-e10-un4.dat (全7285万行) | AtanList-big -m 999983 | 99.1秒 | 22.6秒 | 約4.4倍 |
| 3k-all-64k-all.dat (全5810万行) | AtanList -m 65536 | 74.5秒 | 17.5秒 | 約4.3倍 |
| nC3-e256-p32-m65536.dat (分数を含む、1041万行) | AtanList -m 65536 -l 10000 | 9.6秒 | 4.0秒 | 約2.4倍 |

読み込んだ項の数 (Total reading term) は、どのデータでも変更前と同じである。

### 原因と変更内容

gprof で調べた結果、読み込み時間の約半分は、素数からその番号を引く std::map (g_pi2n1_map) の検索だった。
1行の素数ごとに、find と operator[] で2回ずつ検索していた。
-m 9999973 では、map の要素数が約33万になる。

1. **素数の番号を表で直接引く (AtanListInp.cc の pi2n1_index()、pi2n1_build())**

   素数表 a_plist の素数 (5, 13, 17, ...) は、どれも4で割ると1余る。
   そこで、表 G_pi2n1_tbl[t/4] に素数 t の番号を入れておき、1回で引くようにした。
   使用範囲 (-n から -m まで) に無い素数は -1 にしておく。
   - 表の大きさは (-m の値)/4 個の int で、-m 9999973 で約10MB である。
     削除した std::map (約33万要素) より小さい。
   - 4で割って1余らない素数が使用範囲にあった場合は、表を使わず、a_plist の二分探索で求める。
   - g_pi2n1_map は廃止した (定義と宣言はコメントにした)。
     使用範囲の終わりを持つ大域変数 g_plist_size を追加した (AtanList.cc、AtanList.h)。

2. **素数の数が -d を超えた行では、残りの素数の番号を引かない (str_insert_BunkaiMap())**

   異なる素数の数が end_depth (-d) を超えた行は、どのみち捨てる。
   3k-all-64k-all.dat では、約9割の行がこれに当たる。
   そこで、その時点から後の素数の番号の検索を省くようにした。
   - 大きすぎる素数 (UINT_MAX 以上) のエラー検査は、従来どおり行の最後まで続ける。
   - エラーになる素数が見つかったときは、省いた素数に範囲外のものがあったかを調べ直す。
     従来は、範囲外の素数が先に現れればそこで捨てていた (エラー表示なし)。
     調べ直すことで、エラーを表示するかどうかも従来と同じになる。

3. **1行ごとに10KBのバッファを0で埋めるのをやめた (ReadBunkaiMap())**

   `char buf[LINE_BUFFER_SIZE + 1] = "";` は、1行ごとに配列全体 (10001バイト) を0で埋める。
   fgets は読んだ行の後に '\0' を付けるので、これは不要である。
   バッファは関数内の static にし、読めなかった場合の判定用に先頭だけ '\0' にする。

4. **普通の整数は gmp で解析しない (str_to_gmp())**

   修正前は、すべての行で x (と分子 u) を、いったん gmp の有理数として文字列から解析していた。
   UINT64_MAX を超えるかどうかを調べるためである。
   先頭が1〜9で数字だけの19桁以下の文字列なら、必ず1以上 UINT64_MAX 以下になる。
   そこで、その場合は gmp を使わず、従来どおり strtoull で読む。
   それ以外 (20桁以上、先頭が0、数字以外を含むなど) は、従来どおり gmp で処理する。

5. **分母1の項の評価値の計算で gmp を使わない (AtanTerm::calc_log())**

   修正前は、uint64 で持つ項でも、毎回 mpq_class を作って get_d() で double にしていた。
   分母が1の項は、gmp を使わずに同じ値を計算するようにした。
   - mpq/mpz の get_d() は、0方向への切り捨てである。
   - そこで x が 2^53 以上なら、53ビットに入らない下位ビットを0にしてから double に変換する。
     こうすると変換で丸めが起きず、切り捨てと同じ値になる。
   - データ中の x 約2000万個と、乱数の64ビット値約2000万個で、gmp の結果とビット単位で一致することを確認した。
   - 分母が2以上の項は、従来どおり gmp を使う。

6. **行ごとの vector の作り直しをやめた (str_insert_BunkaiMap())**

   素数列 prime_l と符号 signa_l を static にして使い回す。clear() は確保した領域を残す。

7. **入力のバッファを1MBにした (ReadBunkaiMap() の setvbuf)**

### 確認したこと

変更前のバイナリと新しいバイナリで、標準出力と標準エラー出力の md5 を比べた。46通りすべてで一致した。
- データは、同梱のデータ3つ (分数を含む nC3-e256-p32-m65536.dat を含む) と、
  3k-all-64k-all.dat・3k-all-10m-e10-un3.dat の先頭1000万行である。
- オプションは -t0/-t1/-t2/-t3、-z0、-s0/-s1、-g、-n、-e/-f、-L、-d 1〜15、-c を組み合わせた。
- バイナリは AtanList、AtanList-uint、AtanList-big、AtanList-uint-big の4つ全部を使った。

### 残っている待ち時間

-t0 では、「# Total reading term」を表示した後に、探索用の trie を作る処理 (SubsetTrie::build()) が動く。
この処理は今回は変更していない。
3k-all-10m-e10-un3.dat の先頭300万行で約2.4秒かかり、その大半は項を素数列の順に並べるソートである。

## 2026/12/03 オプション -t10 を追加 (AtanList.cc, AtanListInp.cc)
<!-- [ClaudeCode加筆] 2026/12/03 -->
-t0 (デフォルト) は、2026/11/27 の高速化 (1.4、1.5) で、次の2つを使うようになった。
- term の trie (g_subset_trie)
- 組み合わせの枝刈り

過去のプログラムと出力を比べられるように、この2つを使わない方式として -t10 を追加した。

- `-t10` は -t0 と同じ main_loop() を使うが、g_subset_trie を作らない。
  そのため、高速化の前の -t0 と同じ処理になる。
  - 組み合わせは、枝刈りせずにすべて作る (main_loop_fixdepth())。
  - term は、組み合わせの部分集合ごとに g_rev_bunkai_map (std::map) を引いて集める (print_l())。
- 読み込み時には、-t1 と同じく g_rev_bunkai_map を作る。
  そのため、大きなデータでは -t0 よりメモリを多く使う。
- AtanList-uint と AtanList-uint-big でも使える。これらのバイナリでは -t2 と -t3 は使えない。
- -t に指定できる値は 0、1、2、3、10 である。それ以外の値は、従来どおり
  "ERROR: bad range : g_use_trie" と表示して終了コード1で終了する。
- ヘルプの -t の説明を変えた (日本語・英語)。
  - 0 に「高速化のため、termのtrieと枝刈りを使う」を追記した。
  - 10 の説明を追加した。「0と同じ。ただしtermのtrieと枝刈りを使わない」、
    「高速化(2026/11/27)の前の0と同じ処理で、以前の出力との比較用。0より遅く、メモリも多く使う」。

### 確認したこと

-t10 の結果行 (# 以外の行) が、次の2つと一致することを15通りで確認した。
- 新しいバイナリの -t0
- 修正前のプログラム (svn rev.2280 をビルドしたもの) の -t0

試したデータとオプションは次のとおり。
- nC3_64k-64bit-sort.dat: -m 30/1000、-m 300 -z0、-m 200 -d5、-m 300 -s1、-m 500 -n 13、-m 300 -c 3 -d 4、
  -m 500 -l 10000、-m 30 -d 15
- AtanList-uint、AtanList-big、AtanList-uint-big の -m 1000
- 分数を含む nC3-e256-p32-m65536.dat: -m 30 -l 10000 (-z0 と AtanList-uint も)

速度の例: nC3_64k-64bit-sort.dat -m 2000 で、-t0 は0.39秒、-t10 は13.5秒だった。

## 2026/12/03 -t0 の trie の作成 (SubsetTrie::build()) を高速化 (AtanList.h)
<!-- [ClaudeCode加筆] 2026/12/03 -->
-t0 では、素因数分解表を読み込んだ後 (「# Total reading term」を表示した後) に、探索用の trie を作る。
この処理 SubsetTrie::build() を約5倍速くした。作られる trie の内容は、変更前と完全に同じである。

### 速度 (読み込みと trie の作成の合計。探索を始める直前まで)

| データ | オプション | 変更前 | 変更後 | 最大メモリ (前 → 後) |
|---|---|---|---|---|
| 3k-all-10m-e10-un3.dat (全体、2452万項) | AtanList-big -m 9999973 | 49.9秒 | 26.4秒 | 3.11GB → 3.04GB |
| 3k-all-10m-e10-un3.dat (先頭1000万行) | AtanList-big -m 9999973 | 13.95秒 | 5.32秒 | 1269MB → 1276MB |
| nC3-e256-p32-m65536.dat (分数を含む) | AtanList -m 65536 -l 10000 | 14.12秒 | 6.05秒 | 1182MB → 1187MB |
| 3k-all-64k-all.dat (先頭1000万行) | AtanList -m 65536 | 2.45秒 | 2.07秒 | 147MB → 149MB |

全データでは、読み込みが約21秒なので、trie の作成は約29秒から約5秒になった。
trie の作成だけを比べると、3k-all-10m-e10-un3.dat の先頭1000万行で 10.96秒 → 2.51秒 (約4.4倍) だった。

### 変更内容

変更前の build() は、次の2つの処理が遅かった。
- 全 term を素数列の辞書順に比較ソートする (std::sort)。
- 段ごとに、全 term をソート順に走査する。

どちらも、term の素数列 (ChunkVector) をメモリ上の離れた場所から読むので、キャッシュミスが多かった。

変更後は、段 L ごとに、L 番目の素数をキーにして並べる。
- 段1: 全 term を1番目の素数で計数ソートする。term を番号順に読むので、メモリを先頭から順に読む。
- 段 L (L>=2): 段 L-1 の並びから、段 L-1 で終わる term を除く。残りは親ノードの順に並んでいる。
  親が同じ範囲の中だけを、(L 番目の素数, term 番号) でソートする。
- 並びと同じ順番で、次の4つの作業用配列を持つ。
  - term 番号
  - 親ノード (ノードを作った後は、その段のノードに書き換える)
  - L 番目の素数
  - その段で終わる term かどうか
  ノードを作るループでは、これらを順に読むだけで済む。
- ノードは並びの順に作る。(親, 素数) が変わったところで、新しいノードにする。
  そのため、ノード番号の付け方 (深さ順、同じ深さでは素数列の辞書順) は変更前と同じになる。
- term_list (ノードごとの term) は、ノードを作る順に、そのノードで終わる term を追加して作る。
  ノード番号順で、同じノードの中は term 番号順なので、変更前と同じ内容になる。
- child_begin (子の範囲) は、ノードを作りながら親の最初の子を記録し、子の無いノードは後ろから埋める。
- 変更前の作業用配列 tn (term → ノード)、parent 配列、lower_bound による検索は不要になった。

### 確認したこと

- **trie の比較:** 変更前と変更後の build() で同じデータから trie を作り、全配列のハッシュを比べた。
  比べた配列は node_prime、child_begin、term_begin、term_list、top_off、top_list である。
  7通りすべてで一致した。
  - データ: 同梱の2つ、3k-all-64k-all.dat と 3k-all-10m-e10-un3.dat の先頭1000万行
  - 素数列の最大の長さ: 2、4、15
- **プログラム全体の比較:** 変更前のバイナリと、標準出力と標準エラー出力の md5 を比べた。
  前回と同じ46通り (4種類のバイナリ、-t0〜-t3、各オプション、分数を含むデータ、大きなデータ) で、すべて一致した。

## 2026/12/03 ERROR メッセージ (r2321/r2322) の細かい修正 [ClaudeCode加筆]

r2321/r2322 でユーザーが ERROR メッセージを書き換えた。その確認で見つかった、文面と表示の小さな誤りを直した。
探索の結果は変わらない。

- AtanList.cc: `-T` の help
  - 日本語の行は、新しい ERROR の文面を説明文と同じ行に入れていたため、40文字を超えていた。
  - 英語の行は旧メッセージ "ERROR: G_trie_next overflow" のままだった。
  - 日本語・英語とも、説明の行 (「次のERRORが出たら増やす。」/ "Increase it if the following error is shown:") と、
    メッセージの行 ("ERROR: Please increase the value of the -T argument.") の2行に分けた。
    メッセージはコマンドが出力する文字列なので、日本語の help でも翻訳しない。英文なので1行80文字以内に収まる。
- AtanList.cc: `ERROR(internal): ovwrflow UINT_BP_BASE` の誤記を `overflow` に直した。
- AtanListOut.cc: -t3 の `ERROR: Please increase the value of the -T argument. current size : {}`
  - 旧版は `G_trie_next_count` (表のうち使った数) を表示していた。
    "current size" なので、表の大きさ `g_trie_next_size` (-T の値) を表示するように直した。
  - 改行の前の余分な空白を削除した。
- AtanListInp.cc: `ERROR(internal): too short ts_list. ...` の末尾に改行がなかったので追加した。
- AtanListInp.cc: `ERROR: over depth. MAX_DEPTH{}` は `MAX_DEPTH15` と表示されていた。
  `MAX_DEPTH = {}` に直した。

なお、r2322 では `-m` (最大の素数) と `-n` (最小の素数) の判定が `max <= min` から `max < min` に変わっている。
このため、`-m 13 -n 13` のように同じ値を指定しても、その素数1つで探索するようになった。この判定は変更していない。

## 2026/12/03 AtanList-uint で -t2/-t3 をオプションの判定でエラーにする (AtanList.cc) [ClaudeCode加筆]

AtanList-uint と AtanList-uint-big (UINT_BUNKAI_PRIME) には、-t2 と -t3 の処理 (main_loop_trie, main_loop_trie2) がない。
help にも 2 と 3 は表示されない。

旧版では、オプションの判定 (`case 't':`) は 0〜3 と 10 を受け付けていた。
そのため AtanList-uint で -t2/-t3 を指定すると、素因数分解表を最後まで読み込んだ後に
`ERROR(internal): bad g_use_trie.` を出して終了していた。
これは利用者の指定の誤りなのに、内部エラーと表示されていた。
また、巨大な表を読み終わるまでエラーが出なかった。

変更後は、`#ifdef UINT_BUNKAI_PRIME` のときだけ、オプションの判定で -t2/-t3 を
`ERROR: The -t argument is being used incorrectly.` として終了する (終了コード 1)。
この文面は、範囲外の -t の値のときと同じ。
AtanList と AtanList-big の動作は変わらない。
main_loop の前にある `ERROR(internal): bad g_use_trie.` の判定は、念のため残した。

## 2026/12/03 ERROR(internal) の2行目に発生場所を表示 (AtanList.h, AtanList.cc, AtanListInp.cc, AtanListOut.cc) [ClaudeCode加筆]

`ERROR(internal)` は、利用者の指定や入力の誤りではなく、プログラムの不具合を表す。
デバッグしやすいように、メッセージの次の行に、発生したファイル名・行数・関数名を表示するようにした。

形式:
```
ERROR(internal): (これまでどおりのメッセージ)
ERROR(internal): ファイル名:行数:関数名()
```
例: `ERROR(internal): AtanListOut.cc:290:print_l()`

- AtanList.h に、マクロ `ERROR_INTERNAL_WHERE()` を追加した。
  - `cerr` に `"ERROR(internal): " << ファイル名 << ":" << __LINE__ << ":" << __func__ << "()"` と改行を出す。
  - マクロなので、`__LINE__` と `__func__` は呼び出した場所の値になる。
  - ファイル名には gcc 12 以降の固有機能 `__FILE_NAME__` を使う。ディレクトリを除いたファイル名だけになる。
    `__FILE_NAME__` が無いコンパイラでは `__FILE__` を使う。
  - `__func__` は関数名だけで、クラス名や引数は含まない。
- `ERROR(internal)` を出して `exit(1)` する全14か所で、`exit(1)` の直前にこのマクロを呼ぶようにした。
  - AtanList.cc: 2か所 (UINT_BP_BASE の overflow、bad g_use_trie)
  - AtanListInp.cc: 7か所 (数学的なエラー、prime_l.size()、sign list overflow、Negative Number、maybe bug、too short ts_list、Stream Error)
  - AtanListOut.cc: 5か所 (bad solver 3か所、Overflow : term_count 2か所)
- 複数の cerr を続けて1行のメッセージを作る箇所 (AtanListInp.cc の数学的なエラー) は、その行の最後の endl の後で呼ぶ。
- 終了コードや、エラーにならないときの動作は変わらない。

## 2026/12/03 ERROR(internal) の数学的なエラーの表示に空白を追加 (AtanListInp.cc) [ClaudeCode加筆]

AtanListInp.cc の `ERROR(internal): Likely a bug. A mathematical error is occurring.` は、
後に続く `signa_l = ...` との間に空白がなかった。そのため `...is occurring.signa_l = ...` とつながって表示されていた。
文字列の末尾に空白を1つ追加し、`...is occurring. signa_l = ...` と表示するようにした。

## 2026/12/04 引数の解析を getopt_long に変更し、--input-file を追加 (AtanList.cc) [ClaudeCode加筆]

- 引数の解析を `getopt()` から `getopt_long()` に変えた。`#include <getopt.h>` を追加した。
  - 短いオプションの文字列 `"n:m:c:d:e:f:l:L:s:z:w:t:T:ghi:"` は変えていない。
  - 長いオプションの表 `long_options[]` に、`{"input-file", required_argument, NULL, 'i'}` だけを入れた。
    `--input-file` は `-i` と同じ文字 `'i'` を返すので、`switch` の `case 'i':` をそのまま使う。
- `--input-file` は、次のどの書き方でも使える (getopt_long の仕様)。
  - `--input-file ファイル名`
  - `--input-file=ファイル名`
  - `--input ファイル名` のような、ほかと区別できる省略形
  - `-i` と同じく、`-` を指定すると標準入力から読み込む。
- 不正なオプションと引数の不足のときの動作は、これまでと同じ。
  getopt_long が自分のメッセージ (例: `option '--input-file' requires an argument`) を出した後、
  `ERROR: bad option ?` と usage を標準エラーに出して終了コード 1 で終わる。
- help の usage に `--input-file` の使い方の行を追加した。オプションの説明は
  `-i file, --input-file file` の行の下に、日本語・英語とも説明を続けて書く形にした。

## 2026/12/04 help の表示を関数 help() に分ける (AtanList.cc) [ClaudeCode加筆]

main() の引数の解析 (`case 'h':` / `default:`) の中に、usage を表示する約180行が直接書かれていて、main() が長くなっていた。
この表示部分を、新しい関数 `static void help(ostream &uout, const char *prog, int psize)` に移した。

- 引数
  - `uout`: 出力先。-h のときは cout、不正なオプションのときは cerr。
  - `prog`: argv[0]。usage の行に表示する。
  - `psize`: 素数表 a_plist の大きさ。-m と -n の「最大」の値 (a_plist[psize - 1]) の表示に使う。
    引数の解析中は psize はまだ -m で小さくされていないので、これまでと同じ値になる。
- help() は表示だけを行う。次の処理は、これまでどおり main() の `case 'h':` / `default:` に残した。
  - 出力先の選択
  - 不正なオプションのときの `ERROR: bad option` の表示
  - `exit` (-h は EXIT_SUCCESS、不正なオプションは EXIT_FAILURE)
- help() は usage_in_japanese() の後、main() の前に置いた。
  中の文面とロケールによる日本語/英語の切り替え (`U(日本語, 英語)`) は変えていない。インデントだけを関数に合わせた。

## 2026/12/04 オプション -o / --output-file を追加 (AtanList.cc) [ClaudeCode加筆]

標準出力に出していた内容 (探索結果、# で始まるコメント行、-g の PARI/GP のコード、SIGUSR2 の進行状況) を、
ファイルに書き込めるようにした。標準エラーに出すエラーメッセージは、これまでどおり標準エラーに出す。

- 指定方法 (-i / --input-file と同じ形)
  - `-o ファイル名`
  - `--output-file ファイル名`、`--output-file=ファイル名`、`--output ファイル名` のような省略形
  - `-` を指定すると標準出力に書き込む (指定しないときと同じ)。
- 実装
  - 短いオプションの文字列に `o:` を追加し、long_options[] に `{"output-file", required_argument, NULL, 'o'}` を追加した。
    `case 'o':` でファイル名を変数 `output_file` に保存する。
  - 引数の解析の後で `freopen(output_file, "w", stdout)` を呼び、標準出力をそのファイルに付け替える。
    main() の最初で `ios::sync_with_stdio()` を呼んでいて cout は stdio と同期しているので、cout の出力もこのファイルに書かれる。
    PARI の出力も stdout に書かれるので同じ。
  - ファイルが既にあれば上書きする (追記ではない)。
  - 開けないときは `ERROR: cannot open output file: ファイル名: 理由` を標準エラーに出し、終了コード 1 で終わる。
  - 出力ファイルは入力ファイル (-i) を開いた後に開く。
    入力ファイルが開けないときは、出力ファイルを作らず、既にあるファイルを消すこともない。
- 入力と同じファイルを指定したときの保護
  - 素因数分解表と同じファイルを出力先にすると、"w" で開いた時点で中身が消え、表を読めなくなる。
    巨大な表を失わないように、この場合はエラーにした。
  - 判定方法: 標準入力を `fstat()` で調べ、通常ファイルで、出力ファイル名を `stat()` したものと
    デバイス番号と i ノード番号が同じなら、`ERROR: output file is the same as input file: ファイル名` を出して終了コード 1 で終わる。
    標準入力で調べるので、`-i` で指定した場合も `<` でリダイレクトした場合も判定できる。
    シンボリックリンクや別名のパスでも、同じファイルなら判定できる。
  - 通常ファイルのときだけ判定するので、`< /dev/null` と `-o /dev/null` のような組み合わせはエラーにしない。
- help に `-o file, --output-file file` の説明を、日本語と英語で追加した。

## 2026/12/04 日本語の help の "default" を "デフォルト" に統一 (AtanList.cc) [ClaudeCode加筆]

日本語の help では、「デフォルト:」と書いたオプションと「(default)」と書いたオプションが混在していた。
日本語の help だけ「デフォルト」に統一した。英語の help は変えていない。

- -s の 2、-z の 1、-t の 0: 「(default)」→「(デフォルト)」
- -w: 「…コストの重み(default 1.5)」は、置き換えると40文字を超える。
  ほかのオプション (-c, -d, -m など) と同じく、次の行に「デフォルト:1.5」と書く形にした。
- -T (AtanList-uint 以外): 「…内部表の大きさ。(default: 100000)」も同じ理由で、次の行に「デフォルト:100000」と書く形にした。
  英語版は「(default: 100000)」のまま。値の後の文字を `U("\n", ")\n")` で切り替えている。
- -g の実行例の `default(realbitprecision,64)` は PARI/GP の関数名なので変えていない。
- help() の中の `#ifndef UINT_BUNKAI_PRIME` / `#endif` は、help() に分けたときに字下げされていた。
  ほかのプリプロセッサ指令と同じく行頭に戻した (動作は変わらない)。

## 2026/12/04 素数表をファイルから読むオプション -p / --prime-table を追加 (AtanList.cc, AtanListInp.cc, AtanListOut.cc, AtanList.h, pari_atan_solve.c, Makefile) [ClaudeCode加筆]

### 目的
AtanList-big と AtanList-uint-big は、4n+1 型の素数の表 plist-10m.h (最大の素数 10000000 以下) と、
その素数を a^2+b^2 に分解した表 two_squares-10m.h をヘッダとして組み込んでいた。
これを、実行時にファイルで与えるようにした。

### ファイルの形式
CSV で、1行に「素数,a,b」を書く。サンプルは two_squares_tb-64k.dat と two_squares_tb-10m.dat (two_squares_tb.gp で作る)。
```
5,2,1
13,3,2
17,4,1
```
- 素数 = a^2 + b^2、a > b > 0。
- 素数は 4n+1 型で、昇順 (重複なし)。最大 2^32-1。
- 空行と、# で始まる行は読み飛ばす。数の前後の空白と、行末の CR (Windows の改行) は許す。

### オプション
- `-p ファイル名`、`--prime-table ファイル名` (`--prime-table=ファイル名`、省略形 `--prime` も可)。
- AtanList-big / AtanList-uint-big: 10m の表は組み込まない。`-p` は必須。
  指定しないと `ERROR: The prime table file is required. Use -p file (--prime-table file).` を出して終了コード 1 で終わる。
- AtanList / AtanList-uint: これまでどおり 64k の表 (plist-64k.h, two_squares-64k.h) を組み込む。
  `-p` を指定すれば、そのファイルの表を使う (big 版と同じく 10m の表も使える)。
- big 版はバイナリが小さくなり、10m のヘッダのコンパイルも不要になった。

### 読み込み (AtanListInp.cc の LoadPrimeTable())
要素数が分からないと配列を確保できないので、2パスで読む。
1. 1パス目: データ行 (空行と # の行以外) を数える。
2. その数で配列 (vector) を確保する。
3. 2パス目: `rewind()` で先頭に戻り、各行を読んで検査し、配列に入れる。

2パス目で先頭に戻るので、ファイルは通常のファイルでなければならない。標準入力やディレクトリはエラーにする。

検査とエラー (どれも `ERROR: ...` を標準エラーに出して終了コード 1):
- 開けない: `ERROR: cannot open prime table file: ファイル名: 理由`
- 通常のファイルでない: `ERROR: prime table file must be a regular file: ファイル名`
- 「数,数,数」の形でない、数が 2^32-1 を超える:
  `ERROR: Bad format in prime table: ファイル名:行番号: the line must be "prime,a,b" (prime <= 2^32-1): 行`
- 素数 ≠ a^2+b^2、a > b > 0 でない、4で割って1余らない:
  `ERROR: Bad format in prime table: ファイル名:行番号: prime = a^2 + b^2, a > b > 0, prime % 4 == 1 are required: 行`
- 昇順でない: `ERROR: Bad format in prime table: ファイル名:行番号: primes must be in ascending order: 行`
- データが無い、行が長すぎる (255文字以上)、行数が多すぎる (INT_MAX 超)。
- 1パス目と2パス目で行数が違う (読み込み中にファイルが変わった)。
素数かどうかは検査しない (大きな表では時間がかかるため)。

### 内部の変更
- 素数表 `a_plist` を `const int a_plist[]` (配列) から `const uint32_t *a_plist` (ポインタ) にした。
  実体は AtanListInp.cc の `vector<uint32_t>`。素数の個数は新しい変数 `g_plist_total`。
  a, b の表 `ts_list` も AtanListInp.cc の vector を指すポインタにした。
- 組み込みの 64k の表は、`UseBuiltinPrimeTable()` で vector にコピーする (3257個なので一瞬)。
  ヘッダの配列名 `a_plist` / `ts_list` は、ポインタになった `a_plist` / `ts_list` と重なる。
  そこで Makefile のヘッダを作るルールを変え、配列を `static const uint32_t G_builtin_plist[]` /
  `static const uint32_t G_builtin_ts_list[][2]` として作るようにした。plist-64k.h, two_squares-64k.h と、
  使わなくなった plist-10m.h, two_squares-10m.h も作り直した (変わったのは1行目だけ)。
  AtanListInp.cc はヘッダをそのまま #include する (以前の `static const` の前置きは不要になった)。
- 素数は最大 2^32-1 で int に入らないので、素数の値を持つ配列を uint32_t にした。
  - pari_atan_solve.c の `gen_prime_list()` と `atan_solver0/1/2_*()` の引数 `a_prime_list` を `const uint32_t` にし、
    PARI への変換を `stoi()` から `utoi()` にした。AtanList.h の宣言も同じ。テスト用の main (-DMAIN, -DMAIN_EXT) の配列も同じ。
  - AtanListOut.cc の `gen_sign_list()`, `pari_gp_offload_print()`, `atan_solve_wap()`, `G_print_l_prime_list`, `conv_list` を uint32_t にした。
    素数を出す `snprintf` の `%d` を `%u` にした。
  - 素数の番号 (a_plist の位置) は、これまでどおり int。
- main() (AtanList.cc)
  - `-m`, `-n` の値は int64_t にし、`atoi()` を `strtoll()` に変えた。
  - これまで `-m`, `-n` の値は引数の解析中に素数表の範囲に収めていた。big 版は引数の解析が終わるまで素数表が無いので、
    素数表を読んだ後に収めるようにした。`-n` を指定しないときは素数表の最小の素数。結果はこれまでと同じ。
  - `max < min` の検査は、範囲に収めた後に行う (これまでと同じ値で比べる)。
  - 素数表を読む順番: 引数の解析 → 素数表 (-p) → -m/-n の範囲 → 入力ファイル (-i) → 出力ファイル (-o)。
  - `-m` で使う範囲を決めるループの終了条件を `a_plist[i] != 0` から `i < psize` にした。表の最後に 0 は無いため
    (これまでも、-m の値は表の最大以下なので、0 に達する前に終わっていた)。
  - `-o` で、素数表 (-p) と同じファイルを指定したときもエラーにした (上書きすると表が消えるため)。
    `ERROR: output file is the same as prime table file: ファイル名`
- AtanListInp.cc の `pi2n1_build()`: 素数を4で割った値で引く表 G_pi2n1_tbl は、素数が 2^32-1 まであると最大 4GB になる。
  表が 2^26 要素 (256MB、最大の素数が約2.7億) を超えるときは表を作らず、二分探索で求める。
  `pi2n1_index()` の二分探索も uint32_t にした。
- `ReadBunkaiMap()` の ts_list の大きさの検査は `g_plist_total` を使う。
- help に `-p file, --prime-table file` の説明を日本語と英語で追加した。
  big 版では、`-m`, `-n` の最大と `-n` のデフォルトを、値の代わりに「素数表の最大の素数」などと表示する
  (help を表示する時点では素数表を読んでいないため)。
- Makefile: `ATAN_HDRS` から two_squares-10m.h と plist-10m.h を外した。生成のルールは残した (配列名は上記のとおり変更)。

## 2026/12/04 Makefile の two_squares_tb-*.dat の作り方を修正 [ClaudeCode加筆]

two_squares_tb-64k.dat と two_squares_tb-10m.dat のルールは、gp の出力を `>> $@` (追記) で書いていた。
two_squares_tb.gp を更新して作り直すと、既存の内容の後ろに同じ表が追記され、素数が昇順でなくなる。
そのため、-p で読むと `primes must be in ascending order` のエラーになっていた。
`> $@` (上書き) に変更した。

## 2026/12/04 term の数と SubsetTrie の素数列の位置があふれるときの検査 (AtanListInp.cc, AtanList.h) [ClaudeCode加筆]

暗黙の型変換を調べた結果 (-Wconversion -Wsign-conversion)、値があふれるおそれのある2か所を直した。
今のデータでは起きない (結果は変わらない)。

- AtanListInp.cc (str_insert_BunkaiMap): term の番号 `IndexType ux_index = g_atanux_map.size() - 1;` は
  size_t から int (IndexType) への変換で、term が 2^31-1 個を超えると負の値になっていた (検査が無かった)。
  追加する前に `g_atanux_map.size() > INT_MAX` を調べ、超えるなら
  `ERROR: Too many terms. The maximum number of terms is 2147483647.` を出して終了コード 1 で終わる。
- AtanList.h (SubsetTrie::add_term): term の素数列の位置 `tp_off` は uint32_t。
  以前は素数列を tp_pool に追加した後で `tp_pool.size() >= UINT32_MAX` を調べていたため、
  検査の前に 2^32 以上の値が tp_off に入る (上位が切り捨てられる) ことがあった。
  その値を使う前に終了していたので実害は無いが、追加する前に、ブロック境界の詰め物を含めた終わりの位置で調べるようにした。
  しきい値とエラーメッセージ (`ERROR: SubsetTrie overflow (tp_pool)`) は以前と同じ。
  ブロック境界の詰め物は、`while(tp_pool.size() & 0xffff)` から、先に計算した開始位置まで詰める形にした (結果は同じ)。

## 2026/12/04 AtanList-big と AtanList-uint-big を廃止 (Makefile, AtanList.h, AtanList.cc, AtanListInp.cc, README.md, README_en.md, .gitignore) [ClaudeCode加筆]

-p (--prime-table) で素数表をファイルから読めるようになり、AtanList と AtanList-uint でも 10m などの大きな素数表を使える。
そのため、10m の表を使うために別に作っていた AtanList-big と AtanList-uint-big を廃止し、関連するマクロとコードを削除した。

- Makefile
  - `ALL` を `AtanList AtanList-uint` にし、AtanList-big, AtanList-uint-big のルールを削除した。
    big 版だけに付けていた `-DEXT_SEARCH -DBIG_PLIST_TABLE` も無くなった (EXT_SEARCH はソースのどこでも使われていなかった)。
  - plist-10m.h と two_squares-10m.h を作るルールを削除し、この2つのファイルを svn delete した。
    10m の素数表は two_squares_tb-10m.dat (make two_squares_tb-10m.dat で作れる) を -p で読む。
- AtanList.h: `MAX_TERM_SIZE` (最終段階の term の組み合わせのバッファの大きさ) は、BIG_PLIST_TABLE のとき 30000、
  それ以外は 10000 だった。-p で 10m の表を使っても以前の big 版と同じ上限になるように、30000 に統一した。
  このため、以前の AtanList, AtanList-uint で `ERROR: Overflow term_count` (または `ERROR(internal): Overflow : term_count`) に
  なっていた組み合わせは、30000 までなら処理されるようになった。上限に達しない探索の結果は変わらない。
  G_Term_Bitmap_list などの静的な配列は大きくなる。
- AtanListInp.cc: `#ifndef BIG_PLIST_TABLE` を削除し、組み込みの 64k の表を常に取り込む。
  `UseBuiltinPrimeTable()` は組み込みの表が必ずあるので、戻り値を bool から void にした (AtanList.h の宣言も)。
- AtanList.cc
  - help の、素数表がまだ無いとき (big 版) の表示 (「素数表の最大の素数」など、-p の「このプログラムでは必須」) を削除した。
  - 素数表が無いときの `ERROR: The prime table file is required. ...` を削除した (組み込みの表が必ずあるため)。
- .gitignore: AtanList-big, AtanList-uint-big, plist-10m.h, two_squares-10m.h の行を削除した。
- README.md, README_en.md: make で作られるのを2つにし、big 版の説明を、-p で大きな素数表を与える説明に置き換えた。

## 2026/12/04 help の -m / -n に、-p を指定した場合の注意を追加 (AtanList.cc) [ClaudeCode加筆]

help の -m と -n に表示する「最大」(と -n のデフォルト) は、組み込みの 64k の表の値 (65521, 5) である。
-p で素数表を指定すると、これらは指定した素数表の最大・最小の素数になる。
そのことが分かるように、-m と -n の説明の下に次の行を追加した。
- 日本語: 「素数表を-pで指定した場合は、素数表に依存する。」
- 英語: "If a prime table is given with -p, these depend on the table."

## 2026/12/04 Makefile の all に素数表 two_squares_tb-*.dat を追加 [ClaudeCode加筆]

-p (--prime-table) で読む素数表 two_squares_tb-64k.dat と two_squares_tb-10m.dat を、変数 `PRIME_TABLES` にまとめ、
`all` の依存に加えた (`all: $(ALL) $(PRIME_TABLES)`)。
- ファイルが無いとき、または two_squares_tb.gp の方が新しいときだけ、gp で作り直す (gp が必要)。
  svn に入っているので、通常の make all では作り直さない。
- 作るのに時間がかかり、svn にも入っているので、`clean` では消さない。

## 2026/12/04 cerr の endl を "\n" に置き換え (AtanList.h, AtanList.cc, AtanListInp.cc, AtanListOut.cc) [ClaudeCode加筆]

標準エラー (cerr) に出す文の `<< endl` (`std::endl` を含む) を `<< "\n"` に置き換えた (48か所)。
複数行に分けて書いた cerr の文 (-i, -o のファイルが開けないとき) の2行目の endl、
マクロ ERROR_INTERNAL_WHERE() の std::endl、コメントにした cerr の行 (AtanListInp.cc) も含む。
cout に出す文の endl は変えていない。

出力への影響は無い。
- endl は「改行 + flush」だが、cerr は unitbuf (出力のたびに flush する) なので、"\n" でも出力のたびに flush される。
- cerr は cout に tie されているので、cerr に出す前に cout が flush されるのも以前と同じ。
  標準出力と標準エラーを同じ所に出したときの順番も変わらない。

## 2026/12/04 sigaction のエラーに改行を追加 (AtanList.cc) [ClaudeCode加筆]

SIGUSR1, SIGUSR2 のシグナルハンドラの登録に失敗したときの `ERROR(internal): Cannot work sigaction` (2か所) は、
末尾に改行が無く、続く ERROR_INTERNAL_WHERE() の「ERROR(internal): ファイル名:行数:関数名()」と同じ行につながっていた。
末尾に "\n" を追加した。

## 2026/12/04 main() の cout を format に書き換え、endl を改行に (AtanList.cc) [ClaudeCode加筆]

main() で標準出力に出すヘッダ行 (`# max prime = ...` から `# flag_zero... = ...`、-g のときの説明、`# Reading term list`) と
最後の `#EOF atan_solve_call_count=...` を、`cout << g_cmt << "..." << 値 << endl;` から
`cout << format("{} ... {}\n", g_cmt, 値);` に書き換えた。endl は "\n" にした。コメントの cout の行の endl も "\n" にした。

- double の値 (log limit (inp), log limit (out), non inv weight) は `{:g}` にした。
  ostream の既定の表示は printf の %g (有効数字6桁) と同じで、format の `{}` (最短で正確な表示) とは違う
  (例: 12345678 は ostream では 1.23457e+07、`{}` では 12345678) ため。これで表示は以前と同じ。
- endl をやめたので、ヘッダ行を出すたびの flush は無くなった。
  ヘッダ行の最後の `# Reading term list` の後に、以前からある `cout.flush()` で書き出すので、
  時間のかかる素因数分解表の読み込みの前にヘッダ行が出るのは以前と同じ。
  最後の `#EOF ...` は、プログラムの終了時に書き出される。

## 2026/12/04 cout / cerr の出力を format に書き換え (AtanList.cc, AtanListInp.cc, AtanListOut.cc, AtanList.h) [ClaudeCode加筆]

`<<` で文字列と値を交互につなぐより、`format()` の方が短く書ける出力を書き換えた。出力の内容は変わらない。
値が1つだけで、後ろが改行だけの文 (`cerr << "..." << buf << "\n";` など) は format にしても短くならないので変えていない。
help() の `U(日本語, 英語)` を使う行も変えていない。

- AtanListInp.cc
  - 素数表 (-p) のエラー: `cannot open prime table file`, `too long line`, `no data`, `too many lines`, 各行の形式のエラー3つ。
    2行に分けていた文は format で1つにした。
  - 数学的なエラー (ERROR(internal)) の `, x/u=x/u` (uint64 のとき)。gmp のとき (mpq_class) は format が使えないのでそのまま。
- AtanList.cc: -i, -o のファイルが開けないときのエラー (2行に分けていた文を1行に)。
- AtanList.h: マクロ ERROR_INTERNAL_WHERE() を `std::format("ERROR(internal): {}:{}:{}()\n", ファイル名, __LINE__, __func__)` に。
- AtanListOut.cc
  - デバッグ用の `*DEPTH=` の行。
  - kill -USR2 の進行状況の行の後半: -t1 の ` depth=..., term_count=...`。
    -t2, -t3 は ` print_l_counter=...`, `, trie_skip_counter=...`, `, depth=...` 以下を出す3つの cout を1つの format にした。

`# Total reading term = ...` と `# trie_next_size = ...` は、endl (flush) を残すため format にすると長くなるので変えていない。

## 2026/12/04 C++20 の規格に合わせた修正 (AtanListOut.cc, AtanList.cc) [ClaudeCode加筆]

C++20 の仕様から外れたコードの調査 (LOG.txt 参照) で見つかったもののうち、次の2つを直した。動作と出力は変わらない。

- AtanListOut.cc: マクロ CAL_BITMAP の中の一時変数の名前を `__t1`, `__t2`, `__t3`, `__CB` から
  `cb_t1_`, `cb_t2_`, `cb_t3_`, `cb_CB_` に変更した。
  C++ では `__` (下線2つ) を含む名前や、`_` + 大文字で始まる名前は処理系 (コンパイラと標準ライブラリ) のために
  予約されていて、プログラムで使うと規格上は未定義動作になる ([lex.name])。
  gcc では問題は起きていなかったが、処理系のマクロや組み込みの名前と重なる可能性をなくすため。
  新しい名前がプログラムのほかの場所で使われていないことを確認した。
  なお、マクロの使い方 (引数 BB, BB1, BB2 と、計算の内容) は変えていない。
- AtanList.cc: main() のオプション解析で、`getopt_long()` の戻り値を `EOF` と比べていたのを `-1` と比べるように変更した。
  getopt / getopt_long はすべてのオプションを読み終えると -1 を返すと定められている (POSIX, glibc のマニュアル)。
  EOF は `<stdio.h>` の入出力用のマクロで、値は負の int としか定められていない。
  glibc を含むほとんどの環境では EOF は -1 なので、これまでも正しく動いていたが、仕様どおりの値と比べるようにした。

## 2026/12/04 macOS 対応 (AtanListInp.cc, AtanList.h, Makefile) [ClaudeCode加筆]

macOS (clang, libc++, Homebrew の gmp と pari) でビルドできるように、問題になりそうな箇所を直した。
実際の Mac では試していない。Linux での動作と出力は変わらない。

### uint64_t と gmpxx (AtanListInp.cc, AtanList.h)
Linux では uint64_t は unsigned long だが、macOS では unsigned long long である。
gmpxx (GMP の C++ インターフェース) には long long との演算子が無いため、
mpz_class / mpq_class と uint64_t の演算が「あいまいな呼び出し」になり、コンパイルエラーになる。
該当する2か所で、値を unsigned long に変換するようにした (AtanListInp.cc の別の箇所で既にしている方法と同じ)。
- `str_to_gmp()`: `g > UINT64_MAX` → `g > (unsigned long)UINT64_MAX`
- `str_insert_BunkaiMap()`: `gmp_x/list[1]` → `gmp_x/(unsigned long)list[1]`
uint64_t を unsigned long long にしたコピーをコンパイルして、エラーになるのがこの2か所だけであることを確かめた。

unsigned long が64ビットでない環境 (Windows など) では値が切り捨てられるので、AtanList.h に
`static_assert(sizeof(unsigned long) == sizeof(uint64_t), ...)` を入れ、コンパイル時に止めるようにした。

### Makefile
- `LDLIBS` から `-lstdc++` を削除した。macOS の clang には libstdc++ が無く、リンクでエラーになる。
  C++ の標準ライブラリは $(CXX) (g++, clang++) が自動でリンクするので、Linux でも不要。
- macOS (`uname -s` が Darwin) で `brew` があるときは、`brew --prefix` の include と lib を
  `CPPFLAGS += -I...`, `LDFLAGS += -L...` に追加する。Apple Silicon では /opt/homebrew、Intel では /usr/local。
  そのために新しい変数 `CPPFLAGS` を作り、コンパイルのルール (pari_atan_solve.o, pari_atan_solve, pari_atan_solve_u,
  AtanList, AtanList-uint) に加えた。Linux では空なので、コマンドは以前と同じ。
- plist-64k.h, two_squares-64k.h を作るルールの `sed -i '$ s/,$//' file` は、macOS (BSD) の sed では
  `-i` の書き方が違うため失敗する。`sed '$ s/,$//' file > file.tmp && mv file.tmp file` に変えた。

### 注意
- std::format を使っているので、Xcode 15 以降の clang (libc++) が必要。小数の `{:g}` には macOS 13.3 以降が必要なはず。

## 2026/12/04 README.md に macOS の説明を追加 [ClaudeCode加筆]

「2. コンパイルの方法」に「2.3. macOSの場合」を追加した。Mac 実機では確認していない参考情報である。
- Xcode Command Line Tools (`xcode-select --install`) で make と clang を入れる。std::format のため Xcode 15 以降、
  小数の std::format のため macOS 13.3 以降が必要な場合があると書いた。
- Homebrew で `brew install gmp pari gp2c` を入れる。gmp は libgmp/libgmpxx、pari は libpari と gp コマンド、
  gp2c は atan_solve.gp を C に変換するコマンドとして使う。
- Makefile が Darwin のとき `brew --prefix` の include/lib を自動で追加することを説明した。
- Homebrew の gcc を使う場合の例として `make CC=gcc-15 CXX=g++-15` を書いた。
- mdview (snap) は macOS に無いので、Markdown を表示できるエディタなどを使うよう書いた。
- 「開発環境は Ubuntu 26.04 LTS です。」の文に、macOS は 2.3 を参照 (未確認) と追記した。
README_en.md は変更していない。

## 2026/12/04 README.md の macOS の対象を変更 [ClaudeCode加筆]

macOS の対象を「macOS 27 以降の Apple Silicon (arm64) 機」に限定し、Intel Mac は対象外と明記した。
- 「Xcode 15 以降の clang が必要」「浮動小数点数の std::format には macOS 13.3 以降が必要な場合がある」という注意は、
  macOS 27 以降なら満たされるので削除した。代わりに「macOS 27 に対応した Xcode Command Line Tools の clang を使う」と書いた。
- Makefile が `brew --prefix` で調べる Homebrew の場所として、Apple Silicon の標準である /opt/homebrew を例に書いた。
Makefile はそのままである (`brew --prefix` を使うので、Homebrew の場所を固定していない)。

## 2026/12/04 pari_atan_solve.c を新しい PARI/GP に対応 [ClaudeCode加筆]

macOS (Homebrew の pari) で pari_atan_solve.o を作ると、`gcmp1` が宣言されていないというエラーになった。
`gcmp1(x)` (x が 1 と等しいかを調べる関数) は PARI/GP 2.4 以降で `gequal1(x)` に名前が変わり、
新しい版では古い名前が無くなっている。働きは同じである。
- pari_atan_solve.c の `gcmp1(ret0)` 6か所 (144, 171, 191, 211, 242, 271 行) を `gequal1(ret0)` に置き換えた。
- 置き換えだけなので、プログラムの動きは変わらない。`gequal1` は PARI/GP 2.4 以降にあるので、
  Ubuntu の pari でもそのままビルドできる。

## 2026/12/04 Makefile: macOS (Homebrew) では atan_solve.c を作り直さない [ClaudeCode加筆]

macOS では Homebrew で gp2c を入れられない。前の Makefile では、atan_solve.gp が atan_solve.c より新しいときや
make -B のときに `gp2c < atan_solve.gp > atan_solve.c` が実行された。gp2c が無いと、シェルのリダイレクトで
atan_solve.c が先に空になるので、svn にある atan_solve.c が消えていた。
- atan_solve.c の変換ルールを `ifeq ($(BREW_PREFIX),)` ～ `endif` で囲んだ。BREW_PREFIX は Darwin で brew があるときだけ
  値が入る (前からある macOS 対応の部分で設定している)。
- macOS (Homebrew あり) では変換ルールが無いので、make は svn にある atan_solve.c をそのまま使う。make -B でも
  `Nothing to be done` となり、atan_solve.c は変わらない。
- Linux などでは前と同じように gp2c で atan_solve.c を作り直す。

注意: macOS で atan_solve.gp を変えても、atan_solve.c には反映されない。atan_solve.c を作り直すには、
gp2c がある環境 (Ubuntu など) で make し、atan_solve.c をコミットする。

(この日に一度、gp2c があるかをシェルで調べて分岐する形にしたが、Makefile が複雑になるのでこの形に変えた。)

## 2026/12/04 README_en.md に macOS の説明を追加 [ClaudeCode加筆]

README.md の手作業の修正に合わせて、英語版 README_en.md を更新した。
- 「2.3. macOS」を追加した。対象 (macOS 27 以降の Apple Silicon、Intel Mac は対象外)、Xcode Command Line Tools、
  `brew install gmp pari` と各パッケージの用途、gp2c が Homebrew に無いので `touch atan_solve.c` を実行すること、
  make、Makefile が `brew --prefix` で Homebrew の場所を調べること、README を Markdown 表示できるツールで見ることを書いた。
- 2章の冒頭の「Other environments have not been tested.」を、macOS は 2.3 を参照 (not tested) という文に変えた。
- 2.1 の必要なパッケージの説明に (on Ubuntu) を追記した。

## 2026/12/04 README.md, README_en.md: macOS の手順から touch atan_solve.c を削除 [ClaudeCode加筆]

- r2344 の Makefile は、Homebrew がある macOS では atan_solve.c の変換ルールを無効にする。そのため、
  再生成を防ぐための `touch atan_solve.c` の手順 (2.3 の (3)) は不要になったので削除し、make の手順を (3) に繰り上げた。
  削除した文にあった「Homebew」の誤記もなくなった。
- macOS では make が正常にできたので、2章冒頭の「(動作は未確認です)」(英語版は「(not tested)」) を削除した。

## 2026/12/04 Makefile: make で作るファイルを md5sum で確認する check を追加 [ClaudeCode加筆]

gp で作るファイルが環境 (Ubuntu, macOS) や PARI/GP の版によって変わっていないかを確かめるため、ルールを2つ追加した。
- `CHECK_FILES` : 確認するファイル。plist-64k.h, two_squares-64k.h, two_squares_tb-64k.dat, two_squares_tb-10m.dat。
- `make check` : CHECK_FILES を消して make で作り直し、`md5sum -c MD5SUMS` で照合する。1つでも違えば `FAILED` と
  表示され、make はエラーで止まる。CHECK_FILES は svn 管理下にあるので、gp が無い環境で実行すると消えたままになる
  (svn revert で戻せる)。
- `make md5sums` : 今の CHECK_FILES から MD5SUMS を作る。正しいと確認できた環境で実行し、MD5SUMS をコミットする。
- MD5SUMS を新しく追加した。svn にある4ファイルの md5 を記録している。
- atan_solve.c は、gp2c の出力の先頭にパスやコンパイルオプションが入って環境ごとに md5 が変わるので、対象外にした。
  実行ファイル (AtanList など) もコンパイラや OS で変わるので対象外である。

## 2026/12/05 kill -USR1 PID による標準出力のフラッシュを廃止 (AtanList.cc, AtanList.h, AtanListOut.cc) [ClaudeCode加筆]

`kill -USR1 PID` を送ると print_l2() の中で標準出力をフラッシュし、`# USER FLUSH in print_l2` を出力する機能
(2025/6/5 追加) を廃止し、関連するコードを削除した。
- AtanList.cc: フラグ `g_flag_flush_signal` とシグナルハンドラ `flush_signal()` を削除。
  main() の SIGUSR1 の sigaction 登録 (sa_sigflush) を削除。登録のまとめのコメントを SIGUSR2 のみに直した。
- AtanList.h: `extern sig_atomic_t volatile g_flag_flush_signal;` を削除。
- AtanListOut.cc: print_l2() の先頭にあったフラッシュ処理を削除。
- help: `% kill -USR1 PID` の行を削除し、説明文を「シグナルを送ることにより検索の進行状況を表示させることができます。」
  (英語: "By sending a signal, you can show the progress of the search.") にした。
`kill -USR2 PID` (探索の進行状況の表示) はそのまま残している。
SIGUSR1 のハンドラを登録しなくなったので、`kill -USR1 PID` を送るとプログラムは終了する (シグナルの既定の動作)。

## 2026/12/05 マクロ UINT_BUNKAI_PRIME と AtanList-uint を廃止 (AtanList.h, AtanList.cc, AtanListInp.cc, AtanListOut.cc, Makefile, .gitignore, README.md, README_en.md) [ClaudeCode加筆]

素因数分解表の素数の組み合わせ (BunkaiPrime) を vector<int> の代わりに uint64_t の数 (psize 進数) で持ち、
メモリを節約する版 AtanList-uint (`-DUINT_BUNKAI_PRIME` でコンパイル) を廃止した。-t2/-t3 が使えないなどの制限があった。
コードは常にマクロ未定義の側 (以前の AtanList と同じ) になるので、AtanList の動作と出力は変わらない。

### ソースコード
- AtanList.h:
  - `typedef uint64_t BunkaiPrime;` と `typedef vector<int> BunkaiPrime_2;` の分岐を削除し、`typedef vector<int> BunkaiPrime;` のみにした。
    `#define BunkaiPrime_2 BunkaiPrime` を削除し、`BunkaiPrime_2` はすべて `BunkaiPrime` に置き換えた
    (calc_sign(), BunkaiTrieRev::insert()/find(), SubsetTrie::add_term(), operator<< など)。
  - `extern uint64_t g_UINT_BP_BASE;` を削除。
  - `g_trie_next_size`, `main_loop_trie()`, `main_loop_trie2()` の宣言を囲んでいた `#ifndef UINT_BUNKAI_PRIME` を外した。
- AtanList.cc:
  - 冒頭のコメントにある UINT_BUNKAI_PRIME の説明 (psize を BASE とする符号化、BASE^m <= 2^64 の条件) は残し、
    先頭に「2026/12/5に廃止した。復元する場合は、subversion rev.2349にもどす。」と書いた。
  - `g_UINT_BP_BASE` の定義を削除。
  - help の -t2/-t3 と -T の説明を囲んでいた `#ifndef` を外した (常に表示)。
  - 引数の解析で、AtanList-uint のとき -t2/-t3 をエラーにしていた処理を削除。-T の解析の `#ifndef` を外した。
  - main() の g_UINT_BP_BASE の設定とオーバーフローの確認 (`ERROR(internal): overflow UINT_BP_BASE`) を削除。
  - main_loop_trie(), main_loop_trie2() の呼び出しとデバッグ表示を囲んでいた `#ifndef` を外した。
- AtanListInp.cc: str_insert_BunkaiMap() で素数列を uint64_t に符号化して rev_dst を引く処理を削除し、
  `rev_dst.find(prime_l)`, `rev_dst[prime_l] = lis;` のみにした。
- AtanListOut.cc:
  - print_l() の (trie を使わないときの) 部分集合の符号化処理を削除し、push_back のみにした。
  - main_loop_collect() / main_loop_collect_aux() の `G_pow_base` (BASE のべき乗表) とその確保・解放・
    `G_bunkai_prime_list[0] = 0;` を削除し、push_back のみにした。
  - main_loop_trie() 以降を囲んでいた `#ifndef UINT_BUNKAI_PRIME` ... `#endif` を外した。

### Makefile, .gitignore
- `ALL` から AtanList-uint を外し、AtanList-uint のルールを削除した。
- .gitignore から AtanList-uint を削除した。

### マニュアル (README.md, README_en.md)
- 「2.2. コンパイル」の生成ファイルを AtanList のみにした。
- 「3.5. 実行プログラムの詳細」から AtanList-uint の説明を削除し、廃止したプログラムの一覧に AtanList-uint を加えた。

## 2026/12/05 素数表 two_squares_tb-*.dat の拡張子を .csv に変更 (Makefile, MD5SUMS, .gitignore, README.md, README_en.md) [ClaudeCode加筆]

-p (--prime-table) で読む素数表は1行に「素数,a,b」を書いた CSV なので、拡張子を .dat から .csv に変えた。
ファイルの中身は変えていない (md5 は同じ)。
- svn move で two_squares_tb-10m.dat → two_squares_tb-10m.csv、two_squares_tb-64k.dat → two_squares_tb-64k.csv。
- Makefile: `ALL`、作成ルールのターゲット名、`CHECK_FILES`、コメントのファイル名を .csv に変更。
  `make clean` で消える (仕様) のは以前と同じ。
- MD5SUMS: ファイル名を .csv に変更 (md5 の値は同じ)。
- .gitignore: 以前は `*.dat` でも除外されていたが、.csv は対象外になるので `two_squares_tb-*.csv` を指定した
  (svn には入れ、git では公開しない方針は同じ)。
- README.md, README_en.md: 「3.5. 実行プログラムの詳細」のファイル名と実行例を .csv に変更。

## 2026/12/06 AtanList: --exclude235 オプションを追加 [ClaudeCode加筆]

素因数分解表のうち arctan(1/2), arctan(1/3), arctan(1/5) の項を使わずに探索するためのオプション `--exclude235` を追加した。
短い形式 (-x のような1文字のオプション) は無く、ロング形式だけである。
- 入力の行頭が `2:`, `3:`, `5:` の行を読み飛ばす。読み飛ばすたびに標準エラー出力に
  `SKIP: n (option -exclude235)` を出す (n は読み飛ばした行の x、つまり 2, 3, 5)。
  判定するのは「1文字目が 2, 3, 5 のどれかで、2文字目が `:`」の行だけなので、`22:` や `5/2:` (arctan(2/5)) の行は読み飛ばさない。
- `-i` / `--input-file` で指定したファイルでも、標準入力 (`< ファイル` や `cat ... |`) から読む場合でも同じように働く。
  どちらも ReadBunkaiMap() が stdin から読むためである。
- `-z3` と同時に指定するとエラーメッセージ `ERROR: --exclude235 cannot be used with -z3.` を出して終了する (終了コード 1)。
  `-z4` 以上も pari_atan_solve.c では `-z3` と同じ動き (flag_zero >= 3 で判定) なので、同じくエラーにした。
  `-z0`, `-z1`, `-z2` とは一緒に使える。オプションの順番によらないよう、すべてのオプションを解析した後で調べている。
- 実装: getopt_long の long_options に `{"exclude235", no_argument, NULL, OPT_EXCLUDE235}` を追加した。
  OPT_EXCLUDE235 は 256 で、短いオプションの文字 (0〜255) と重ならない。optstring には書かないので短い形式は無い。
  フラグは AtanList.cc のグローバル変数 g_exclude235 (AtanList.h で extern 宣言) に入れ、AtanListInp.cc の
  ReadBunkaiMap() で、コメント行の判定の後に読み飛ばす。
- ヘルプ (-h) に `--exclude235` の説明を日本語と英語で追加した。
- `--exclude235` を指定したときは、標準出力の設定値の表示の最後 ("Reading term list" の直前) に
  `# exclude235 (--exclude235) = 1: skip lines starting with 2:, 3:, 5:` を出す。指定しないときは何も出さない
  (-g の `pari/gp offload (-g) = 1` と同じ扱い)。-g のときは、ほかの行と同じく先頭が `\\` になる。
- オプションを指定しない場合の出力 (標準出力と標準エラー出力) は修正前と同じであることを確認した。

## 2026/12/06 kill PID (SIGTERM) を受けたら progress 行を表示して終了する (AtanList.cc, AtanList.h, AtanListOut.cc) [ClaudeCode加筆]

探索 (main_loop*) の実行中に `kill PID` (SIGTERM) を受けたら、`kill -USR2 PID` と同じ progress 行を表示してから終了するようにした。
途中で止めたとき、どこまで探索したかが分かる。

### 動作
- 探索の開始前 (引数の解析、素数表や素因数分解表の読込中など) は今までどおり。SIGTERM のハンドラを登録していないので、すぐに終了する。
- 探索中は、ハンドラが progress のフラグ (g_flag_progress_signal) と終了のフラグ (g_flag_term_signal) を立てる。
  次に progress 行を表示する場所 (USR2 と同じ場所) で progress 行を表示し、続けて `# terminated by SIGTERM`
  (-g のときは `\\ terminated by SIGTERM`) を表示して終了する。
  USR2 と同じく、表示する場所に来るまで少し遅れることがある。
- 終了コードは 143 (128 + SIGTERM)。シェルがシグナルで終了したプロセスに付ける値と同じにした。
- 最後の `#EOF atan_solve_call_count=...` の行は出ない (途中で終了したことが分かる)。

### 実装
- AtanList.cc:
  - `g_flag_term_signal` (static) とハンドラ `term_signal()` を追加。ハンドラはフラグを立てるだけ。
  - `exit_if_term_signal()` を追加。g_flag_term_signal が立っていれば、終了の行を出力し、cout と stdout
    (-o は freopen なので stdio) をフラッシュして `_exit(128 + SIGTERM)` する。
    exit() だと大きな表 (g_atanux_map など) のデストラクタで終了に時間がかかるので `_exit()` にした。
  - main() で PariInit() の後、main_loop* を呼ぶ直前に sigaction(SIGTERM) を登録 (SA_RESTART)。
  - help の「シグナルハンドラ」に `% kill PID # 標準出力に探索の進行状況を表示して終了します。` と
    「(探索の開始前は、すぐに終了します。)」を追加 (英語も)。
- AtanList.h: `exit_if_term_signal()` の宣言を追加。
- AtanListOut.cc: progress 行を表示する5か所 (print_l(), prune_skip_range(), main_loop_collect_aux(),
  main_loop_trie_aux(), main_loop_trie2_aux()) で、表示の直後に `exit_if_term_signal()` を呼ぶ。

SIGINT (Ctrl-C) など、ほかのシグナルの動作は変えていない。

## 2026/12/06 AtanTerm::prime と BunkaiPrime が素数表の番号であることをコメントで明記 (AtanList.h) [ClaudeCode加筆]

素数表 `a_plist` は uint32_t だが、AtanTerm::prime は int である。型をそろえるか検討したが、
AtanTerm::prime に入っているのは素数そのものではなく素数表 a_plist の番号 (インデックス) であり、
素数は `a_plist[prime[k]]` で得ている (str_insert_BunkaiMap(), AtanTerm::calc_sign(), gen_sign_list())。
2^32 未満の素数は約2億個 (< 2^31) なので、番号は int で足りる。
また番号は BunkaiPrime (vector<int>), 組み合わせの list[], SubsetTrie::node_prime (根は -1),
TrieNext::prime (終端は -1) など全体で int として扱っているため、型は変えず、コメントで明記することにした。
- AtanTerm::prime (ATAN_TERM_MEMORY_COMPLEX の `int *prime;` と、そうでないときの `int prime[MAX_DEPTH];`) に、
  素数表の番号であること、素数は a_plist[prime[k]] で得ること、int で足りる理由を書いた。
- `typedef vector<int> BunkaiPrime;` に、要素が素数表の番号であることを書いた。
コードの動作は変わらない。

## 2026/12/06 中断した探索を再開する --restart と AtanList_restart を追加 (AtanList.cc, AtanList.h, AtanListOut.cc, Makefile, .gitignore, README.md, README_en.md) [ClaudeCode加筆]

途中で中断した探索を、progress 行に表示した素数の組み合わせから再開できるようにした。
ソースコードが読みにくくなるので、マクロ `ENABLE_RESTART` を定義したときだけ有効にし、
それ用の実行ファイル AtanList_restart を作るようにした。AtanList (マクロなし) の動作と出力は変わらない。

### 使い方
- `kill PID` (SIGTERM) または `kill -USR2 PID` で表示した progress 行の `primes=` の後の素数の並びを
  `--restart` に与える。例: `./AtanList_restart -m 65536 --restart 41,6037,17497,65521, < 表`
- progress 行をそのままコピーできるよう、空の要素 (末尾の `,` や `,,`) は無視する。
- 中断前と同じオプションで実行する必要がある (-t, -m, -n, -c, -d など)。
- 出力の先頭に `# restart (--restart) = 41,6037,17497,65521,` を表示する。
- progress 行の件数 (total など) と最後の `#EOF atan_solve_call_count=` は、再開した後の分だけを数える。

### 再開の考え方
組み合わせは辞書順に作っている。
- -t0, -t10 (main_loop): 素数の個数 r ごとに、r 個の組み合わせを辞書順に作る。
- -t1, -t2, -t3: 深さ優先で、先頭部分 (短い組み合わせ) をその延長より先に処理する (前順)。
再開位置 P = (P[0], ..., P[k-1]) より前の組み合わせを飛ばし、P 自身から探索する。
progress 行は、その組み合わせを処理する前 (print_l2() の前) に表示しているので、P は未処理であり、P から含めて探索すればよい。
-t0 の枝刈りでまとめて飛ばした範囲 (prune_skip_range()) で表示した組み合わせは、もともと解が無い組み合わせなので、そこから再開しても問題ない。

### 実装
- AtanList.h:
  - `g_restart_list` (P の素数の番号 = 素数表 a_plist の番号) と `g_restart_active` (まだ P に達していない間 true) の宣言。
  - `restart_skip(d, v)`: 深さ d で番号 v を選ぶときの判定。v < P[d] は飛ばす (true)。v > P[d] なら P を過ぎたので
    g_restart_active を false にする。v == P[d] で P の最後なら P 自身なので false にする。
  - マクロ `RESTART_SKIP(d, v)` と `RESTART_ON_PATH()`。ENABLE_RESTART が無いときは false になるので、
    AtanList では何もしないコードになる。
- AtanListOut.cc:
  - main_loop(): 再開中は r < P の長さの深さを飛ばす。r が P の長さを超えたら再開を終える (P に達しなかった場合)。
  - main_loop_fixdepth() (-t10): 最初の組み合わせを P にする。
  - prune_rec(), prune_leaf_level() (-t0): 候補の素数に RESTART_SKIP を入れる (飛ばした候補は prune_skip_range() でも数えない)。
  - main_loop_collect_aux() (-t1), main_loop_trie_aux() (-t2), main_loop_trie2_aux() (-t3): ループの先頭に RESTART_SKIP を入れる。
    -t3 は次の素数の表 (TrieNext) を素数の順にたどるので、飛ばす素数の項目をまとめて進める。
    途中の深さでも出力するので、P の先頭部分 (P より前に処理済み) では出力しない (`!RESTART_ON_PATH()`)。
- AtanList.cc:
  - ロング形式のオプション `--restart primes` (OPT_RESTART) を追加 (AtanList_restart のみ。短い形式は無い)。
  - `restart_parse()`: 素数の並びを番号に変換して調べる。素数が -m, -n, -p で決まる範囲の素数表に無い、
    昇順でない、個数が範囲外 (-t0/-t10 は -c 以上 -d 以下、-t1/-t2/-t3 は 1 以上 -d 以下) ならエラーで終了する。
    -m, -n を素数表の範囲に収めた後 (a_plist_offset, g_plist_size が決まった後) に呼ぶ。
  - help に --restart の説明を追加 (AtanList_restart のみ表示)。
- Makefile: AtanList_restart のルール (`-DENABLE_RESTART`) を追加し、ALL に加えた。.gitignore にも追加。
- README.md, README_en.md: 「3.5.1. 中断した探索の再開 (AtanList_restart)」を追加。生成されるファイルに AtanList_restart を追加。

### 検証
- AtanList_restart を --restart なしで実行した出力が AtanList と同じ。
- -t0/-t10/-t1/-t2/-t3 それぞれで、中断しない出力の結果行の組み合わせ (先頭・1/3・1/2・2/3・最後) から再開し、
  再開後の結果行が中断しない出力のその位置以降と一致 (-m 1000、-n 13 -d 3、-c 2、nC3-e256 -m 30 -l 10000)。
- 実際に kill で中断し、progress 行の素数で再開して、2つの出力の結果行をつなげたものが中断しない出力と一致
  (-t0 -m 30000、-t10 -m 30000 -d 3、-t1 -m 3000、-t2/-t3 -m 20000 (-d 3 あり/なし))。
- AtanList の回帰テストで出力が変わらないこと。

## 2026/12/07 マルチスレッド版 AtanList_mt (--threads) を追加 (AtanList.cc, AtanList.h, AtanListOut.cc, Makefile, .gitignore, README.md, README_en.md) [ClaudeCode加筆]

組み合わせの生成 (-t0 の枝刈り版 main_loop_fixdepth_prune) をマルチスレッドで行う AtanList_mt を追加した。
マクロ ENABLE_MULTITHREAD を定義したときだけ有効で、AtanList と AtanList_re は変わらない
(MT_TLS などのマクロは空になる)。

### 使い方と制限
- `--threads num` で子スレッドの数を指定する (1〜999。子スレッドのファイル名の番号を3桁にするため)。省略時は1で、子スレッドを使わず AtanList と同じ処理になる。
- -o と -g が必須 (無ければ "ERROR: AtanList_mt requires -o file." / "... requires -g.")。
  -g なので PARI は呼ばない (PARI の処理は並列化しない)。-o - (標準出力) は不可。
- -t0 のみ ("ERROR: AtanList_mt supports -t0 only.")。
- -c と -d は同じ値で4以上 ("ERROR: AtanList_mt requires -c N -d N with the same N (N >= 4).")。
  JOB は最後の2個または3個の素数を除いた先頭部分なので、先頭部分の長さを1以上にするため。
- これらの制限は --threads 1 のときも同じ。
- 子スレッド i (1始まり) の出力ファイルは、-o のファイル名のディレクトリを除いた部分の前に "mt" と3桁の番号 (format("mt{:03}", i)) を付けたもの。
  例: out.dat → mt001out.dat、dir/out.dat → dir/mt001out.dat。先頭に1行コメント
  (`\\ AtanList_mt child thread i/N (parent output file: ...)`)、最後に `\\EOF atan_solve_call_count=...`
  (そのスレッドの分) を書く。
- 親のファイル (-o のファイル) には従来のヘッダに加えて `\\ threads (--threads) = N`、最後に
  `\\ threads: jobs=..., (last 3 primes: ...), total=..., bitmap_skip=..., pass=...` (終わった JOB の合計) と
  `\\EOF atan_solve_call_count=...` (全スレッドの合計) を書く。結果の行は子スレッドのファイルにだけ出る。

### JOB の割り当て (AtanListOut.cc の main_loop_mt(), mt_dispatch_here())
- 親スレッドは従来どおり prune_rec() で組み合わせを作るが、深さ r-2 に来たら、先頭部分 G_pr_list[0..r-3] を
  JOB にしてキュー (G_mt_queue) に入れ、それより先は作らない。子スレッドは JOB の先頭部分を自分の G_pr_list に
  入れて prune_rec(r-2, ...) の続き (最後の2個の素数) を実行する。
- 深さ r-3 で、残りの素数の数 m (= 素数の上限 - 次の候補の最小値) について C(m,3) <= C(n/2,2)
  (n は探索する素数の個数) なら、先頭部分 G_pr_list[0..r-4] を1つの JOB (最後の3個) にする。
  C(n/2,2) は、先頭部分の最後の素数が真ん中あたりのときの2個の JOB の大きさ。
- キューは子スレッドの数 × 16 個までで、一杯なら親は空くまで待つ。
- 枝刈りの作業用の変数 (G_pr_list, G_pr_in_prefix, G_leaf_cnt, G_leaf_touched, G_base_*) と、
  print_l の G_Term_Bitmap_list, G_logatan, G_print_l_prime_list*, カウンタ G_pl_*、
  pari_gp_offload_print() の static 変数、g_atan_solve_call_count は MT_TLS (thread_local) にした。
  G_pr_r, G_pr_nn, G_pr_min_count, G_pr_self2, G_root_* は親が作ってから子スレッドを起動するので共有 (読むだけ)。
  g_subset_trie, g_atanux_map, a_plist も読むだけ (-g なので term の表は書き換えない)。
- -g の結果の出力先を RESULT_OUT マクロにした (AtanList では cout、AtanList_mt ではスレッドごとの G_mt_out)。

### シグナル
- SIGUSR2 と SIGTERM は親スレッドだけが受ける (子スレッドを作る間 pthread_sigmask で止める)。
- AtanList_mt で子スレッドを使うときは、print_l() と prune_skip_range() では progress 行を表示しない
  (PROGRESS_SIGNAL_HERE() マクロ)。代わりに、JOB を終えた子スレッドが g_flag_progress_signal を見て、
  親のファイルに progress 行を表示する:
  `\\ progress, primes=(まだ終わっていない最も前の JOB の先頭部分), total=..., bitmap_skip=..., pass=..., jobs_done=..., jobs_queued=...`
  (2026/12/07 AtanList_mt_re の追加に合わせ、「終わった JOB の先頭部分」から変更。下の項目を参照)
  件数は終わった JOB の合計 (親が prune_skip_range() で飛ばした分は含まない)。
- kill PID (SIGTERM) のときは、progress 行を表示した後 G_mt_stop を立てる。子スレッドは print_l() で
  G_mt_stop を見て例外 MtStop を投げ、実行中の JOB を途中でやめる。親も JOB をキューに入れるときに MtStop で
  prune_rec() から抜ける。各ファイルの最後に `\\ terminated by SIGTERM` を書き、親は終了コード 143 で終了する。
  全ての JOB が終わった後にシグナルを受けていた場合は、親が最後に progress 行を表示する。
- AtanList.cc に term_signal_received() を追加した (g_flag_term_signal は static のまま)。

### その他
- Makefile: AtanList_mt を ALL に追加し、-DENABLE_MULTITHREAD -pthread でコンパイルする規則を追加。
- .gitignore に AtanList_mt を追加。
- help に --threads を追加 (AtanList_mt のみ)。
- README.md / README_en.md に「3.5.2. マルチスレッド版 (AtanList_mt)」を追加。

### 検証
- AtanList -g と AtanList_mt の結果行を並べ替えて比較し一致、EOF の atan_solve_call_count も一致:
  -m 3000 -c4 -d4 (--threads 1, 2, 4, 8)、-m 1000 -c5 -d5 (--threads 3, 3個の JOB あり)、
  -m 60 -c6 -d6 (3個の JOB あり)、-m 100 -c5 -d5 -l 15000、-m 3000 -n 13 -s1、-m 3000 -s0 -l 20000、
  nC3-e2-p32-m65536.dat -m 3000 (--threads 5)。
- 速度: -m 20000 -c4 -d4 -l 12000 で AtanList 1.22秒、AtanList_mt --threads 8 は 0.34秒 (8コア)。
- kill -USR2 で progress 行が親のファイルに出ること、kill PID で全ファイルに terminated の行が出て
  終了コード 143 で終わること。
- 引数のエラー (-o なし、-o -、-g なし、-t1、-c3 -d3、-c4 -d5、--threads 0 / 2x) と help の表示。
- AtanList の回帰テストで出力が変わらないこと。

## 2026/12/07 AtanList_mt_re (--threads と --restart) を追加 (AtanList.cc, AtanListOut.cc, Makefile, .gitignore, README.md, README_en.md) [ClaudeCode加筆]

マクロ ENABLE_MULTITHREAD と ENABLE_RESTART の両方を定義した AtanList_mt_re を追加した。
AtanList_mt で中断した探索を --restart で再開できる。

### progress 行の primes= の変更 (AtanList_mt と AtanList_mt_re)
- JOB は終わる順番が決まらないので、「終わった JOB の先頭部分」から再開すると、それより前のまだ終わっていない
  JOB の結果を失う。そこで primes= を「まだ終わっていない JOB のうち最も前 (作った順 = 辞書順で最小) の JOB の
  先頭部分」に変えた。これより前の JOB は全て終わっているので、そのまま --restart に与えられる。
- 実装: MtJob に作った順の番号 seq を追加し、子スレッドに渡して終わっていない JOB を map G_mt_pending (seq 順) で
  管理する (mt_push() で追加、JOB が終わったら削除)。終わっていない JOB が無いとき (親が次の JOB を作る前) は
  progress 行を次の JOB の終わりまで延ばす。全ての JOB が終わった後に表示するときは、最後に渡した JOB
  (G_mt_last_pushed) の先頭部分を表示する。

### --restart (AtanList_mt_re)
- --threads が2以上のとき、--restart の素数の個数は r-3 または r-2 (r = -c = -d、JOB の先頭部分の長さ)。
  restart_parse() の個数の範囲をこれに変えた (範囲外は "ERROR: --restart: the number of primes must be from
  r-3 to r-2.")。--threads 1 のときは AtanList_re と同じ (個数は r)。
- main_loop() の「再開位置の深さ」を、--threads 2 以上では探索する深さ i にした (P は深さ i の探索の中で使う。
  以前のままだと P の個数 < i なので g_restart_active が false になり、再開しない)。
- 親の prune_rec() は従来どおり RESTART_SKIP で P より前の先頭部分を飛ばす。JOB を作るのは P に達して
  g_restart_active が false になった後なので、子スレッドは再開の処理をしない (g_restart_active を読み書きしない)。
- P が長さ r-2 のとき、P の手前の長さ r-3 の先頭部分が3個の JOB の条件を満たすと、P に達する前に JOB に
  なってしまうので、mt_dispatch_here() の3個の JOB の条件に !RESTART_ON_PATH() を加えた
  (中断前の実行で P が2個の JOB だったなら、同じ条件でこの先頭部分は3個の JOB にならないので、結果は同じ)。
- P より後の JOB で中断前に終わっていたものはもう一度実行するので、その結果の行は重複する (README に記載)。

### その他
- Makefile: AtanList_mt_re を ALL に追加し、-DENABLE_MULTITHREAD -DENABLE_RESTART -pthread でコンパイルする規則を追加。
- .gitignore に AtanList_mt_re を追加。
- README.md / README_en.md: 「3.5.3. マルチスレッド版の中断した探索の再開 (AtanList_mt_re)」を追加し、
  3.5.2 の progress 行の primes= の説明を変更。

### 検証
- 中断しない結果 R から JOB の先頭部分 P (長さ r-2 と r-3、先頭・1/3・1/2・最後と無作為) を選んで再開し、
  再開後の結果行 = R のうち組み合わせの先頭部分が P 以上の行 と一致 (scratchpad/mt/rs/check.py):
  -m 2000 -c4 -d4 -l 30000 (--threads 4)、-m 300 -c5 -d5 -l 20000 (--threads 3)、nC3-e2-p32-m65536.dat -m 3000 (--threads 5)。
- 実際に kill で中断し、progress 行の primes= で再開して、2つの結果行の和集合が中断しない結果と一致
  (scratchpad/mt/rs/kill.sh): -m 12000 -c5 -d5 -l 12000 (8スレッド、3秒後と10秒後に kill)、
  -m 65536 -c4 -d4 -l 12000 (8スレッド)、-m 40000 -c4 -d4 -l 15000 (3スレッド)。終了コードは143。
- 素数の個数のエラー (--threads 4 で4個、--threads 1 で2個)、--threads 1 での再開、AtanList_mt が --restart を
  受け付けないこと、AtanList_mt の結果が AtanList と一致すること、AtanList の回帰テストで出力が変わらないこと。

## 2026/12/07 実行ファイル名を AtanList_restart → AtanList_re、AtanList_mt_restart → AtanList_mt_re に変更 (Makefile, .gitignore, README.md, README_en.md, AtanList.h, AtanList.cc, AtanListOut.cc) [ClaudeCode加筆]
- Makefile: ALL と生成規則の名前を変更 (コンパイルのオプションは同じ。AtanList_re は -DENABLE_RESTART、
  AtanList_mt_re は -DENABLE_MULTITHREAD -DENABLE_RESTART -pthread)。
- .gitignore、README.md / README_en.md (生成されるファイル、3.5.1、3.5.3 の見出しと実行例)、
  ソースのコメントの名前を置き換えた。機能と出力は変わらない。
- この CHANGELOG の 2026/12/06 以前の項目は当時の名前 (AtanList_restart) のまま。
  (2026/12/07 の AtanList_mt、AtanList_mt_restart の項目はまだコミットしていなかったので新しい名前に置き換えた。)

## 2026/12/07 AtanList_mt, AtanList_mt_re: -g を常に有効にし、-c の省略時は -d と同じ値にする (AtanList.cc, README.md, README_en.md) [ClaudeCode加筆]
- -DENABLE_MULTITHREAD のとき、オプションの解析の後で g_pari_gp_offload = true にする (-g を指定しなくても有効)。
  "ERROR: AtanList_mt requires -g." は削除した。-g を指定してもよい (動作は同じ)。
- -c を指定したかを flag_c で覚え、指定していなければ start_depth = end_depth (-d の値、デフォルト4) にする。
  -c を指定して -d と異なる値ならこれまでどおりエラー (例: -c 5 だけだと -d が4なのでエラー)。
- help (--threads の説明) と README の 3.5.2 を変更。
- 確認: -g, -c, -d なしで -c4 -d4 -g と同じ結果 (AtanList -g -c4 -d4 と結果行が一致)、-d 5 だけで深さ5、
  -c 5 だけ / -c3 -d3 / -d 3 はエラー、AtanList_mt_re で --restart も動くこと。4つの実行ファイルは警告なし。

## 2026/12/07 -t1, -t2 の高速化。元の実装は -t11, -t12 として残す (AtanList.cc, AtanList.h, AtanListInp.cc, AtanListOut.cc) [ClaudeCode加筆]
### 方針
- 元の -t1 (main_loop_collect) と -t2 (main_loop_trie) は、組み合わせを辞書順に深さ優先で全部たどり、
  深さ -c 以上の各ノードで項を集めて B1|B2 == 0 なら出力していた。枝刈りが無いので素数の数 (-m) が大きいと非常に遅い。
- 新しい -t1, -t2 は -t0 と同じ枝刈り (prune_candidates / prune_leaf_level の候補計算、G_pr_min_count などの表、
  SubsetTrie) を使って、深さ優先でたどる (main_loop_dfs_prune)。結果行は元の -t1/-t2 と同じで、出力の順番も同じ。
- 元の実装はそのまま -t11 (= 元の -t1)、-t12 (= 元の -t2) で使える。

### 実装 (AtanListOut.cc)
- prune_rec() から候補の計算を prune_candidates(d, first, hi, cand) として切り出した (prune_rec は hi = G_pr_nn - (G_pr_r - d) で呼ぶ)。
- prune_leaf_level() から最後の深さの候補の計算を prune_leaf_candidates(d, first, cand) として切り出した。
- main_loop_fixdepth_prune() から、表 (G_pr_*、G_root_*) を作る部分を prune_setup(n, r, list) として切り出した。
  -t0 の処理と出力は変わらない (回帰テストで確認)。
- main_loop_dfs_prune(psize, start_depth, end_depth, mode) を追加 (r = -d として prune_setup を呼ぶ)。
  prune_dfs_rec(d, ...) は深さ d の候補を求め (d == r-1 なら prune_leaf_candidates、それ以外は上限を G_pr_nn-1 にして
  prune_candidates。-c 以上の途中の深さでも出力するので、上限を r の残りで制限しない)、d == r-2 では prune_base_build() を呼ぶ。
  各候補について、深さ d+1 >= -c なら出力を調べ、d+1 < r なら次の深さに進む。
  - mode 1 (-t1): ノードごとに print_l_collect_trie() で項を集め、B1|B2 == 0 なら print_l2()。
  - mode 2 (-t2): 親ノードの SubsetTrie のノード一覧 (G_dfs_node) から find_child() で子の一覧を作り、増えた分の項だけ
    CAL_BITMAP で足していく (G_dfs_term、G_dfs_node_bit)。B1|B2 == 0 なら項を G_Term_Bitmap_list に写して print_l2()。
    print_l2() は項を番号順に並べるので、集める順番は結果に影響しない。
  - --restart (AtanList_re) は RESTART_SKIP / RESTART_ON_PATH() で -t0 と同じように動く。
- progress 行 (prune_dfs_progress) は -c 以上の深さのノードを訪れたときに出す (元の -t1/-t2 と同じ形式)。
  枝刈りで飛ばしたノードでは出ないので、出る間隔は元と違う。

### その他
- AtanList.cc: -t に 11, 12 を追加。-t1, -t2 でも g_subset_trie を作り、g_rev_bunkai_trie は -t3, -t12 で作る。
  help に「1と2は -t0 と同じ枝刈りを使う」と 11, 12 の説明を追加。
- AtanListInp.cc: 項の読み込みで、-t2 は g_subset_trie に登録、-t12 は従来どおり BunkaiTrieRev に登録。
- AtanList.h: main_loop_dfs_prune の宣言。

### 検証
- -t1 と -t11、-t2 と -t12 の出力 (並べ替えない) が一致: nC3_64k-64bit-sort.dat で -z0, -s0, -s1, -d1, -d15, -c3, -c4 -d6,
  --exclude235, -g など18通り、nC3-e2、nC3-e256 (4通り)、-p two_squares_tb-10m.csv。
- AtanList_re で -t1, -t2 の再開 (scratchpad/rs/check.py) がすべて OK。-t0 の回帰テスト (reg8.sh) は変わらない。
- 計算時間 (nC3_64k-64bit-sort.dat、-g、1回の実行が300秒を超えたら打ち切り。結果行は全ての -t で並べ替えると一致):

| 条件 | 結果行 | -t0 | -t1 | -t2 | -t11 (元の-t1) | -t12 (元の-t2) |
|---|---|---|---|---|---|---|
| `-m 3000 -d 4 -l 12000` | 27495 | 0.09s | 0.09s | 0.08s | 12.75s | 1.86s |
| `-m 10000 -d 4 -l 12000` | 38800 | 0.33s | 0.44s | 0.36s | >300s | 141.06s |
| `-m 65536 -d 4 -l 12000` | 72037 | 15.62s | 26.36s | 20.76s | >300s | >300s |
| `-m 500 -d 5 -l 12000` | 146272 | 0.31s | 0.31s | 0.30s | 0.61s | 0.34s |
| `-m 3000 -d 5 -l 12000` | 384793 | 1.97s | 2.26s | 1.69s | >300s | 67.33s |
| `-m 20000 -d 5 -l 10500` | 400318 | 182.98s | 278.97s | 208.22s | >300s | >300s |
| `-m 65536 -c 3 -d 3` | 7537 | 0.08s | 0.07s | 0.08s | >300s | 212.86s |
| `-m 200 -d 5` | 1794700 | 3.17s | 3.13s | 3.16s | 3.17s | 3.18s |

- -t1 はノードごとに項を集め直すので、大きい場合は -t2 より遅い。-t2 は -t0 に近いが、途中の深さの出力の
  ためにノード一覧を保つ分だけ -t0 より少し遅い (-m 3000 -d 5 では -t0 より速い)。

- 最大メモリ (/usr/bin/time の最大常駐セットサイズ、括弧内は時間。nC3_64k-64bit-sort.dat、-g):

| 条件 | -t0 | -t1 | -t2 |
|---|---|---|---|
| `-m 200 -d 4 -l 12000` | 13.3 MB (0.02s) | 13.3 MB (0.02s) | 13.6 MB (0.02s) |
| `-m 3000 -d 4 -l 12000` | 13.4 MB (0.08s) | 13.4 MB (0.09s) | 13.9 MB (0.08s) |
| `-m 10000 -d 4 -l 12000` | 14.0 MB (0.32s) | 13.9 MB (0.43s) | 14.4 MB (0.35s) |
| `-m 65536 -d 4 -l 12000` | 19.0 MB (15.73s) | 19.1 MB (26.05s) | 19.1 MB (20.84s) |
| `-m 500 -d 5 -l 12000` | 13.3 MB (0.27s) | 13.3 MB (0.28s) | 13.7 MB (0.27s) |
| `-m 3000 -d 5 -l 12000` | 13.3 MB (1.89s) | 13.4 MB (2.17s) | 13.8 MB (1.64s) |
| `-m 20000 -d 5 -l 10500` | 14.8 MB (183.62s) | 14.9 MB (279.59s) | 15.2 MB (206.67s) |
| `-m 65536 -c 3 -d 3` | 19.1 MB (0.06s) | 19.0 MB (0.06s) | 19.1 MB (0.08s) |
| `-m 200 -d 5` | 13.2 MB (2.89s) | 13.2 MB (3.00s) | 13.6 MB (2.85s) |

- -t0/-t1/-t2 はほぼ同じ。-t2 は深さごとのノード一覧と項の配列 (G_dfs_node、G_dfs_term) の分、0.3〜0.5 MB 多い。

## 2026/12/07 高速化した -t1 を削除し、-t1 を元の実装に戻す (AtanList.cc, AtanList.h, AtanListInp.cc, AtanListOut.cc) [ClaudeCode加筆]
- 上の項目で作った新しい -t1 (main_loop_dfs_prune の mode 1) は、-t2 より遅くメモリも変わらないので不要と判断し削除した。
  -t1 は元の実装 (main_loop_collect) に戻し、-t11 は削除した (-t11 を指定するとエラー)。-t2 (高速化版) と -t12 (元の -t2) はそのまま。
- AtanListOut.cc: main_loop_dfs_prune(psize, start_depth, end_depth) の引数 mode と G_dfs_mode を削除し、
  -t2 の処理 (ノード一覧を広げながら term を集める) だけにした。説明のコメントも -t2 だけに直した。
- AtanList.cc: -t の検査から 11 を外し、-t1 では g_subset_trie を作らない (r2363 と同じく g_rev_bunkai_map を使う)。
  help から 11 の説明を消し、「2は -t0 と同じ枝刈りを使う。(2026/12/07 高速化。元の処理は12)」にした。
- AtanListInp.cc: 項の読み込みの条件から 11 を外した。AtanList.h: main_loop_dfs_prune の宣言を変更。
- 確認: -t1、-t2 の出力が -t12 と順番まで一致 (-m 3000 -d4 -l12000、-m 500 -d5 -l12000、-m 300 -c3 -d5 -z0、
  -m 200 -d4 -s1、-m 2000 -d4 -l15000 --exclude235)。AtanList_re での -t1、-t2 の再開 OK。4つの実行ファイルは警告なし。

## 2026/12/07 -t3 の高速化。元の実装は -t13 として残す (AtanList.cc, AtanList.h, AtanListInp.cc, AtanListOut.cc) [ClaudeCode加筆]
### 方針
- 元の -t3 (main_loop_trie2) は、今の組み合わせの部分集合に対応する BunkaiTrieRev のノードの子を全部集めて
  素数の順に並べ (TrieNext、-T の大きさの表)、子のある素数だけを次に加えていた。枝刈りが無いので -m が大きいと遅い。
- 新しい -t3 (main_loop_next_prune) は、同じ考え方を g_subset_trie で行い、-t2 と同じく -t0 の枝刈りの候補に絞る。
  結果行は元の -t3 と同じで、出力の順番も同じ。元の実装は -t13 で使える。

### 実装 (AtanListOut.cc)
- prune_next_rec(d, ...): prune_candidates() / prune_leaf_candidates() で候補を求め (d == r-2 で prune_base_build())、
  候補の素数に通し番号を付ける (G_nx_pos)。今のノード (G_dfs_node) の子のうち、素数が候補のものを集めて
  候補の番号で数え上げソートする (深さごとの表 G_nx_buf[d]、G_nx_begin[d]、要素は NextEnt = 子のノードと親の番号)。
  子の無い候補は飛ばす (その素数を含む term が無いので、その組み合わせと、それに素数を加えた組み合わせは
  bitmap 判定を通らない)。子のある候補ごとに -t2 と同じく term を集め、出力 (progress 行、print_l2) と再帰をする。
- -t2 との違いは、ノードごとに候補を二分探索 (find_child) するか、ノードの子を走査して候補に振り分けるか。
- G_dfs_node、G_dfs_node_bit、G_dfs_term、prune_dfs_progress() は -t2 と共用。--restart も -t2 と同じ。
- -T は使わない (-t13 だけが使う)。元の -t3 が出していた「trie_next_size = 」のコメント行は出さない。

### その他
- AtanList.cc: -t に 13 を追加。-t3 では g_subset_trie を作り、g_rev_bunkai_trie は -t12, -t13 で作る。
  help: 「2と3は -t0 と同じ枝刈りを使う。(2026/12/07 高速化。元の処理は12と13)」、13 の説明を追加。
  -T の説明を「-t13 (元の-t3) が使う内部表の大きさ」に変更。
- AtanListInp.cc: 項の読み込みで、-t3 は g_subset_trie に登録、-t13 は BunkaiTrieRev に登録。
- AtanList.h: main_loop_next_prune の宣言。

### 検証
- -t3 と -t13 (と -t2) の出力が順番まで一致: nC3_64k-64bit-sort.dat で -z0, -z3, -s0, -s1, -d1, -d15, -c3 -d3,
  -c3 -d5, -c4 -d6, --exclude235, -n13, -p two_squares_tb-10m.csv など18通り、nC3-e2-p32-m65536.dat、
  nC3-e256-p32-m3740.dat (3通り、-l で出力を数十万行に制限)。
- AtanList_re で -t3 の再開 (scratchpad/rs/check.py) がすべて OK。4つの実行ファイルは警告なし。
- 注意: nC3-e256-p32-m3740.dat は -l を付けないと -m 40 -d4 でも約7700万行 (6.8GB) を出力する。
  比較の途中で出力をファイルに保存してディスクが溢れたので、その後は出力を md5 で比べるようにした。
- 時間と最大メモリ (/usr/bin/time の最大常駐セットサイズ)。nC3_64k-64bit-sort.dat、-g、1回300秒で打ち切り。
  結果行は全ての -t で並べ替えると一致:

| 条件 | 結果行 | -t0 | -t2 | -t3 | -t13 (元の-t3) |
|---|---|---|---|---|---|
| `-m 3000 -d 4 -l 12000` | 27495 | 0.09s / 13.3 MB | 0.09s / 13.9 MB | 0.10s / 13.8 MB | 1.02s / 13.7 MB |
| `-m 10000 -d 4 -l 12000` | 38800 | 0.36s / 14.0 MB | 0.38s / 14.4 MB | 0.37s / 14.4 MB | 67.89s / 15.4 MB |
| `-m 65536 -d 4 -l 12000` | 72037 | 15.96s / 19.0 MB | 20.32s / 19.1 MB | 18.11s / 19.2 MB | >300s |
| `-m 500 -d 5 -l 12000` | 146272 | 0.33s / 13.1 MB | 0.33s / 13.5 MB | 0.33s / 13.6 MB | 0.35s / 13.2 MB |
| `-m 3000 -d 5 -l 12000` | 384793 | 2.01s / 13.4 MB | 1.79s / 13.8 MB | 1.88s / 13.9 MB | 32.83s / 13.7 MB |
| `-m 20000 -d 5 -l 10500` | 400318 | 185.46s / 14.8 MB | 209.07s / 15.3 MB | 193.68s / 15.2 MB | >300s |
| `-m 65536 -c 3 -d 3` | 7537 | 0.08s / 19.1 MB | 0.08s / 19.0 MB | 0.08s / 19.1 MB | 104.44s / 32.2 MB |
| `-m 200 -d 5` | 1794700 | 3.37s / 13.2 MB | 3.42s / 13.6 MB | 3.36s / 13.7 MB | 3.46s / 13.2 MB |
| `-m 1000 -c 4 -d 6 -l 9000` | 103631 | 2.69s / 13.2 MB | 2.08s / 13.7 MB | 2.13s / 13.8 MB | 6.63s / 13.4 MB |

- -t3 は -t0、-t2 とほぼ同じ時間とメモリ。-m 65536 -d4 と -m 20000 -d5 では -t2 より少し速い
  (子の無い候補を飛ばせるため)。-t13 は -m が大きいと遅く、-m 65536 -c3 -d3 ではメモリも多い (32.2 MB)。

## 2026/12/07 AtanList_mt, AtanList_mt_re: -t3 のマルチスレッド化 (AtanList.cc, AtanListOut.cc, README.md, README_en.md) [ClaudeCode加筆]
### 方針 (-t0 と同じ)
- 親スレッドが組み合わせの先頭部分を作り、最後の2個 (JOB が小さくなる所では最後の3個) の素数を作る処理を
  JOB として子スレッドに渡す。JOB の条件 (mt_dispatch_here())、progress 行、kill PID、--restart、出力ファイルは -t0 と同じ。
- 制限 (-o 必須、-g 常に有効、4 <= -c == -d) も -t0 と同じ。-t は 0 または 3 (それ以外は
  "ERROR: AtanList_mt supports -t0 and -t3 only.")。

### 実装 (AtanListOut.cc)
- G_mt_kind (0 または 3) で子スレッドが実行する探索を選ぶ。main_loop_next_prune() は --threads 2 以上なら
  G_mt_kind = 3 にして main_loop_mt() を呼ぶ。main_loop_mt() の親は prune_next_rec(0, ...) を実行する。
- prune_next_rec() の入口で mt_dispatch_here(d, first) を呼ぶ (prune_rec() と同じ)。
- 子スレッドは next_run_job() で、JOB の先頭部分の素数を順に find_child() で辿ってノード (G_dfs_node) と term を
  集め直し、prune_next_rec(len, ...) の続きを実行する。ノードの並びは親の prune_next_rec() と同じになる。
- -t3 の作業用の変数 (G_dfs_node, G_dfs_node_bit, G_dfs_term, G_nx_pos, G_nx_buf, G_nx_begin) を MT_TLS にし、
  初期化を next_tls_init() に分けた (子スレッドごとに呼ぶ)。
- prune_next_rec() の出力の部分: progress 行の判定を PROGRESS_SIGNAL_HERE() に変更 (AtanList では従来と同じ)。
  kill PID を受けたら子スレッドは MtStop を投げて JOB をやめる。調べた組み合わせの数を G_pl_total_counter、
  bitmap 判定を通らなかった数を G_pl_bitmap_skip_counter に数える (AtanList_mt の progress 行と集計行で使う)。

### 注意点
- AtanList_mt は -c == -d なので、-t3 の結果の行の集合は -t0 と同じ (途中の深さで出力する -t3 の特徴は使えない)。
  違いは速度だけで、下の表のとおり -t0 と同程度 (条件によってどちらかが速い)。
- progress 行と集計行の total, bitmap_skip, pass は、-t0 では枝刈りで飛ばした組み合わせも数える (total = C(n,r))
  が、-t3 では調べた組み合わせだけを数えるので total は -t0 より小さい (README に記載)。
- 子スレッドごとに G_dfs_term (MAX_TERM_SIZE 個の term) などを持つので、-t0 よりメモリを少し多く使う
  (8スレッドで約4 MB 多い)。
- --restart の素数 (r-3 または r-2 個) は -t0 と同じ。-t0 の progress 行の P を -t3 の再開に使っても同じ結果になる
  (JOB の作り方が同じ)。

### その他
- AtanList.cc: -t の検査と help (「AtanList_mt では -o が必須。-t は0か3。」)。
- README.md / README_en.md の 3.5.2: -t3 にも対応、-t3 の total の説明。

### 検証
- AtanList_mt -t3 と AtanList -g -t3 の結果行 (並べ替え) と atan_solve_call_count が一致 (scratchpad/mt/cmp.sh):
  -m 2000 -c4 -d4 -l 15000 (4スレッド)、-m 3000 -c4 -d4 -l 12000 (8)、-m 300 -c5 -d5 -l 20000 (3)、
  -m 500 -c4 -d4 -l 15000 (1)、nC3-e2-p32-m65536.dat -m 3000 (5)、-m 1000 -c6 -d6 -l 9000 (8)。
- AtanList_mt_re -t3: scratchpad/mt/rs/check.py (決まった P から再開) が3通りとも ALL OK、kill.sh (kill → 再開) が
  -m 12000 -c5 -d5 -l 12000 (8スレッド、3秒後と10秒後)、-m 40000 -c4 -d4 -l 15000 (3スレッド) で OK。
- AtanList_mt -t0 の結果は変わらない。AtanList の -t0, -t3 の出力が r2365 と同じ (4通り、md5)。
- 時間と最大メモリ (nC3_64k-64bit-sort.dat、AtanList_mt、-c = -d、8コアの PC):

| 条件 | 結果行 | -t0 1スレッド | -t3 1スレッド | -t0 8スレッド | -t3 8スレッド |
|---|---|---|---|---|---|
| `-m 3000 -d 4 -l 12000` | 26083 | 0.08s / 13.8 MB | 0.08s / 14.4 MB | 0.04s / 17.8 MB | 0.04s / 21.9 MB |
| `-m 65536 -d 4 -l 12000` | 69082 | 17.72s / 19.5 MB | 21.86s / 19.8 MB | 6.46s / 23.4 MB | 9.02s / 27.8 MB |
| `-m 3000 -d 5 -l 12000` | 357298 | 1.91s / 13.9 MB | 1.88s / 14.0 MB | 0.75s / 17.7 MB | 0.86s / 21.9 MB |
| `-m 20000 -d 5 -l 10500` | 370363 | 195.37s / 15.4 MB | 220.19s / 15.6 MB | 103.07s / 19.2 MB | 108.99s / 23.4 MB |
| `-m 1000 -d 6 -l 9000` | 78485 | 2.46s / 13.8 MB | 2.00s / 14.2 MB | 0.90s / 17.7 MB | 0.81s / 21.6 MB |

## 2026/12/08 AtanList_mt: JOB の作り方の変更 (3個の JOB を基本にし、待っている子スレッドがあれば分割) [ClaudeCode加筆]

### 背景 (LOG.txt 2026/12/08 の調査)
- 以前は JOB を長さ r-2 の先頭部分 (最後の2個の素数を作る処理) を基本にしていた。3個の JOB にする条件
  C(m,3) <= C(n/2,2) は枝刈りを考えない見積もりなので、大きい条件ではほとんど使われなかった。
- 枝刈りで大半の JOB は中身がほぼ空 (1個あたり数μs) で、-m 20000 -c5 -d5 -l 10500 では JOB が 2766万個になり、
  JOB ごとの mutex/条件変数の負担 (sys 128s) と親の逐次処理 (40s) のため、8スレッドでも 1スレッドの約1.9倍だった。

### 試したこと (採用しなかった方法)
- 全て3個の JOB: 大きい条件は速い (105s → 67s) が、小さい条件では JOB の大きさの偏りで遅くなる
  (-m 200 -d5: 1.7s → 2.3s、-m 1000 -d5: 4.7s → 6.3s、-m 200 -d6: 46s → 65s)。
  小さい素数を含む先頭部分の JOB が極端に重く、JOB の数が数百あっても1個の JOB が全体の時間を決める。
- 探索の前に長さ r-3 の先頭部分を数え、スレッド数 × 256 個以上なら3個の JOB: 上の -m 1000 -d5 (719個) や
  -m 200 -d6 (342個) で r-3 を選ぶと遅くなり、数では決められない。
- r-3 段目の候補の数が少ない先頭部分だけ3個の JOB: -m 200 -d5 では候補が16個以下でも重い JOB があり、効果がない。
- JOB の重さを前もって見積もるのは難しいので、実行中に分割する方法 (下) にした。

### 変更内容 (AtanListOut.cc)
- JOB は長さ r-3 の先頭部分 (最後の3個の素数を作る処理) を基本にした。mt_dispatch_here() の条件は
  `d == r-2 || (d == r-3 && !RESTART_ON_PATH())` (r-2 は --restart の再開位置が長さ r-2 のときだけ使う)。
  G_mt_job3_limit は削除。
- JOB の分割 (mt_split_here()): 長さ r-3 の JOB を実行中の子スレッドは、prune_rec() / prune_next_rec() の
  d == r-3 段目のループで、候補 i を G_pr_list[d] に入れた後に、JOB を待っている子スレッドがあるか
  (G_mt_idle > 0、atomic) を調べる。あれば、その候補と残りの候補を全て長さ r-2 の JOB にして置く
  (mt_push(d+1, true)。置き場の最大数を超えてもよく、待たない)。
  -t0 では候補の間の組み合わせの数 (prune_skip_range()) は分割した子スレッドが数えるので、total, bitmap_skip は
  分割しない場合と同じ。
- 子スレッドの終了条件: 以前は「親が JOB を作り終えて、置き場が空」で終了していた。分割で JOB が後から置かれる
  ので、「親が JOB を作り終えて、置き場が空で、実行中の JOB (G_mt_running) が無い」まで待つ。最後の JOB が
  終わった子スレッドが notify_all する。
- 終わっていない JOB (G_mt_pending) を、作った順の番号 (seq) の map から、先頭部分の辞書順 (MtJobLess、短い方が前)
  の set に変えた。分割した JOB は親の JOB より後に作るが、辞書順では親の JOB と次の JOB の間に入るため。
  分割した JOB (長さ r-3) は、残りの候補を置いた後も、実行した部分が終わるまで G_mt_pending に残る。
  そのため progress 行の primes= (終わっていない最も前の JOB) より前は全て終わっている、という性質は変わらない。
  G_mt_last_pushed も辞書順で最後のものにした。MtJob の seq は削除。
- 最後の集計行に分割で置いた JOB の数を加えた:
  `threads: jobs=N (last 3 primes: N3, split: NS), total=...`
- #include <map> を <set> に変更 (ENABLE_MULTITHREAD の部分)。

### その他
- README.md / README_en.md の 3.5.2: JOB の説明を変更。--restart の素数の個数 (r-3 または r-2 個) は変わらない。

### 検証
- AtanList -g と AtanList_mt の結果行 (並べ替え) と atan_solve_call_count が一致 (scratchpad/mt/cmp.sh、2 と 8スレッド、
  -t0 と -t3): -m 200 -c5 -d5、-m 1000 -c5 -d5、-m 3000 -c5 -d5 -l 12000、-m 1000 -c6 -d6 -l 9000、
  -m 65536 -c4 -d4 -l 12000、-m 100 -c6 -d6 -l 8000。
- AtanList_mt_re: check.py (決まった P から再開) が -t0/-t3 で -m 1000 -c5 -d5 -l 9000、-m 400 -c4 -d4 とも ALL OK。
  kill.sh (kill → progress 行の P で再開) が -m 65536 -c4 -d4 -l 12000 (1, 3秒後) と -m 3000 -c5 -d5 -l 12000
  (0.2, 0.4秒後) で OK。分割した JOB の先頭部分 (例 P=5,13, や 5,13,17,) からの再開も含む。
- -m 20000 -c5 -d5 -l 10500 の -t0 と -t3 の結果行が同じ (370363行、md5 一致、以前と同じ行数)。
- 時間 (nC3_64k-64bit-sort.dat、8スレッド、i5-1135G7 = 物理4コア/8スレッド。「以前」は r2366):

| 条件 | 以前 -t0 | 変更後 -t0 | 以前 -t3 | 変更後 -t3 |
|---|---|---|---|---|
| `-m 20000 -c5 -d5 -l 10500` | 103〜108s (CPU 683%, sys 128s) | 65.1s (CPU 786%, sys 1.3s) | 109.0s | 75.3s |
| `-m 65536 -c4 -d4 -l 12000` | 7.6s | 5.6s | 9.0s | 7.3s |
| `-m 3000 -c5 -d5 -l 12000` | 0.84s | 0.48s | 0.84s | 0.46s |
| `-m 1000 -c6 -d6 -l 9000` | 0.99s | 0.62s | 0.94s | 0.56s |
| `-m 1000 -c5 -d5` | 4.66s | 3.70s | 4.62s | 4.58s |
| `-m 200 -c5 -d5` | 1.71s | 1.72s | 1.72s | 1.71s |
| `-m 200 -c6 -d6` | 46.9s | 45.6s | 45.5s | 45.5s |
| `-m 3000 -c4 -d4 -l 12000` | 0.06s | 0.05s | 0.05s | 0.05s |

- 「以前」の上の2行は r2366 の測定、下の6行は scratchpad の試験版で2個の JOB だけにした場合 (r2366 とほぼ同じ JOB)。
- -m 20000 -c5 -d5 -l 10500 の JOB の数: 2766万個 → 33.8万個 (3個の JOB 16.0万個、分割 17.8万個)。
  最大メモリは 20.6 MB (-t0)、24.9 MB (-t3) で以前とほぼ同じ。
- 1スレッドの 197s に対して 65s (約3倍)。この PC では物理4コアとクロック低下のため、これが上限に近い。

## 2026/12/08 AtanTerm::prime の型を int から int32_t に変更 [ClaudeCode加筆]
- AtanList.h の class AtanTerm:
  - ATAN_TERM_MEMORY_COMPLEX 側 (使用中): `int *prime` → `int32_t *prime`、`static int *prime_buffer` → `static int32_t *prime_buffer`、
    memalloc() の `new int[ATANTERM_ALLOCATE_SIZE]` → `new int32_t[ATANTERM_ALLOCATE_SIZE]`。
  - #else 側: `int prime[MAX_DEPTH]` → `int32_t prime[MAX_DEPTH]`。
  - 「番号は int で足りる」のコメントを int32_t に変更。
- AtanList.cc: `int *AtanTerm::prime_buffer` の定義を `int32_t *` に変更。
- prime の値は素数表 a_plist の番号 (2^32 未満の素数は約2億個なので 2^31 未満)。
- 変更しなかったもの: prime に値を入れる calc_sign() の BunkaiPrime (vector<int>、素数の番号と符号の両方に使う)、
  prime を読む gen_sign_list() (a_plist[at.prime[k]] の添字として使うだけ)。int と int32_t は同じ大きさなので
  変換は起きない。
- 確認: この環境 (Linux, g++) では int と int32_t は同じ型なので、出力は変わらない。r2368 のソースからビルドした
  AtanList と、-t0/-t1/-t3/-t13、-s0/-s1/-s2、-g あり/なし の8通りで出力が一致 (md5)。

## 2026/12/08 AtanList_mt: AtanTerm の prime, sign を削除、-s2 を無効にして -s1 をデフォルトに [ClaudeCode加筆]

### 理由
- AtanTerm::prime (term の素数の番号) と sign (符号) は、-s2 の符号の表を作る gen_sign_list() でだけ使う
  (-s0, -s1 では使わない)。AtanList_mt ではメモリを節約するため、これらを持たないようにした。

### 変更内容 (全て ENABLE_MULTITHREAD を定義したときだけ。AtanList, AtanList_re は変わらない)
- AtanList.h: class AtanTerm の `#ifdef ATAN_TERM_MEMORY_COMPLEX` の前に `#ifdef ENABLE_MULTITHREAD` の場合を追加し、
  prime, sign, prime_buffer, pb_len, sign_buffer, sb_len, memalloc() を持たない (コンストラクタは x, u, logatan だけ
  初期化)。calc_sign() の宣言も除いた。AtanTerm の大きさは 40バイトから 24バイトになる (x, u, logatan のみ)。
  -s2 のときに calc_sign() が確保していた素数と符号のバッファ (term ごとに 素数の数 × 5 + 1 バイト) も無くなる。
- AtanList.cc:
  - g_solver_select のデフォルトを 1 にした (AtanList_mt のみ)。
  - -s2 を指定すると "ERROR: AtanList_mt does not support -s2." で終了する。
  - help の -s: 「1: ... (デフォルト)」とし、2 は表示しない (下の 2026/12/08 help の項)。
  - AtanTerm::prime_buffer などの静的メンバの定義を除いた。
- AtanListInp.cc: AtanTerm::calc_sign() の定義と、読み込み時の `if(g_solver_select == 2) at.calc_sign(...)` を除いた。
- AtanListOut.cc: gen_sign_list() と、それを使う -s2 の処理 (pari_gp_offload_print() の符号の表、atan_solve_wap() の
  atan_solver2_idx / atan_solver2_str) を除いた。
- README.md / README_en.md 3.5.2: -s2 が使えないことと -s1 がデフォルトであることを追記。

### 注意
- AtanList_mt の出力は atan_solver1([X...], [P...]); の行になる (以前のデフォルトは atan_solver2(..., [S...]);)。
  gp で処理した結果 (公式) は -s1 と -s2 で同じだが、-s1 は PARI で x+iu を素因数分解するので gp 側の処理は遅くなる。
- --restart の progress 行の primes= は -s に依存しないので、以前の AtanList_mt_re の中断から -s2 で再開することは
  できない (-s2 はエラー)。-s1 で再開すれば、結果の行は atan_solver1 の形式になる。

### 検証
- AtanList (ENABLE_MULTITHREAD なし) の出力が r2370 と同じ (md5): -t0/-t1/-t3/-t13、-g -s1/-s2、PARI を呼ぶ -s1/-s2 の8通り。
- AtanList_mt -s1 (1 と 8スレッド、-t0 と -t3) の結果行が AtanList -g -s1 と一致 (4条件 × 2 × 2 = 16通り)。
  -s を省略した結果が -s1 と同じ。-s2 はエラー終了 (exit 1)。
- AtanList_mt_re: check.py (-t0, -t3) ALL OK、kill.sh OK。
- 最大メモリ (-m 65536 -c4 -d4 -l 12000、8スレッド): 変更前の -s2 (以前のデフォルト) 25.4 MB、変更前の -s1 24.2 MB、
  変更後 22.5 MB。-l 20000 では 25.9 MB / 25.3 MB / 24.0 MB。時間は計測のばらつき (約1秒) の範囲で変わらない。

## 2026/12/08 AtanList_mt: 使えないオプションを help に表示しない [ClaudeCode加筆]
- AtanList.cc の help(): ENABLE_MULTITHREAD を定義したときだけ、AtanList_mt で使えないものを表示しない。
  - -s: 2 (-s2) を表示しない。1 に「(デフォルト)」を付ける。
  - -t: 0 と 3 だけ表示する。3 の説明の後の「2と3は -t0 と同じ枝刈りを使う。(2026/12/07 高速化。元の処理は12と13)」は
    「0と同じ枝刈りを使う。」(英語: "Uses the same pruning as 0.") に変えた。1, 2, 10, 12, 13 は表示しない。
  - -T (-t13 でだけ使う): 表示しない。-T の解析は変えていない (指定しても AtanList_mt では何も起きない)。
- 途中で「AtanList_mt では使えない。」と表示する案で実装したが、ユーザーの指示で表示しない方針に変更した。
- 確認: AtanList -h の表示が変更前 (r2370) と同じ (日本語、英語)。日本語は40文字以下、英語は80文字以下。

## 2026/12/08 AtanList_mt: 親スレッドの出力ファイル名の先頭に mt000 を付ける [ClaudeCode加筆]
- AtanList_mt / AtanList_mt_re では、親スレッドの出力 (ヘッダ、progress 行、集計行、#EOF 行) を、-o のファイル名の
  ディレクトリを除いた部分の前に "mt000" を付けたファイルに書く。例: -o out.dat → mt000out.dat、
  -o dir/out.dat → dir/mt000out.dat。以前は out.dat そのものに書いていた。子スレッドの mt001out.dat, ... と並ぶ。
- --threads 1 (子スレッドを使わない) でも同じく mt000out.dat に書く (結果の行もこのファイル)。
- AtanList.cc: mt_file_name(id) を追加 (AtanListOut.cc の mt_child_file_name() を移して、番号 0 も使えるようにした)。
  -o の検査の後で output_file を mt_file_name(0) に置き換えるので、入力ファイルや素数表と同じファイルかの検査、
  freopen() は mt000 付きの名前に対して行う。
- AtanListOut.cc: 子スレッドのファイル名は mt_file_name(i+1)。子スレッドのファイルの先頭行の
  "(parent output file: ...)" も mt000 付きの名前にした。
- help (--threads): 「結果は mtNNNファイル名 に出す。(NNN は3桁のスレッド番号。000 は親スレッド)」
  「例: -o out.dat → mt000out.dat, mt001out.dat」(英語も)。
- README.md / README_en.md 3.5.2: 親スレッドのファイル名、--restart の例 (mt000out1.dat) を変更。
- 確認: --threads 3 で mt000out.dat〜mt003out.dat ができ、集計行は mt000out.dat にある。ディレクトリ無しの -o o.dat で
  mt000o.dat。結果の行は AtanList -g -s1 と一致。AtanList (ENABLE_MULTITHREAD なし) は変わらない。

## 2026/12/08 AtanList_mt: --threads の help に -o のファイル名の説明を加筆 [ClaudeCode加筆]
- AtanList.cc の help() の --threads (AtanList_mt のみ): 以前の「結果は mtNNNファイル名 に出す。…」の3行を、
  次の内容に書き換えた (英語も同じ内容)。
  - -o file の file には出力せず、file の前に mtNNN (3桁のスレッド番号) を付けたファイルに出す。
  - mt000file は親スレッド (ヘッダ、progress 行、集計行と #EOF 行)、mt001file, ... は子スレッドの結果。
  - --threads 1 では結果も mt000file に出す。
  - ディレクトリ付きの file なら、そのディレクトリの中に作る。
  - 例: -o out.dat → mt000out.dat, mt001out.dat, ...、-o dir/out.dat → dir/mt000out.dat, ...
- 日本語は1行40文字以下 (最長33文字)、英語は80文字以下 (最長63文字)。AtanList の help は変わらない。

## 2026/12/08 AtanList_mt: help に -s のデフォルトの変更と -s2 が使えないことを表示 [ClaudeCode加筆]
- AtanList.cc の help() (AtanList_mt のみ):
  - --threads の説明に「-s のデフォルトは2から1に変更。」(英語: "The default of -s is changed from 2 to 1.") を追加。
  - -s の説明に「2: AtanList_mtでは利用できない。」(英語: "2: Not available in AtanList_mt.") を追加。
    r2372 では -s2 を表示しない方針にしたが、ユーザーの指示で -s2 だけは使えないことを表示する。
    (-t の 1, 2, 10, 12, 13 と -T は引き続き表示しない。)
- 依頼の文面は「デフォルトが3から2に変更」だったが、実際の変更 (AtanList の 2 → AtanList_mt の 1) に合わせて
  「2から1」とした。
- AtanList の help は変わらない。日本語40文字以下、英語80文字以下。
- AtanList_mt_re (ENABLE_RESTART も定義) では、help のプログラム名を AtanList_mt_re にする (ユーザーの指示)。
  最初は -s2 の行を #ifdef ENABLE_RESTART で切り替えたが、ユーザーの提案で、名前を直書きせず help() の引数 prog
  (argv[0]) からディレクトリを除いた名前 (pname) を表示するようにした。対象は --threads の
  「pname では -o が必須。-t は0か3。」(英語: "pname requires -o. ...") と -s の「2: pnameでは利用できない。」
  (英語: "2: Not available in pname.")。そのため --threads の help を3つの uout << に分けた (表示は同じ)。
  プログラムの名前を変えると、その名前が表示される (名前が長いと1行の文字数の制限を超えることがある)。
- main() のエラーメッセージ4つ (-s2、-o が無い、-t が0と3以外、-c と -d) も、argv[0] からディレクトリを除いた
  名前 (pname) を表示する。例: "ERROR: AtanList_mt_re requires -o file."。
- 子スレッドのファイルの先頭行の "AtanList_mt child thread ..." (AtanListOut.cc) は、プログラム名を大域変数で
  渡す必要があるので変えていない (ユーザーの指示)。

## 2026/12/08 AtanTerm::calc_sign のループを統合、signa_l を const にした [ClaudeCode加筆]
- AtanListInp.cc の AtanTerm::calc_sign (-s2 で使う。AtanList_mt には無い):
  - 以前は、1つ目のループで各素数の符号を求めて signa_l[i] を直接反転し、2つ目のループで signa_l[i] の範囲
    (-120〜120) を検査して sign[i], prime[i] に格納していた。
  - 1つのループにまとめた。符号付きの指数は局所変数 int t = signa_l[i] で持ち、t を反転して範囲を検査し、
    sign[i] = t, prime[i] = prime_l[i] に格納する。signa_l は書き換えないので、引数を const BunkaiPrime & にした
    (AtanList.h の宣言も変更)。呼び出し側 (str_to_atan_term) は calc_sign の後で signa_l を使っていないので、
    結果は変わらない。
  - 局所変数 t と名前が重なるため、gmp の値の参照 (const mpq_class &t = get_gmp()) の名前を g に変えた。
  - 範囲の検査が符号の判定の直後になったので、範囲外の場合はより前の素数で exit(1) する (どちらもエラー終了)。
  - 内部エラー "Likely a bug" で表示する signa_l は、以前は途中まで符号を反転した値だったが、反転前の値になる。
- 確認: AtanList -s2 の出力を BASE 版と md5 で比較して一致 (-m 3000 -c3 -d3、-c4 -d4、-c4 -d4 -t1、-m 5000 -c5 -d5 -l 10500)。

## 2026/12/08 AtanTerm: prime と sign を private にし、sign[0] を要素数にした [ClaudeCode加筆]
- AtanList.h の AtanTerm (AtanList_mt には prime と sign が無いので対象外):
  - prime と sign を private にした (ATAN_TERM_MEMORY_COMPLEX の有り/無しの両方)。外からは次のメンバ関数で読む。
    - int get_size(): 素数の個数 n (sign[0]) を返す。
    - int32_t get_prime(int k): k = 0〜n-1 番目の素数の番号 (素数表 a_plist の番号) を返す (prime[k])。
    - int8_t get_sign(int k): k = 0〜n-1 番目の符号付きの指数を返す (sign[k+1])。
    - get_prime(), get_sign() の引数が範囲外 (k < 0 または k >= n) なら "ERROR(internal): Out of range." と
      発生場所 (ERROR_INTERNAL_WHERE) を表示して exit(1) する (private の check_range())。
    - 最初は get_sign(0) を要素数、get_prime(k) を 1 から数える仕様にしたが、ユーザーの指示で引数を 0 から数え、
      範囲を検査するようにした。
  - sign の並びを変更: 以前は sign[0]〜sign[n-1] がデータで sign[n] が終端の 0 (番兵) だった。
    今は sign[0] が要素数 n で、sign[1]〜sign[n] がデータ。長さは以前と同じ n+1 なので、メモリは変わらない。
  - memalloc(sls): ATAN_TERM_MEMORY_COMPLEX 版は終端の 0 の代わりに sign[0] = sls (要素数) を入れる。
    固定長の配列の版 (ATAN_TERM_MEMORY_COMPLEX 無し) は何もしなかったが、sign[0] = sls を入れるようにした。
- AtanListInp.cc の calc_sign: sign[i] = t を sign[i+1] = t に変更 (sign[0] は memalloc() で入れる)。
- AtanListOut.cc の gen_sign_list (-s2 の符号の表):
  - 以前は at.prime[k], at.sign[k] を直接読み、k を進めた後に at.sign[k] == 0 (終端) で抜けていた。
  - 今は n = at.get_size() を読み、k = 0〜n-1 について at.get_prime(k), at.get_sign(k) を読む。k >= n でループを抜ける。
  - 以前は素数を1つも持たない term (n = 0) でも at.prime[0] (未設定の値) を一度読んでいたが、今は読まない。
- 確認: AtanList -s2 の出力を BASE 版 (r2376) と md5 で比較して一致 (-m 3000 -c3 -d3、-c4 -d4、-c4 -d4 -t1、
  -c4 -d4 -g)。ATAN_TERM_MEMORY_COMPLEX を外してビルドした版でも一致。make で4つのプログラムとも警告なし。

## 2026/12/08 AtanTerm: prime_buffer, pb_len, sign_buffer, sb_len を private にした (ユーザーの修正) [ClaudeCode加筆]
- AtanList.h の AtanTerm (ATAN_TERM_MEMORY_COMPLEX 版): memalloc() の中でだけ使う静的メンバ prime_buffer, pb_len,
  sign_buffer, sb_len を、prime, sign と同じ private の部分に移した (ユーザーによる修正)。
  AtanList.cc の定義 (int32_t *AtanTerm::prime_buffer = NULL; など) は private でも書けるので変更なし。
- make で4つのプログラムとも、エラー・警告なし。動作は変わらない。

## 2026/12/08 AtanTerm: set_size(), set_prime(), set_sign() を追加、memalloc() を private にした [ClaudeCode加筆]
- AtanList.h の AtanTerm (AtanList_mt には無い) に次のメンバ関数を追加した。
  - void set_size(unsigned n): 素数の個数 n を設定し、prime と sign の領域を確保する (memalloc(n) を呼ぶ。
    sign[0] = n も memalloc() で入れる)。n > MAX_DEPTH なら "ERROR(internal): Out of range." で終了する
    (固定長の配列の版の大きさが MAX_DEPTH のため。calc_sign では事前に MAX_DEPTH 未満を検査している)。
  - void set_prime(int k, int32_t p): prime[k] = p。
  - void set_sign(int k, int8_t s): sign[k+1] = s。
  - set_prime(), set_sign() は get_prime(), get_sign() と同じく k = 0〜n-1 で、範囲外なら check_range() で
    "ERROR(internal): Out of range." を表示して exit(1) する。
- memalloc() は set_size() からだけ呼ぶので private にした (ATAN_TERM_MEMORY_COMPLEX の有り/無しの両方)。
- AtanListInp.cc の calc_sign: memalloc(signa_l.size()) → set_size(signa_l.size())、sign[i+1] = t → set_sign(i, t)、
  prime[i] = prime_l[i] → set_prime(i, prime_l[i]) に変更。prime, sign を直接書く箇所は無くなった。
- 確認: make で4つのプログラムとも警告なし。AtanList -s2 の出力の md5 が r2376 と一致 (-m 3000 -c3 -d3、
  -c4 -d4、-c4 -d4 -t1、-c4 -d4 -g)。ATAN_TERM_MEMORY_COMPLEX を外してビルドした版でも一致。

## 2026/12/08 ソースコードのクリーンアップ (動作は変えない) [ClaudeCode加筆]
通常の出力は r2380 と同じ。変わるのは内部エラーの文字列の誤字と、--exclude235 の SKIP 表示の1か所だけ。

### コンパイラの警告 (-Wextra の unused parameter) の対応
- AtanList.cc: シグナルハンドラ progress_signal(), term_signal() の使わない引数 sig の名前を省いた。
- AtanListOut.cc: mt_dispatch_here(int d, int first) の使わない引数 first を削除した (呼び出し2か所も)。
- 4版 (AtanList, _re, _mt, _mt_re) とも -Wall -Wextra で警告なし。

### 使われていないコードの削除
- AtanList.h:
  - コメントにしてあった宣言や定義を削除した。
    - #define MAP_TRIE, DEFAULT_GMP_BIT、atan_solver2_64bit の宣言。
    - AtanTerm::to_str(str_x, str_u, ...)、typedef vector<AtanTerm> AtanUXMap。
    - Pi2n1Map / g_pi2n1_map。
    - BunkaiTrieRev の insert(int[]...), find() 3種類, find(const int[])。
    - g_plist, g_unroll_term_list, g_plist_offset, g_skip_sub_group の宣言。
  - どこからも呼ばれていない BunkaiTrieRev::print() と friend 宣言を削除した。dump_BunkaiMap() の宣言も削除した。
  - インクルードガード (#ifndef ATAN_LIST_H) の #endif が途中にあり、後半がガードの外だったので、#endif をファイルの終わりに移した。
- AtanList.cc:
  - コメントにしてあった g_pi2n1_map, g_unroll_term_list, g_skip_sub_group を削除した。
  - デバッグ出力の //cout を削除した。
  - 実行されない if(... && 0) の dump_BunkaiMap() と g_rev_bunkai_trie->print() を削除した。
  - 最小の素数の番号 plist_offset を求めるループを、最初に見つけたところで break するようにした。g_pi2n1_map の削除で、フラグ flag_stat_plist は不要になった (結果は同じ)。
- AtanListInp.cc:
  - 呼ばれなくなった dump_BunkaiMap() と BunkaiTrieRev_print_aux() を削除した。
  - コメントにしてあったデバッグ出力 (//cout, //printf, //cerr) を削除した。
- AtanListOut.cc:
  - コメントにしてあった次のものを削除した。
    - str_term_list の宣言。
    - prune_skip_block()。
    - デバッグ出力の //cout。
  - exit(1) の後の到達しない return を削除した。
  - main_loop_collect_aux() の、値を読まない print_l_counter を削除した。

### コメントの整理
- 実際のコードと合わなくなったコメントを直した。
  - AtanList.cc 冒頭: ATAN_TERM_MEMORY_COMPLEX の説明「終端を *sign がゼロ…」を「sign[0] に要素数 n」にした。
  - AtanList.h: build_leaf() を prune_build_leaf_count() にした。g_subset_trie の対象を -t0 から -t0/-t2/-t3 にした。g_plist を a_plist にした。-T の説明は「trieその(2)…すnる」の誤字を直し、-t13 用と明記した。
  - AtanListInp.cc: 重みの説明「1.5倍」を「-w の値 (デフォルト1.5) 倍」にした。g_subset_trie の対象を -t0/-t2/-t3 にした。
  - AtanListOut.cc:
    - 宙に浮いていた「返り値」の説明を atan_solve_wap() の前に移した。
    - gen_sign_list の「二つのループを統合してはいけない」の理由を、今の実装に合わせて直した。
    - 「チェックポイント」を「progress 行」にした。
    - 「nCr の r を 1〜r まで」を「-c から -d まで」にした。
    - 解決済みのデバッグメモ (「結果違う:解決済み」「結果が違う。 -> 治った。」と、存在しない /work/... のコマンド例) を削除した。
    - 誤りの「// unuse start_depth;」を削除した。
    - H26.11.16 のメモの g_pi2n1_map を pi2n1_index() にし、AtanList-big が廃止された版であることを注記した。
- 機械的な書き換えだけを記録した履歴コメント (「int から uint32_t に変更」「%d から %u に変更」「発生場所を表示」「checkpoint から progress に改名」「文面を修正」「default をデフォルトに統一」など) を削除した。履歴は CHANGELOG.md にある。

### 重複コードの共通化
- AtanList.h にマクロを2つ追加した。
  - ERROR_INTERNAL_EXIT(...): 内部エラー。cerr << ...; ERROR_INTERNAL_WHERE(); exit(1); をまとめたもの。発生場所に呼び出し側の __LINE__, __func__ を使うので、関数ではなくマクロにした。
  - ERROR_EXIT(...): 利用者向けのエラー。cerr << ...; exit(1);。
  - どちらも do { } while(0) の形で、引数は cerr << に続けて書く式。
  - 内部エラー約35か所、利用者向けエラー約30か所を置き換えた。本体が1文になった { } は外した。
  - "abc" << "\n" は "abc\n" にした (出力は同じ)。
  - get_x(), get_u() の「gmp stored / not initialized」は、条件演算子で1つの ERROR_INTERNAL_EXIT() にした。
  - calc_sign() の数学的エラーは、表示が複数の文なので、従来どおり ERROR_INTERNAL_WHERE(); exit(1); のまま。
- -t1, -t12, -t13 (main_loop_collect, main_loop_trie, main_loop_trie2) で同じだった処理を、関数にした。
  - legacy_progress_primes(): progress 行の先頭。
  - legacy_emit(): 集めた term を G_Term_Bitmap_list に写して print_l2() を呼ぶ。
  - legacy_add_terms(): term の追加。多すぎるときのメッセージは従来の2種類をそのまま引数で渡す。
  - legacy_setup() / legacy_cleanup(): G_work_list と G_bitmap_list の確保と解放。
- -t2, -t3 (prune_dfs_rec, prune_next_rec, AtanList_mt の next_run_job) で同じだった処理を、関数にした。
  - dfs_add_node(): ノードを積み、その term を集める。内側のループなので static inline __attribute__((always_inline)) にした。
  - dfs_candidates(): 候補の計算。
  - dfs_tls_init(): G_dfs_* の用意。next_tls_init() からも呼ぶ。
- 内部エラーの発生場所の表示は、共通化した関数の名前・行になる (エラーのときだけ)。

### 実行時の文字列の修正 (ユーザーの選択)
- 内部エラーの誤字を直した。
  - inistalized / inisialized を initialized にした。
  - unit64 を uint64 にした。
  - conver error を convert error にした。
  - un-initalized を uninitialized にした。
- ts_list の内部エラーの "plsize" を "psize" にした (変数名に合わせた)。
- --exclude235 の SKIP 表示の "(option -exclude235)" を "(option --exclude235)" にした。

### 行数
- AtanList.h: 1086 → 860
- AtanList.cc: 1077 → 1001
- AtanListInp.cc: 759 → 634
- AtanListOut.cc: 2287 → 2159

### 確認
- r2380 の4版と、次の56条件で出力を比較して全て一致した。
  - -t0, 1, 2, 3, 10, 12, 13 と -T、-s0, 1, 2、-g、-c3, -c4。
  - help の日本語と英語。
  - AtanList_mt と AtanList_mt_re の --threads 1 と --threads 4。
- --threads 4 では、子スレッドのファイルごとの atan_solve_call_count が、スレッドへの割り振りによって毎回変わる。合計は一致した。
- -t2, -t3 の速度は変わらない。3k-all-64k-all.dat -m 3000 -c5 -d5 -l 9000 -g で、2回ずつ計測した。
  - -t2: 35.9 秒前後 (r2380 も同じ)。
  - -t3: 36.1 秒前後 (r2380 は 36.0〜36.5 秒)。

## 2026/12/08 不適切な関数名・変数名の変更 (動作は変えない) [ClaudeCode加筆]
名前と中身が合わないもの、意味が分かりにくいもの、付け方が揃っていないものを変更した (ユーザーの指示)。
対象は AtanList.h, AtanList.cc, AtanListInp.cc, AtanListOut.cc。g_non_inv_integer_weight だけは定義のある pari_atan_solve.c も変更した。
置き換えは文字列・文字リテラルの中を除いて行い、コメント中の名前も新しい名前にした。
出力は変わらない。内部エラーの文字列だけは、次の3つを新しい名前に合わせた。
- "bad g_use_trie" → "bad g_search_mode"
- "signa_l = " → "expo_l = "
- "too short ts_list" → "too short G_ts_list"

### 名前と中身が食い違っていたもの
| 旧 | 新 | 理由 |
|---|---|---|
| g_use_trie | g_search_mode | -t の探索方式 (0,1,2,3,10,12,13)。trie を使わない方式も含む |
| g_atanux_map, AtanUXMap | g_atan_terms, AtanTermList | map ではなく配列 (ChunkVector) |
| g_flag_non_inv_integer_weight_log, NON_INV_INTEGER_WEIGHT_LOG | g_non_inv_integer_weight, NON_INV_INTEGER_WEIGHT | フラグではなく重み (-w, double) |
| AtanTerm::logatan, calc_log(), get_log(), Term_Bitmap::logatan, G_logatan, a_logatan, save_logatan | cost, calc_cost(), get_cost(), cost, G_cost, a_cost, save_cost | 中身は「1万桁計算に必要な項数」の評価値 (コスト)。log や atan の値ではない |
| signa_l (AtanListInp.cc) | expo_l | 読み込み時は素因数の指数 (符号は calc_sign() で付く) |

### 意味が分かりにくかったもの
| 旧 | 新 |
|---|---|
| g_min_num, DEFAULT_MIN_NUM | g_min_x_over_u, DEFAULT_MIN_X_OVER_U (-f) |
| g_log_limit, g_log_limit_inp | g_cost_limit (-l), g_term_cost_limit (-L) |
| g_MAX_U | g_max_u (-e) |
| G_n, G_r (-t1/-t12/-t13) | G_prime_count, G_max_depth |
| G_pr_r, G_pr_nn (-t0/-t2/-t3 の枝刈り) | G_pr_depth, G_pr_prime_end |
| print_l(), print_l2() | solve_combination(), solve_collected_terms() |
| print_l_progress(), print_l_collect_trie() | combination_progress(), collect_terms_trie() |
| G_print_l_prime_list, G_print_l_prime_list_size | G_solve_prime_list, G_solve_prime_list_size |
| g_cmt | g_comment_prefix |
| main_loop_collect(_aux) | main_loop_t1(_aux) |
| main_loop_dfs_prune, main_loop_next_prune | main_loop_t2, main_loop_t3 |
| main_loop_trie(_aux), main_loop_trie2(_aux) | main_loop_t12(_aux), main_loop_t13(_aux) |
| dfs_add_node, dfs_candidates, dfs_tls_init, prune_dfs_progress | t23_add_node, t23_candidates, t23_tls_init, t23_progress (-t2 と -t3 で共通) |
| G_dfs_node, G_dfs_node_bit, G_dfs_term, G_dfs_start_depth | G_t23_node, G_t23_node_bit, G_t23_term, G_t23_start_depth |

- -t0/-t10 の main_loop() と、-t2 だけで使う prune_dfs_rec() はそのまま。
- progress 行の文字列 "print_l_counter=" と、局所変数 print_l_counter はそのまま (出力が変わるため)。

### 付け方が揃っていなかったもの
| 旧 | 新 |
|---|---|
| a_plist, a_plist_offset | g_plist, g_plist_offset (a_ は引数と紛らわしい) |
| ts_list (AtanListInp.cc の static) | G_ts_list |
| G_Term_Bitmap_list, G_Term_Bitmap_list2 | G_term_bitmap_list, G_term_bitmap_work (-t1/-t12/-t13 の作業用) |
| cmp_Term_Bitmap, cmp_Trie_Next | cmp_term_bitmap, cmp_trie_next |
| G_mt_jobs3 | G_mt_jobs_r3 |
| term_signal (ハンドラ), term_signal_received(), exit_if_term_signal(), g_flag_term_signal | sigterm_handler, sigterm_received(), exit_if_sigterm(), g_flag_sigterm (「term」が項と紛らわしい) |
| progress_signal (ハンドラ) | progress_signal_handler |
| is_seisu_gyakusu() | is_inverse_integer() |
| BunkaiPrime, BunkaiMapRev, BunkaiTrieRev | PrimeIdxList, PrimesTermMap, PrimesTermTrie |
| g_rev_bunkai_map, g_rev_bunkai_trie | g_primes_term_map, g_primes_term_trie |
| G_bunkai_prime_list, G_bunkai_prime_trie | G_comb_primes_list, G_comb_trie_nodes |
| ReadBunkaiMap(), str_insert_BunkaiMap() | ReadTermTable(), str_insert_term() |

- 型名 Term_Bitmap, TrieNext, SubsetTrie, ChunkVector はそのまま。
- pari_atan_solve.c, atan_solve.gp の logatan (PARI/GP 側の変数) と、gp の flag_non_inv_integer_weight_log は別のものなので変えていない。

### 確認
- make で4版とも警告なし。ATAN_TERM_MEMORY_COMPLEX を外した版も、構文チェックで警告なし。
- r2380 の4版と56条件で出力を比較して、全て一致した。
- --threads 4 は、次の2つを除いて比較した。
  - 子スレッドのファイルの先頭行にある、親の出力ファイル名。
  - スレッドごとの呼び出し回数。スレッドへの割り振りで毎回変わる。

## 2026/12/08 名前の変更 (2回目) [ClaudeCode加筆]
前回の名前の変更の後、ユーザーの指示で次の名前を変えた。置き換えの方法は前回と同じで、文字列・文字リテラルの中は除いている。
変わる表示は1つだけで、-t12, -t13 の progress 行 (kill -USR2 のときだけ表示) の "print_l_counter=" が "comb_counter=" になる。

### 前回の変更で取り残された名前
| 旧 | 新 |
|---|---|
| G_pl_total_counter, G_pl_bitmap_skip_counter | G_comb_total_counter, G_comb_bitmap_skip_counter (pl は print_l の略だった) |
| print_l_counter (-t12, -t13 の局所変数) | comb_counter。progress 行の表示 "print_l_counter=" も "comb_counter=" に変更 |
| G_cost (enum_term_subsets の中の項のコストの合計) | G_cost_sum |

### 意味が分かりにくかった名前
| 旧 | 新 |
|---|---|
| atan_solve_wap() | atan_solve_wrap() (wap は wrap の書き誤り) |
| main() の局所変数 max, min | max_prime, min_prime (std::max, std::min と紛らわしい) |
| SubsetTrie::tp_off, tp_len, tp_pool | term_primes_off, term_primes_len, term_primes_pool (term の素数の列) |
| SubsetTrie::top_off, top_list | prime_terms_off, prime_terms_list (素数を含む term の一覧) |
| G_mt_kind | G_mt_search_mode (AtanList_mt の -t の方式。0 か 3) |

### 付け方の不揃い
| 旧 | 新 |
|---|---|
| LoadPrimeTable(), UseBuiltinPrimeTable(), ReadTermTable() | load_prime_table(), use_builtin_prime_table(), read_term_table() |
| PariInit() (pari_atan_solve.c) | pari_solver_init()。PARI のライブラリ関数 pari_init() と大文字小文字だけの違いになるのを避けた |
| 型 Term_Bitmap | TermBitmap |
| gen_term_list() | enum_term_subsets() (集めた term の部分集合を列挙して公式を解く) |
| combination_progress() | print_combination_progress() |

- 指示が無かった名前 (PrimeIdxList, g_flag_zero, g_plist_size, *_self2, IndexType) は変えていない。

## 2026/12/08 progress 行の primes= の最後のコンマが2個並ぶのを修正 [ClaudeCode加筆]
- -t0 と -t10 の progress 行 (AtanListOut.cc の print_combination_progress()) と、AtanList_mt の progress 行 (mt_print_progress()) を直した。
- 以前は素数ごとに "," を付けた後に ", total=" を続けていたので、primes の最後にコンマが2個並んでいた。
  - 例: "# progress, primes=41,6037,17497,65521,, total=..."
- ", total=" を " total=" にして、コンマを1個にした。
  - 例: "# progress, primes=41,6037,17497,65521, total=..."
- これで -t1, -t2, -t3, -t12, -t13 の progress 行 ("primes=5,13, depth=...") と同じ形になる。
- README.md, README_en.md の progress 行の例 (2か所ずつ) も直した。
- progress 行を読み取るプログラムがある場合は、", total=" の前のコンマが1個減ることに注意。
- 確認: kill -USR2 で progress 行を表示させて確認した (make で4版とも警告なし)。
  - -t0: "primes=41,541,653,661,2969, total=..."
  - -t13: "primes=13,17,421,653,1297, comb_counter=..."
  - AtanList_mt -t3: "primes=37,757, total=..., jobs_queued=..."
- 名前の変更 (2回目) の後にも、r2380 の4版と56条件で出力を比較して全て一致した。

## 2026/12/08 README.md, README_en.md の更新 [ClaudeCode加筆]
- プログラムの変更は無い。README.md と README_en.md (同じ内容) を更新した。
- 「3. 使い方」に次の3つの節を追加した。旧「3.5. 実行プログラムの詳細」(3.5.1〜3.5.3) は「3.8」(3.8.1〜3.8.3) に繰り下げ、本文中の節番号の参照も直した。
  - 3.5. 主なオプション: -i, -o, -p, --exclude235, -c, -d, -m, -n, -l, -L, -e, -f, -s, -w, -z, -t, -T, -g, -h の意味とデフォルトを表にした (-h の内容による)。--restart と --threads は 3.8 を参照するようにした。
  - 3.6. 探索方式 (-t): -t0, 1, 2, 3, 10, 12, 13 の違い (組み合わせの作り方、trie と枝刈りの有無) を表にした。どの方式でも結果の集合は同じで、表示の順番は -t0/-t10 が素数の個数の順、それ以外が辞書順の深さ優先であること、計測例 (-t0/2/3 が約36秒、-t13 が約116秒、-t1/10/12 は150秒以上)、AtanList_mt は -t0 と -t3 だけ使えることを書いた。
  - 3.7. 探索の進行状況 (progress 行): kill -USR2 PID / kill PID の使い方と、-t0/-t10、-t1/-t2/-t3、-t12/-t13 の progress 行の形式と各項目 (total, bitmap_skip, pass, depth, term_count, comb_counter, trie_skip_counter, trie_count, trie_next_count) の意味を書いた。-g のときは行頭が \\ になること、AtanList_re の --restart に primes= の並びを使えることも書いた。例は実際に表示させた行を使った。
- 過去の仕様との相違の注記を削除した (まだ公開していないため不要との指示による)。
  - 「以前の AtanList-big, AtanList-uint, AtanList-uint-big は廃止しました。」
  - AtanList_mt の -s のデフォルトの「2026/12/08 から」、-t3 の「2026/12/07 から」、mt000out.dat の「以前は out.dat」。

## 2026/12/09 README の長いオプションをコードスパンで囲んだ [ClaudeCode加筆]
- mdview などの typographer 機能 ("--" を en-dash に置き換える) を持つ Markdown ビューアで、--restart, --threads などが「–restart」のように表示されていた。
- README.md と README_en.md で、コードブロック (```) とコードスパン (`...`) の外にある長いオプション (--restart, --threads, --input-file, --output-file, --prime-table, --exclude235, --install) を `--restart` のようにコードスパンで囲んだ (各26か所)。表、本文、コマンド例 (> $ ...) の行が対象。
- コードスパンの中は typographer の置き換えを受けないので、"--" のまま表示される。
- バックスラッシュのエスケープ ("\-\-") でも防げるが、テキストのまま読むと読みにくいのでコードスパンにした。
- もともとコードスパンの中にあったもの (`brew --prefix`) はそのまま。

## 2026/12/09 atan_solve.gp: local() を my() に変更 [ClaudeCode加筆]
- collect_prime, atan_solver_aux, atan_solver0, atan_solver1, atan_solver2 の局所変数の宣言を local(...) から my(...) にした。
  - local は動的スコープ (呼び出した関数からも見える) で、現在の PARI/GP では my (静的スコープ) を使うのが標準。
  - どの関数も使う変数を全て宣言していて、呼び出し先が呼び出し元の局所変数を使う所は無いので、動作は変わらない。
  - gp2c の出力 (atan_solve.c) はコメント以外変わらない (gp2c は local も C の局所変数にしていた)。
- atan_solver2 の説明から「検索用の本体プログラムは非公開です。」を削除した (AtanList は GPL で公開したため)。
- 冒頭の履歴に「2026/12/9, local()をmy()に変更」を追加した。
- atan_solve.c を gp2c で再生成した。
- 確認: gp で変更前 (r2385) と変更後を読み込み、flag_zero=0〜3 で atan_solver0/1/2 と collect_prime の例を実行して、出力が一致した。

## 2026/12/09 atan_solve.gp: 未使用変数などの削除 [ClaudeCode加筆]
- atan_solver_aux: 未使用の変数 logX5000 (宣言と logX5000=log(10)*5000; の代入) を削除した。
- atan_solver1: 最初の plen = length(P); を削除し、M = matrix(xlen,length(P)); とした。plen は使われる前にループの中で length(P) を代入し直していたため不要だった (plen 自体はループの中で使うので残した)。
- collect_prime: ret = vecsort(ret); を削除した。setunion() はソート済みの集合を返すので、ソートし直す必要が無い。
- atan_solver0: エラーメッセージの "atan_solover0" (2か所) を "atan_solver0" に直した (エラーのときだけ表示が変わる)。
- 冒頭の履歴を「2026/12/9, local()をmy()に変更、未使用変数等を削除」とした。
- atan_solve.c を gp2c で再生成した。
- 確認: gp で変更前 (r2385) と変更後の出力が一致した。AtanList の -s0/-s1/-s2 の結果行も変更前と一致した。

## 2026/12/09 -v, --version を追加 [ClaudeCode加筆]
- AtanList.h のマクロ ATAN_LIST_VERSION (ユーザーが追加、現在 "0.90beta") を表示するオプション -v と --version を追加した (AtanList.cc)。
  - 表示は「プログラム名 バージョン」の1行で、標準出力に書いて終了コード0で終了する。例: "AtanList 0.90beta", "AtanList_mt_re 0.90beta"。
  - プログラム名は argv[0] からディレクトリを除いたもの (help やエラーメッセージのプログラム名と同じ)。
  - 他のオプションより前に -v があればすぐに終了する (後にあれば、その前のオプションの検査は行われる)。-h と同じ扱い。
- main() のプログラム名 pname はこれまで ENABLE_MULTITHREAD のときだけ定義していたが、-v でも使うので常に定義するようにした。
- getopt_long の短いオプションの文字列に v を、長いオプションの表に {"version", no_argument, NULL, 'v'} を追加した。
- -h の usage に「-v, --version バージョンを表示する。」(英語: Show the version.) を追加した。
- README.md, README_en.md の「3.5. 主なオプション」の表に -v, --version の行を追加した。

## 2026/12/09 .gitignore の更新 [ClaudeCode加筆]
- GitHub で公開しないファイルとして、次を .gitignore に追加した。
  - RECHECK.txt (メモ) と script/ (補助スクリプト)。どちらも svn では管理しているが、git では公開しない。
  - Emacs の自動保存ファイル (#ファイル名#)。行頭の # は .gitignore ではコメントになるので、\#*# と書いた。
- git status --ignored で、これらが除外され、ソースと同梱の素因数分解表 (nC3_64k-64bit-sort.dat など) は除外されないことを確認した。

## 2026/12/19 出力ファイル名の規則と再スタート時の挙動の変更 [ClaudeCode加筆]
仕様は CLAUDE.md の「仕様変更: ファイル名規則修正/再スタート時の挙動統一」による。シングルスレッド版 (AtanList, AtanList_re) と実行ファイル名はそのまま。結果の行 (arctan関係式の行) の内容は変更前と同じ。

### 出力ファイル (-o の廃止)
- オプション -o (--output-file) を廃止した。出力はカレントディレクトリの決まったファイルに書く。
  - out000.txt: ログ。ヘッダ、progress 行、#EOF 行、最後に exit status 行。コメントは -g のときも常に "#"。
  - out001.dat: 結果。AtanList と、AtanList_mt の --threads 1 は標準出力を freopen で out001.dat に付け替えて書く (PARI の出力も同じファイルに入る)。
  - AtanList_mt の --threads 2 以上: 子スレッド n の結果を outNNN.dat (NNN は3桁の n) に書く。以前の mt001out.dat などから変更。
  - 結果のファイルのコメントは従来どおり g_comment_prefix ("#"、-g のときは "\\")。
- 以前は全て標準出力 (または -o のファイル) に書いていたヘッダ、progress 行 (-t0/-t10、-t1/-t2/-t3、-t12/-t13、AtanList_mt)、"# Total reading term"、"# trie_next_size"、集計行 (# threads: ...)、#EOF 行を、out000.txt (g_log) に書くようにした (AtanList.cc, AtanListOut.cc, AtanListInp.cc)。
- ヘッダに "# program = プログラム名 バージョン" の行と、再開時に比べる "# options (restart check): ..." の行を追加した。
- -g のヘッダの使い方の例 "cat THIS_OUTPUT" を "cat out001.dat" にした。
- out001.dat (AtanList、AtanList_mt の --threads 1) の先頭に "# AtanList results (log file: out000.txt)" の行 (-g のときは "\\")、最後に #EOF 行 (中断時は terminated 行) を書く。子スレッドのファイルの先頭の行は "(log file: out000.txt)" にした。
- 入力 (-i または標準入力のリダイレクト) や素数表 (-p) と同じファイルに書くとエラーにする検査は、out000.txt と結果のファイルについて行う (以前の -o の検査と同じ)。
- 出力ファイル名は out_file_name(id) (0: out000.txt, 1 以上: outNNN.dat) で作る。mt_file_name() と g_mt_output_file は削除した。

### --stdout (AtanList, AtanList_re)
- --stdout を追加した。結果を out001.dat ではなく標準出力に書く (結果の行だけで、コメント行は書かない)。-g --stdout とすれば、以前と同じくパイプで gp に渡せる。
- AtanList_mt, AtanList_mt_re では "ERROR: AtanList_mt does not support --stdout." でエラーにする。

### 終了状態 (exit status) と終了コード
- 正常終了: out000.txt の最後に "#EOF atan_solve_call_count=..." と "# exit status : normal end" を書く。終了コード0。
- 探索中の kill PID (SIGTERM) と Ctrl-C (SIGINT): progress 行、"# terminated by SIGTERM" (従来の行のまま)、その次の行に "# exit status : interrupted the program" を書き、終了コード EXIT_INTERRUPTED (=3) で終了する (以前は 128+SIGTERM)。Ctrl-C も sigterm_handler() で受けるようにした。AtanList_mt では子スレッドで SIGINT も止める。
- 探索の開始前 (素因数分解表の読み込み中など) の kill PID / Ctrl-C: early_interrupt_handler() で、exit status 行を書かずに終了コード3ですぐに終了する (以前は SIGTERM の既定の動作)。
- エラーのときは従来どおり標準エラーにメッセージを出して終了コード1で終了する。out000.txt には何も書かない (exit status 行が無いまま残るので、手で消してから実行し直す)。
- オプションの誤りなど、探索の準備中のエラーは out000.txt を作る前に検査するので、out000.txt は残らない。

### 新しく実行するとき / 再開するとき
- -r で再開するとき以外に out000.txt があれば、"ERROR: out000.txt already exists." でエラーにする (再開版でないプログラムも同じ)。結果のファイル (outNNN.dat) は上書きする。スレッド数を上回る古い outNNN.dat は消さずに残す (README に注意を記載)。
- 再開版 (AtanList_re, AtanList_mt_re) に -r を追加した (--restart と同じ)。
- 再開時に out000.txt があれば check_restart_log() で調べる。
  - 最後の行 (空行を除く) が "# exit status : interrupted the program" でなければエラー。
  - 最後の "# options (restart check): " の行が今回の値と違えばエラー (前回と今回の行を表示する)。比べるのは max_prime, min_prime, min_depth, max_depth, -l, -L, -e, -f, -w, -s, -t, -z, -g, --exclude235。--threads, --stdout, -i, -p は比べない (-p は素数の範囲 max_prime, min_prime で比べる)。-T は結果に影響しないので比べない。
  - out000.txt が無いときは検査しない。
- 再開時は out000.txt と結果のファイル (out001.dat、AtanList_mt の子スレッドの outNNN.dat) に追記する (g_output_append)。スレッド数を上回る outNNN.dat は消さずに残す。

### -h と README
- -h: -o の説明を出力ファイルの説明に変え、--stdout、-r、AtanList_mt の結果のファイル名、-g の例 (cat out001.dat と、--stdout でパイプに渡す例)、kill PID と Ctrl-C、終了コード3、out000.txt の最後の行の説明を加えた。
- README.md, README_en.md: 3.6「出力ファイル」(ファイルの内容、--stdout、out000.txt があるとエラー、同じディレクトリで同時に実行できないこと、古い outNNN.dat が残ること、最後の行と終了コード) を追加し、以降の節番号を1つずつ繰り下げた。実行例1, 2 に --stdout を付け、out000.txt を削除する説明を加えた。オプションの表から -o を削除して --stdout を追加。progress 行、AtanList_re, AtanList_mt, AtanList_mt_re の節を新しいファイル名、-r、追記、exit status に合わせて書き直した。
- AtanList_mt_re で --threads を1と2以上の間で変えて再開すると、再開位置の素数の個数の範囲が変わるのでエラーになる。README に記載した。

## 2026/12/19 atan_solve.[c,gp] を atan_solve_legacy.[c,gp] に名前を変更 [ClaudeCode加筆]
- 別途提供しているプログラムに似た名前のファイルがあるため、atan_solve.gp を atan_solve_legacy.gp に、gp2c の生成物 atan_solve.c を atan_solve_legacy.c に変更した (svn move)。
- 参照を変更したファイル:
  - Makefile: PARI_DEPS と、gp2c で atan_solve_legacy.c を作る規則。
  - pari_atan_solve.c: #include "atan_solve_legacy.c"。
  - AtanList.cc: -h の -g の説明と、-g のときの out000.txt のヘッダ (read("atan_solve_legacy.gp") など)。
  - AtanListOut.cc, .gitignore: コメント。
  - README.md, README_en.md: オプションの表の -g の説明。
- -g の出力を gp で処理するときは、read("atan_solve_legacy.gp") とする。
- atan_solve_legacy.gp の冒頭の履歴に名前の変更を追加した。生成物の atan_solve_legacy.c はコメント以外、変更前と同じ。
- 関数名 (atan_solver0, atan_solver1, atan_solver2 など)、pari_atan_solve.c のファイル名、gp 側の変数 atan_solve_gp_version は変えていない。
