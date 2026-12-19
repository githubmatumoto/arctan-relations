# arctan関係式の係数を算出・検証するPARI/GPプログラム atan_solver

by 松元隆二

初版作成: 2026年12月18日 (JST)<BR>
last updated : 2026年12月18日 (JST)

<!-- [ClaudeCode加筆] 本ファイルは Claude Code が atan_solve_check.gp とサンプルの内容をもとに作成しました。 -->

円周率のarctan関係式(Machin-like formula)について、

- arctan(1/x) の x のリストを与えて、立式できる場合はその係数を算出する (`atan_solver()`)
- 既知の公式(x と係数のリスト)を与えて、正しい式かどうかを確認する (`atan_check()`)

ためのPARI/GPのプログラムです。共通の素数を目印に探す方法(Størmerの方法)のコアの部分であり、
別提供の探索プログラム [AtanList](../search/README.md) からも呼び出して使っています。

arctan関係式や探索方法の全体像は [上位ディレクトリのREADME](../README.md) を参照してください。

English version: [README_en.md](README_en.md)

## ファイル構成

| ファイル | 内容 |
|---|---|
| `atan_solve_check.gp` | プログラム本体 |
| `asc_sample.gp` | サンプル(1)。`atan_solver()` と `atan_check()` の使い方と、出力の種類の説明 |
| `asc_sample_V.gp` | サンプル(2)。複数基底ベクトルの式と `atan_solver_V()` の説明 |
| `asc_special1.gp` | 特別な式の例。評価値 n の best 10 / worst 10 の3項式など |
| `asc_special2.gp` | 特別な式の例。x が大きい式、K が大きい式など |
| `asc_k234.gp` | 既知の2項式・3項式・4項式を `atan_solver()` に与える大量の例 (約5000行) |
| `asc_*_en.gp` | 上記サンプルの英語版 (`asc_k234.gp` を除く) |
| `COPYING` | ライセンス全文 (GPL v2) |

## 必要なもの

- PARI/GP 2.11 以降 (2.17 を想定しています)

Ubuntu 26.04 では次のコマンドでインストールできます。

```sh
sudo apt update
sudo apt install pari-gp
```

## 使い方

### 対話的に使う

```
$ gp -q atan_solve_check.gp
? atan_solver([18,57,239]);
8933, 1, +12a(1/18)+8a(1/57)-5a(1/239)., [5,13].
? atan_check([18,57,239],[12,8,-5]);
8933, 1, +12a(1/18)+8a(1/57)-5a(1/239).
? quit
```

### サンプルを実行する

```sh
echo | gp -q atan_solve_check.gp asc_sample.gp
echo | gp -q atan_solve_check.gp asc_sample_V.gp
echo | gp -q atan_solve_check.gp asc_special1.gp
echo | gp -q atan_solve_check.gp asc_special2.gp
echo | gp -q atan_solve_check.gp asc_k234.gp
```

`echo |` は、サンプルを実行し終えたあとに gp を終了させるためのものです。

## 関数 atan_solver(X): 係数の算出

```
K * pi/4 = k1*arctan(1/x1) + k2*arctan(1/x2) + ... + kn*arctan(1/xn)
```

という式について、x のリスト `X = [x1, x2, ..., xn]` を与えると、K と k1, ..., kn を算出して表示します。

例えばガウスの公式

```
pi/4 = 12arctan(1/18) + 8arctan(1/57) - 5arctan(1/239)
```

は `atan_solver([18,57,239])` で求まります。

- **arctan(u/x) の形の項**は、逆数 x/u を与えます。例えばオイラーの公式
  `pi/4 = 5arctan(1/7) + 2arctan(3/79)` は `atan_solver([7,79/3])` です。
  分数は約分済みで、x > u > 0 であることを前提としています。
- x のリストが昇順でない場合は `atan_solver(vecsort([...]))` のように `vecsort` を挟んでください。
- 返り値は、画面に表示した式の数です。同じ X でも、後述の `flag_zero` の値によって変わります。

### 出力の形式

```
8933, 1, +12a(1/18)+8a(1/57)-5a(1/239)., [5,13].
```

| 項目 | 例 | 意味 |
|---|---|---|
| 評価値 n | `8933` | 公式の優劣を表す値。小さいほど円周率の計算に向いた式です (後述) |
| K | `1` | 式が pi/4 の何倍か |
| 式 | `+12a(1/18)+8a(1/57)-5a(1/239)` | `a(x)` は arctan(x) の意味 |
| 素数リスト | `[5,13]` | x^2+1 (または x^2+u^2) に現れる素因数。2は除外しています。内部の計算で使ったものです |

#### 評価値 n

`flag_logsum` で表示形式を切り替えます。

