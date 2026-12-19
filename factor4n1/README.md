# 円周率のarctan関係式(Machin-like formula)を探索するときに用いる素因数分解表を作成するプログラムfactor4n1

by 松元隆二

初版作成: 2026年12月9日 (JST)<BR>
last updated : 2026年12月12日 (JST)

円周率のarctan関係式(Machin-like formula)を探索するときに用いる素因数分解表を作成するプログラムfactor4n1-pari/factor4n1-gmpです。別提供のプログラムAtanListで用います。

指定した範囲の x について `x^2 + u^2` を素因数分解するプログラムです。
pthread によるマルチスレッドに対応しています。

English version: [README_en.md](README_en.md)

## バイナリ

| バイナリ | 素因数分解ライブラリ | n, m の範囲 |
|---|---|---|
| `factor4n1-pari` | PARI/GP | 上限なし (2^64 以上も可) |
| `factor4n1-gmp`  | GMP (Pollard rho 法を自前実装) | m の最大値は 2^64-1。ただし max_prime が 1〜2^20 なら上限なし |

大きな数 (x が 2^32 程度を超える範囲) では pari 版の方が高速です。

## 必要なもの

- C コンパイラ (gcc), make
- GMP (`libgmp-dev`)
- PARI/GP ライブラリ (`libpari-dev`)。スレッド対応の TLS 版 (`libpari-gmp-tls`) が必要です。

### インストール方法

以下のコマンドは **Ubuntu 26.04 でのみ動作を確認しています**。
他の Debian 系ディストリビューションでもほぼ同じはずですが、パッケージ名やバージョンが
異なる場合があります。

```sh
sudo apt update
sudo apt install build-essential libgmp-dev libpari-dev
```

- `build-essential` で gcc と make が入ります。
- `libpari-dev` をインストールすると、スレッド対応の `libpari-gmp-tls9` も依存関係で
  一緒にインストールされます (Ubuntu 26.04 の `libpari.so` は TLS 版を指しています)。
- 結果を検算したい場合は、PARI/GP の対話環境 `pari-gp` も入れておくと便利です
  (`sudo apt install pari-gp`。ビルドには不要です)。

## ビルド

```sh
make          # 両方のバイナリを作成
make pari     # factor4n1-pari のみ
make gmp      # factor4n1-gmp のみ
make test     # 動作確認 (出力例との比較)
make clean    # 生成物を削除
```

## 使い方

```sh
./factor4n1-pari T n m u max_prime
./factor4n1-gmp  T n m u max_prime
```

| 引数 | 意味 |
|---|---|
| T | スレッド数 (1〜999)。1 の場合はシングルスレッド |
| n | 開始する数 (2 以上)。指数形式も可 |
| m | 終了する数 (3 以上、n < m)。x は m-1 まで。指数形式も可 |
| u | 1 ≦ u < 512 |
| max_prime | 0 ≦ max_prime ≦ 2^32-1。素因数がすべて max_prime 以下の数だけを出力します。0 の場合は制限なし (すべて出力) |

- x = n, n+1, ..., m-1 について `x^2 + u^2` を素因数分解します。
- 範囲の個数 m-n は 2^64 未満としてください。
- n と m は「仮数e指数」の指数形式でも指定できます (値は 仮数 × 10^指数)。
  仮数・指数とも符号なしの 10 進整数で、`e` は大文字の `E` でも構いません。指数は 200 までです。
  例: `1e20` = 10^20、`25e3` = 25000、`3E30` = 3×10^30。
  小数 (`1.5e3`)、符号 (`+1e5`, `1e-2`) は使えません。

  ```sh
  ./factor4n1-pari 4 1e20 1e20+1000 1 0   # これは不可 (式は書けません)
  ./factor4n1-pari 4 1e20 100000000000000001000 1 0   # m は通常の整数で指定
  ./factor4n1-pari 4 1e20 10000000000000001e4 1 0     # m = 10^20 + 10^4
  ```
- 5 つの引数はすべて必須です。
- `-h` または `--help` でヘルプを表示します。環境変数 (`LC_ALL` → `LC_MESSAGES` → `LANG`)
  が日本語 (`ja` で始まる) の場合は日本語、それ以外は英語で表示します。
- 引数が不正な場合などのエラーメッセージ (標準エラー出力) も、help と同じ判定で日本語または英語になります。
- help は標準出力に表示します。計算時のログは標準出力ではなく `out000.txt` に出力します (後述)。

## max_prime による絞り込み

max_prime に 0 以外を指定すると、`x^2 + u^2` の素因数がすべて max_prime 以下である x だけを出力します
(max_prime と等しい素因数は含みます)。0 を指定すると制限なしで、すべての計算結果を出力します。

```
$ ./factor4n1-pari 1 2 10 1 13
$ sort -n -m -t: -k1,1 out*.dat
2:5.
3:2,5.
5:2,13.
7:2,5,5.
8:5,13.
```

(4:17. / 6:37. / 9:2,41. は 13 より大きい素因数を持つので出力されません)

- gcd(x, u) = 1 のとき `x^2 + u^2` の素因数は 2 と 4 で割って 1 余る素数だけなので、
  試し割りにはそれらの素数だけを使います。
- max_prime が 2^20 (= 1048576) 以下の場合は、両版とも max_prime 以下の素数による試し割りだけで
  判定します (ログに `(trial division only)` と表示)。
- max_prime が 2^20 より大きい場合は通常どおり素因数分解して判定します。gmp 版は max_prime より
  大きい素因数が見つかった時点で打ち切ります。
- 条件を満たさず出力しなかった数は、ログの `filtered` に表示されます。

## スレッドへの割り当て

x を u 個ずつのブロック `[k*u, (k+1)*u)` に区切り、範囲 `[n, m)` と重なる最初のブロックから順に
1 番, 2 番, ..., T 番, 1 番, 2 番, ... のスレッドへ割り当てます (ラウンドロビン)。
n=2, m=10^10 のように範囲の大小差が大きくても、各スレッドに小さい数と大きい数が均等に配られます。

- u = 1 のときは 1 個ずつ割り当てます (x=2 は 1 番、x=3 は 2 番、...)。
- 例: u = 6, T = 2, n = 2 のとき、`[0,6)` (実際は x=2〜5) が 1 番、`[6,12)` が 2 番、
  `[12,18)` が 1 番、... となります。

u ≠ 1 のとき、x/u が約分できる x (gcd(x, u) ≠ 1) は飛ばします。gcd(x, u) は x を u で割った
余り r だけで決まる (gcd(x, u) = gcd(r, u)) ので、r = 0〜u-1 について約分できるかの表を最初に作って
判定しています。どのブロックにも出力対象が同じ個数 (u と互いに素な余りの個数) だけ含まれるので、
約分による偏りは出ません。

## 出力

- **ログファイル `out000.txt`**: 親スレッドの簡単なログ (範囲、ブロック数、各スレッドの担当、出力行数、経過時間など)。
  `out000.txt` が既に存在する場合はエラーになり、計算は行いません (以前のログを上書きしないため)。
  再実行するときは、先に削除するか名前を変えてください。拡張子が `.txt` なので `out*.dat` には含まれず、
  `sort` の対象にはなりません。
- **ファイル**: 計算結果を `out001.dat`, `out002.dat`, ... に出力します (スレッドごとに 1 ファイル)。
  各ファイルの中は x の昇順ですが、ファイルごとに飛び飛びの x を持つので、全体を昇順にするには
  `sort` を使います。各ファイルはすでに昇順に並んでいるので、`-m` (併合のみ) で高速に並べられます。
  範囲の最初のブロックは 1 番のスレッドに割り当てるので、`out001.dat` の先頭が最小の x になります。

  ```sh
  sort -n -m -t: -k1,1 out*.dat > result.txt   # u = 1 の場合 (行は x:...)
  sort -n -m -t/ -k1,1 out*.dat > result.txt   # u ≠ 1 の場合 (行は x/u:...)
  ```

  念のため、区切り文字 `-t:` (u = 1) または `-t/` (u ≠ 1) と `-k1,1` を指定して、
  行頭の x だけを数値として比較させています (`sort -n -m out*.dat` でも同じ結果になります)。

出力形式は「数字:素因数を昇順でコンマ区切り、最後はピリオド」です。素因数は重複も含めて並べます。