- `flag_logsum=0` (既定): `round(log(10) * 5000 * Σ 1/log(xi))`。円周率10000桁を計算するときに必要な、テイラー級数の項数の総和の目安です。
- `flag_logsum=1`: `Σ 1/log(xi)` (自然対数)を小数で表示します。

いずれも係数 k がゼロの項は除外して計算します。また arctan(1) を含む式は無限大の扱いになりますが、プログラムの都合で `1000000000` を表示します。

#### 例外出力

通常の出力の行頭に、次の記号が付く場合があります。

| 記号 | 意味 | 例 |
|---|---|---|
| (なし) | 正常出力。単一基底ベクトルの式。K=0 の式も含みます (式は正しいが円周率の計算には使えません) | `atan_solver([4,8,268])` |
| `Z` | 係数 k がすべてゼロ。立式できなかった | `atan_solver([8,18])` |
| `z` | 係数 k の一部がゼロ | `atan_solver([5,122,229,239,1252,246303])` |
| `V` | 複数基底ベクトルの式。解が複数あり、それぞれの基底を1行ずつ表示します | `atan_solver([2,3,7])` |
| `Vz`, `Vn` | `flag_expand_vector=1` のときの複数基底ベクトルの式。`Vz` は係数にゼロを含むもの、`Vn` は含まないもの | |

複数基底ベクトルの式は、例えば `pi/4 = a(1/2)+a(1/3)` と `pi/4 = 2a(1/3)+a(1/7)` を足し合わせた
`pi/2 = a(1/2)+3a(1/3)+a(1/7)` のように、複数の式が合成された式です。

```
? atan_solver([2,3,7]);
V: 27089, 1, +a(1/2)+a(1/3)+0a(1/7)., [5].
V: 33006, 0, +a(1/2)-a(1/3)-a(1/7)., [5].
```

詳しくは `asc_sample_V.gp` を参照してください。

## 関数 atan_check(X, K): 既知の公式の検証

x のリスト `X` と係数のリスト `K` を与えて、正しい arctan関係式かどうかを確認します。

```
? atan_check([18,57,239],[12,8,-5]);
8933, 1, +12a(1/18)+8a(1/57)-5a(1/239).
? atan_check([10,20],[1,2]);
NG: 8843, 0.25412007977162527951294601789337837369, +a(1/10)+2a(1/20).
```

- 返り値は、正しい式なら 0、誤りなら 1 です。
- 誤りの式は行頭に `NG:` を表示します。係数にゼロを含む式は `z:` を表示し、返り値は 1 になります。
- 複数基底ベクトルの式も正しい式と判定します。

## その他の関数

| 関数 | 説明 |
|---|---|
| `atan_solver_V(X, {flag=4})` | 複数基底ベクトルの式を分解します。X の部分集合 (2項以上) のすべてについて `atan_solver()` を呼びます。組み合わせを総当たりするので、項数が多いと遅くなります |
| `atan_solver0(X, {P=[]})` | `atan_solver()` の本体 (`flag_atan_solver_alg=0`)。素数リスト P を与えると素因数分解を省略できます |
| `atan_solver1(X)` | `atan_solver()` の本体 (`flag_atan_solver_alg=1`)。PARI/GP の `factor()` でガウス整数を素因数分解します |
| `atan_solver0_hint(X, HintP)` | 確率的素数(後述)が出たときに、その数を HintP で与えて完全な素因数分解を試みます。時間がかかる場合があります |
| `atan_solver2(X, P, S)` | gp2c で C 言語に変換して使うためのインターフェース。符号付きの係数行列をベクトル S で与えます |

## 制御用の変数

gp で `atan_solve_check.gp` を読み込んだあとに値を代入して変更します。

| 変数 | 既定値 | 説明 |
|---|---|---|
| `flag_zero` | 0 | `atan_solver()` の表示範囲。0: すべて表示 / 1: `Z` を除く / 2: `Z`, `V`, `Vz`, `Vn` を除く / 3: 正常出力のみ / 4: 正常出力のうち K≠0 のみ |
| `flag_expand_vector` | 0 | 1 にすると複数基底ベクトルの式を展開して表示します (`Vz`, `Vn`) |
| `flag_logsum` | 0 | 評価値 n の表示形式 (前述) |
| `flag_atan_solver_alg` | 0 | 0: Størmerの方法を拡張した独自の方法 (`atan_solver0`) / 1: ガウス整数の素因数分解 (`atan_solver1`) |
| `flag_tenuki_factor` | 1 | 1: 大きな数は素因数分解を途中で打ち切ります (手抜き素因数分解)。0: 最後まで素因数分解します (非常に遅い) |
| `Normal_factor_limit` | 10^12 | 手抜き素因数分解を行う閾値 |
| `Factor_Arg2_lim` | 500000 | 手抜き素因数分解で `factor()` の第2引数に与える、試す素数の上限 |
| `flag_print_plist` | 1 | 0 にすると素数リストを表示しません |
| `flag_HideZeroTerms` | 0 | 1 にすると係数ゼロの項 `0a(x)` を表示しません |