### u = 1 の場合

```
$ ./factor4n1-pari 1 2 10 1 0
$ sort -n -m -t: -k1,1 out*.dat
2:5.
3:2,5.
4:17.
5:2,13.
6:37.
7:2,5,5.
8:5,13.
9:2,41.
```

### u ≠ 1 の場合

`x/u:素因数...` の形式になります。x/u が約分できる場合 (例: 6/2) は出力しません。

```
$ ./factor4n1-pari 2 2 22 2 0
$ sort -n -m -t/ -k1,1 out*.dat
3/2:13.
5/2:29.
7/2:53.
9/2:5,17.
11/2:5,5,5.
13/2:173.
15/2:229.
17/2:293.
19/2:5,73.
21/2:5,89.
```

### ログとファイルの例

ログは環境によらず英語で `out000.txt` に出力します (標準出力には何も表示しません)。

```
$ ./factor4n1-pari 3 2 10 1 0
$ cat out000.txt
[log] backend : pari
[log] range   : x = 2 .. 9 (count: 8)
[log] u       : 1 (outputs per block: 1)
[log] max_prime : 0 (no limit)
[log] blocks  : 8 (block size = u)
[log] threads : 3
[log] thread   1 : 3 blocks, first x = 2 -> out001.dat
[log] thread   2 : 3 blocks, first x = 3 -> out002.dat
[log] thread   3 : 2 blocks, first x = 4 -> out003.dat
[log] 3 threads started
[log] thread   1 : 3 lines, 0 skipped, 0 filtered, 0.000 sec
[log] thread   2 : 3 lines, 0 skipped, 0 filtered, 0.000 sec
[log] thread   3 : 2 lines, 0 skipped, 0 filtered, 0.000 sec
[log] total   : 8 lines, 0 skipped, 0 filtered
[log] elapsed : 0.001 sec
$ cat out001.dat
2:5.
5:2,13.
8:5,13.
$ ./factor4n1-pari 3 2 10 1 0
エラー: out000.txt が既に存在します (削除してから実行してください)
```

## 注意

- 実行すると、カレントディレクトリの `out001.dat` などは上書きされます。ただしログの `out000.txt` が
  既に存在する場合はエラーで終了するので、`out001.dat` なども上書きされません。
  以前の実行で作られたファイルのほうが多い場合 (スレッド数を減らして再実行した場合など) は
  古いファイルが残るので、`sort` の前に削除してください。
- スレッド数がブロック数より多い場合は、ブロック数に合わせて減らします。
- gmp 版は Pollard rho 法のみで分解するため、x が 2^64 に近いと 1 個の分解に数分かかることがあります。
  max_prime を 1〜2^20 にすると試し割りだけになるので、x が大きくても高速です。このため gmp 版でも
  m の上限 (2^64-1) はなくなり、2^64 以上の n, m を指定できます。

## ファイル構成

| ファイル | 内容 |
|---|---|
| `main.c` | 引数解析、スレッドへの割り当て、ファイル出力、ログ |
| `factor.h` | 素因数分解バックエンドの共通インタフェース |
| `factor_pari.c` | PARI 版バックエンド |
| `factor_gmp.c` | GMP 版バックエンド |
| `Makefile` | ビルド用 |
| `test/` | `make test` の期待値 |
| `COPYING` | GNU General Public License version 2 の全文 |

## ライセンス

Copyright (C) 2026 松元隆二 <matsumoto.ryuji959(AT)mail.kyutech.jp>

このプログラムはフリーソフトウェアです。Free Software Foundation が公表した
GNU General Public License のバージョン 2、または (お好みで) それ以降のバージョンの
条件に従って再配布・改変できます (SPDX-License-Identifier: GPL-2.0-or-later)。

このプログラムは有用であることを願って配布されますが、**いかなる保証もありません**。
商品性や特定目的への適合性の暗黙の保証もありません。詳しくは GNU General Public License を
参照してください。ライセンスの全文は [COPYING](COPYING) にあります。

pari 版は PARI/GP (GPL v2 以降)、両版とも GMP (LGPL v3 または GPL v2 以降) を使用しています。

このプログラムの作成には Claude Code (Anthropic) を使用しました。