プログラムの版は変数 `atan_solve_check_version` で確認できます。

## アルゴリズムの概要

1. **素数の収集** (`collect_prime()`)<BR>
   各 x (arctan(u/x) なら x と u) について x^2+u^2 を素因数分解し、現れる奇素数を集めます。
   x^2+1 型の整数の奇素因数はすべて 4n+1 型の素数です。
2. **係数行列の作成** (`atan_solver0_sign()`)<BR>
   行が素数 p、列が x の行列 M を作ります。成分は x^2+u^2 を p で割り切れる回数で、
   その符号は、ガウス整数 x+ui を割り切るのが p = ππ̄ のうち π と π̄ のどちらかによって決まります。
   `atan_solver0` では、Størmerの方法を整数の逆数以外 (u≠1) にも拡張した独自の方法で、
   同じ p を持つ2つの項について xj*ui ± xi*uj が p で割り切れるかを調べて符号を決めています。
   `atan_solver1` では PARI/GP の `factor()` で x+ui をガウス整数として素因数分解して符号を決めます。
3. **係数の算出** (`atan_solver_aux()`)<BR>
   同次連立方程式 M・k = 0 の整数解の基底を `matkerint()` で求めます。
   基底が1本なら単一基底ベクトルの式、2本以上なら複数基底ベクトルの式です。
4. **K の算出と表示** (`atan_solver_print()`)<BR>
   PARI/GP 組み込みの `atan()` で Σ ki*arctan(ui/xi) を数値計算し、pi/4 で割って K を求めます。
   K が整数にならない場合は `BUG:` を表示します (数学的な誤りなので、作者に連絡してください)。

`atan_check()` は、(x - ui) の k 乗の積を複素数で計算し、その偏角が pi/4 の K 倍になっているかで判定します。
桁数が大きくなりすぎる式 (Σ |ki|*log10(xi) > 10000) は、上記 2. の係数行列 M に K を掛けて
ゼロになるかで判定します。

参考:
- http://www.jjj.de/arctan/arctanpage.html
- http://cm.hit-u.ac.jp/~kobayashi/topics/arctan.pdf
- http://mathworld.wolfram.com/Machin-LikeFormulas.html
- https://www.pluto.ai.kyutech.ac.jp/~matumoto/dvi/pi.pdf (33ページ)

## 注意事項

### 確率的素数

非常に大きな x では x^2+1 の素因数分解に時間がかかるため、既定 (`flag_tenuki_factor=1`) では
`Factor_Arg2_lim` までの素数で割り切れなかった数を素数とみなします (確率的素数)。
この場合、素数リストの先頭に `pseudo` を表示します。

```
? atan_solver([5,478,54608406,229390561227043]);
10014, 1, +4a(1/5)-2a(1/478)+a(1/54608406)+a(1/229390561227043)., [pseudo,5,13,45697,229390615835449].
```

(確率的素数が出るかどうかは PARI/GP の環境によって異なる場合があります。)

確率的素数を使うと、まれに係数を誤る可能性があります (特に複数基底ベクトルの式の判定)。
厳密に確認したい場合は `flag_tenuki_factor=0` にするか、`atan_solver0_hint()` を使ってください。
ただし非常に時間がかかります。

なお、プログラム内や表示の `pseudo` は「擬似素数(pseudoprime)」という意味ではなく、
「確率的素数(probable prime)」の意味です。

### 独自アルゴリズムの検証

`flag_atan_solver_alg=0` (既定) は作者独自の拡張を含みます。検証するときは
`flag_atan_solver_alg=1` と同じ結果になるかを確認してください。

### 実行速度について (Linux)

長時間実行するときに `top` コマンドで gp の CPU 使用率が 90% 以下の場合は、gp が作業ディレクトリ /tmp に
書き込むファイルの処理に時間がかかっている可能性があります。作業ディレクトリを RAM ディスクに変更すると
改善する場合があります。

```sh
export GPTMPDIR=/dev/shm
```

## ライセンス

Copyright (C) 2026 松元隆二 <matsumoto.ryuji959(AT)mail.kyutech.jp>

このプログラムはフリーソフトウェアです。Free Software Foundation が公表した
GNU General Public License のバージョン 2、または (お好みで) それ以降のバージョンの
条件に従って再配布・改変できます (SPDX-License-Identifier: GPL-2.0-or-later)。

このプログラムは有用であることを願って配布されますが、**いかなる保証もありません**。
商品性や特定目的への適合性の暗黙の保証もありません。詳しくは GNU General Public License を
参照してください。ライセンスの全文は [COPYING](COPYING) にあります。
