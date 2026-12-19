# CHANGELOG

## 2026年12月09日 (JST) 新規作成 [ClaudeCode加筆]

### 概要
指定範囲 `n <= x < m` について `x^2 + u^2` を素因数分解する C 言語プログラムを新規作成した。
pthread によるマルチスレッド対応で、素因数分解ライブラリとして PARI/GP を使う版と GMP を使う版の
2 種類のバイナリを同じソースから作成する。

- `thread-factor2n1-pari` : PARI/GP (`Z_factor`) を使用
- `thread-factor2n1-gmp`  : GMP を使用 (分解アルゴリズムは自前実装)

### 使い方
```
./thread-factor2n1-pari スレッド数 n m [u]
./thread-factor2n1-gmp  スレッド数 n m [u]
```
- スレッド数 : 1 の場合はシングルスレッド (pthread を生成せず親スレッドで計算)。上限 999。
- n : 開始する数 (2 以上)
- m : 終了する数 (2 以上、n < m)。x は m-1 まで。
- u : 省略時は 1。1 以上。
- `-h` / `--help` でヘルプ表示 (1 行 40 文字以下)。

### 出力仕様
- 親スレッド: stdout に簡単なログ (バックエンド名、範囲、u、スレッド数、各スレッドの担当範囲と
  出力ファイル名、各スレッドの出力行数・skip数・所要時間、合計、経過時間)。
- 子スレッド: 計算結果を `out001.dat`, `out002.dat`, ... に出力 (ファイル名は固定)。
- 行の形式:
  - u = 1 のとき `x:p1,p2,...,pk.`
  - u ≠ 1 のとき `x/u:p1,p2,...,pk.`
  - 素因数は昇順、重複も含めて並べる (例 `7:2,5,5.`)。
- u ≠ 1 のとき gcd(x, u) ≠ 1 の x (約分できるもの、例 6/2) は出力しない。

### 設計
- **ソース構成**
  - `main.c` : 引数解析、範囲の分割、スレッド生成/待機、ファイル出力、ログ出力。
    バックエンドに依存しない共通部分。
  - `factor.h` : バックエンド共通インタフェース (`fb_global_init`, `fb_thread_alloc`,
    `fb_thread_start`, `fb_write_factors` など)。
  - `factor_pari.c` : PARI 版バックエンド。
  - `factor_gmp.c` : GMP 版バックエンド。
  - `Makefile` : `make` (両方), `make pari`, `make gmp`, `make test`, `make clean`。
- **作業分割**: 範囲 `[n, m)` をスレッド数で連続ブロックに分割 (余りは先頭スレッドから 1 個ずつ)。
  スレッド i は `out{i:03d}.dat` にのみ書くのでロック不要。番号順に連結
  (`cat out*.dat`) すると x の昇順の全結果になる。
  範囲の個数よりスレッド数が多い場合はスレッド数を範囲の個数に切り詰める。
- **桁あふれ対策**: `x^2 + u^2` はライブラリの多倍長整数で計算するため、x が 2^32 を超えても
  正しく計算される。
- **PARI 版のスレッド対応**: TLS 版 libpari を使用。親で `pari_init` (スタック 64MB, 素数表 2^20)、
  子スレッドごとに親で `pari_thread_alloc` (スタック 32MB) → 子で `pari_thread_start` /
  `pari_thread_close` → 親で `pari_thread_free`。1 数ごとに `avma` を戻してスタックを解放する。
  `Z_factor` は素因数を昇順で返すので、指数の回数だけ素因数を並べて出力。
- **GMP 版の分解アルゴリズム**:
  1. 2 と 3〜9999 の奇数で試し割り (p^2 > 残り になった時点で打ち切り、残りは素数確定)。
  2. 試し割り後の残りが 10^8 未満なら素数確定。
  3. それ以外は `mpz_probab_prime_p` (25 回) で素数判定し、合成数なら Pollard rho 法
     (Brent の改良版、128 回ごとに gcd をまとめて計算) で約数を見つけて再帰的に分解。
     失敗時は多項式 y^2+c の c を変えて再試行。
  4. 得られた素因数を `qsort` で昇順ソートして出力。
  GMP は関数単位でスレッドセーフのため、スレッドごとの初期化は不要。

### テスト
- `test/expect_u1.txt`, `test/expect_u2.txt` に CLAUDE.md の出力例を格納し、`make test` で
  両バイナリ × スレッド数 1, 3 の出力と比較できるようにした (全て一致)。
- pari 版と gmp 版の出力の相互比較、gp による独立計算との比較でも一致を確認 (LOG.txt 参照)。

### 既知の制限
- GMP 版は Pollard rho のみのため、値が 2^128 程度 (x ≒ 2^64) で 64bit 級の大きな素因数を
  2 つ持つ合成数の分解に非常に時間がかかる。大きな範囲では PARI 版を推奨。
  必要であれば今後 ECM 等の導入を検討。
- n, m, u は `unsigned long` (64bit) の範囲で指定する。

## 2026年12月09日 (JST) n, m に 2^64 以上を指定可能に [ClaudeCode加筆]

### 変更理由
引数 n, m に 2^64 以上を指定する可能性があるとの依頼を受けた。従来は n, m, u, x を
`unsigned long` (64bit) で扱っていたため、2^64 以上は指定できなかった。

### 変更内容
- **main.c**
  - n, m, u を GMP の `mpz_t` で解析するように変更 (`parse_mpz`)。10進数字以外を含む引数はエラー。
    スレッド数は従来どおり `unsigned long` で解析。
  - 範囲の個数 `m-n` は `unsigned long` に収まる必要がある (`mpz_fits_ulong_p` で検査し、
    収まらなければ「m-n が大きすぎます」でエラー終了)。2^64 個以上の数を処理することは
    現実的でないためこの制限とした。
  - `work_t` の担当範囲を「先頭 `mpz_t start` + 個数 `unsigned long len`」に変更。
  - x を `mpz_t` でインクリメントしながら処理。gcd 判定は `mpz_gcd`、`x`, `u` の出力は
    `mpz_out_str`、ログ出力は `gmp_printf` を使用。
  - `N = x^2 + u^2` を main 側で `mpz_t` として計算し、バックエンドへ渡すようにした
    (u^2 はスレッド開始時に一度だけ計算)。
  - 不要になった `gcd_ul`, `parse_ul` を削除。
  - ヘルプに「n,m,u は2^64以上も可」「(ただし m-n < 2^64)」を追加。
- **factor.h**
  - `fb_write_factors(FILE *fp, unsigned long x, unsigned long u)` を
    `fb_write_factors(FILE *fp, const mpz_t N)` に変更。`gmp.h` を include。
- **factor_pari.c**
  - mpz → GEN の変換を10進文字列経由 (`mpz_get_str` → `strtoi`) で実装。
    分解の計算量に比べて変換コストは無視できる。
  - 大きな数で PARI スタックが不足しないよう、親は `paristack_setsize`、子スレッドは
    `pari_thread_valloc` で最大 1GB まで自動拡張できるようにした (`PARI_STACK_MAX`)。
    (gp で x=2^100 付近を分解した際、16MB へのスタック拡張が発生したため)
- **factor_gmp.c**
  - 受け取った N をコピーして分解するように変更 (アルゴリズム自体は変更なし)。

### テスト結果
- `make test` は全て OK。
- 2^64 をまたぐ範囲 (n=2^64-16, m=2^64+16, u=6, 4スレッド) で pari版・gmp版・gp の結果が一致。
- n=2^100 付近 (24個, 8スレッド) で pari版と gp の結果が一致 (約 3.9 秒)。

### 既知の制限 (更新)
- gmp版は Pollard rho のみのため、x=2^100 付近 (値 ≒ 2^200) では 100 秒で 24 個中 3 個しか
  分解できなかった。2^64 を大きく超える範囲では pari版を使用すること。
  gmp版で必要なら ECM (楕円曲線法) や二次ふるい法の実装が必要。

## 2026年12月09日 (JST) gmp版の m の最大値を 2^64-1 に制限 [ClaudeCode加筆]

### 変更理由
gmp版では m の最大値を 2^64-1 とするよう依頼を受けた。gmp版は Pollard rho 法のみで分解しており、
x が 2^64 を大きく超えると (値 x^2+u^2 が 2^128 を超えると) 実用的な速度で分解できないため。

### 変更内容
- **factor.h** : `int fb_max_m(mpz_t lim)` を追加。m に上限があるバックエンドは lim に上限を
  設定して 1 を返し、上限が無ければ 0 を返す。
- **factor_gmp.c** : `fb_max_m` は lim = 2^64-1 を設定して 1 を返す。
- **factor_pari.c** : `fb_max_m` は 0 を返す (上限なし、従来どおり)。
- **main.c**
  - m の解析直後に `fb_max_m` で上限を取得し、m が上限を超える場合は
    「エラー: m の最大値は 18446744073709551615 です」を stderr に出して終了。
    (m 自体は 2^64-1 まで指定可能なので、x の最大値は 2^64-2)
  - ヘルプ表示をバックエンドごとに切り替え。gmp版は「m の最大値は 2^64-1」、
    pari版は従来どおり「n,m,u は2^64以上も可」「(ただし m-n < 2^64)」を表示。
  - u には上限を設けていない (依頼の範囲外のため従来どおり)。

### テスト結果
- `make test` は全て OK。
- gmp版: m=2^64 はエラー終了、m=2^64-1 は正常実行。pari版: m=2^64+1 も実行可能。
- ヘルプの各行が 40 文字以下であることを確認。

### 既知の制限 (更新)
- gmp版でも上限付近 (x ≒ 2^64) では、64bit 級の素因数を 2 つ持つ値の分解に 1 数あたり
  数分かかる場合がある。実測で 8 スレッド、x=2^64-201〜2^64-2 の 200 個が 300 秒で
  175 個までしか終わらなかった。高速化するには ECM 等の実装が必要。

## 2026年12月09日 (JST) help の英語化と README 作成 [ClaudeCode加筆]

### 変更理由
環境変数を見て日本語以外の環境では help を英語で表示するよう依頼を受けた。
あわせて簡単な説明書として README.md (日本語) と README_en.md (英語) を作成した。

### 変更内容
- **main.c**
  - `is_japanese_env()` を追加。POSIX のロケール決定の優先順位
    `LC_ALL` > `LC_MESSAGES` > `LANG` に従い、最初に見つかった空でない値が
    `ja` で始まれば日本語環境と判定する。いずれも未設定の場合は英語。
    例: `LANG=ja_JP.UTF-8` は日本語、`LC_ALL=C LANG=ja_JP.UTF-8` は `LC_ALL` が優先されて英語。
  - `usage_en()` を追加。英語の help (1 行 80 文字以下) で、内容は日本語版と同じ
    (gmp版は m の上限、pari版は 2^64 以上可の旨を表示)。
  - `usage()` の先頭で `is_japanese_env()` が偽なら `usage_en()` を呼ぶ。
  - 英語化したのは help のみ。エラーメッセージと実行ログは従来どおり日本語。
- **README.md / README_en.md** (新規)
  - 概要、2 つのバイナリの違い、必要なライブラリ、ビルド方法、引数、出力形式と例
    (u=1, u≠1, ログ例)、注意事項 (out*.dat の上書きと残留、スレッド数の自動調整、
    gmp版の速度)、ファイル構成を記載。英語版は日本語版と同じ内容。

### テスト結果
- `make test` は全て OK。
- 各種ロケール設定で help の言語が正しく切り替わることを pari/gmp 両版で確認。
- README の出力例が実際の出力と一致することを確認。

## 2026年12月09日 (JST) スレッドへの割り当てをラウンドロビンに変更、u を 1≦u<512 に制限 [ClaudeCode加筆]

### 変更理由
従来は範囲 [n, m) をスレッド数で連続ブロックに分割していたが、n=2, m=10^10 のように大小差が
大きい範囲では、大きい x を担当するスレッドほど分解に時間がかかり負荷が偏る。
そこで u 個ずつのブロックを各スレッドに順番に割り当てる方式にするよう依頼を受けた。
u ≠ 1 のときは約分できる x を飛ばすため、u ごとに区切ることで各ブロックの出力対象の個数を
揃える意図があり、あわせて u を 1≦u<512 に制限した。

### 依頼された仕様に対して指摘・修正した点
1. **約分判定**: 依頼では「u の約数の一覧を作り、x = u*n + 約数 の形の数は約分できるので飛ばす」
   とあったが、これは誤り。x/u が約分できるのは gcd(x, u) ≠ 1 のときで、x = u*k + r とすると
   gcd(x, u) = gcd(r, u)。r が u の約数かどうかとは一致しない。
   例 u=12: x=13 (r=1 は約数) は 13/12 で約分できない。x=22 (r=10 は約数でない) は
   22/12 = 11/6 で約分できる。
   → r = 0〜u-1 について `coprime[r] = (gcd(r,u) == 1)` の表を作り、これで判定する方式とした。
   出力される x は従来 (gcd(x,u) で判定) と完全に同じ。
   なお、どのブロックにも出力対象は φ(u) 個 (オイラー関数) ずつ含まれるので、u 個ずつの
   ブロックで割り当てれば約分による偏りは生じない (依頼の意図どおり)。
2. **誤記**: 依頼末尾の「T*u =< x < T*(u+1)」は本文の「(T+1)*u」の誤記と判断した。
3. **割り当ての起点**: 依頼文の「x=2 を 1 番、x=3 を 2 番」と式「1 番は 0≦x<u」とでは
   起点が食い違う (式どおりだと u=1, n=2 で x=2 は (2 mod T)+1 番)。
   範囲と重なる最初のブロックを 1 番とする方式 (前者) を採用した。ブロックの区切り
   (u の倍数) は同じで、何番から始めるかが違うだけ。範囲が狭い場合にも 1 番のファイルが
   空にならない利点がある。
4. **出力の順序**: 各ファイルは x の昇順だが、ファイルごとに飛び飛びの x を持つので、
   `cat out*.dat` では昇順にならない。全体を昇順にするには `sort -t: -k1,1n out*.dat` を使う
   (GNU sort の -n は任意桁の整数を正しく比較する)。

### 変更内容
- **main.c** (大幅に書き直し)
  - `MAX_U` (511) を追加。u は `unsigned long` で解析し、1〜511 以外は
    「エラー: u は1以上511以下の整数です」で終了。u を多倍長で扱う必要がなくなった。
  - 全スレッド共通の計算条件をまとめた `param_t` を追加
    (n, m, u, u^2, 最初のブロックの先頭 base0, ブロック数 nblocks, スレッド数, 約分判定表 coprime)。
  - `work_t` から担当範囲 (start, len) を削除し、`prm` (共通条件へのポインタ) と
    `blocks` (処理ブロック数) を追加。
  - ブロック番号 k = floor(x/u) について kfirst = floor(n/u), klast = floor((m-1)/u) とし、
    ブロック数 nblocks = klast - kfirst + 1。最初のブロックの通し番号を j=0 として、
    スレッド id (1始まり) は j = id-1, id-1+T, id-1+2T, ... を担当する。
  - `run_work` はブロックの先頭 base = base0 + j*u を T*u ずつ進めながら、ブロックと範囲の重なり
    [base+rlo, base+rhi) について余り r の表で約分判定し、出力対象だけを分解して書き出す。
    最初と最後のブロックは範囲の端で切り取られる。
  - スレッド数がブロック数より多い場合はブロック数に合わせて減らす (従来は範囲の個数に合わせていた)。
  - ログに u のブロック内出力対象数 (φ(u))、ブロック数、各スレッドの担当ブロック数と先頭 x を追加。
  - ヘルプ (日本語・英語) に u の範囲、割り当て方式、`sort` による昇順化を追記。
    pari版の「n,m,u は2^64以上も可」を「n,m は2^64以上も可」に変更。
  - `gcd_ul`, `parse_ul` を再追加 (約分判定表の作成、u とスレッド数の解析用)。
- **Makefile**: `make test` で `cat out*.dat` の代わりに `sort -t: -k1,1n out*.dat` で比較。
- **README.md / README_en.md**: u の範囲、スレッドへの割り当て方式と約分判定の説明、
  `sort` による昇順化、新しいログ例とファイル例、注意事項を更新。

### テスト結果
- `make test` は全て OK。
- gp で独立に計算した結果との比較: (n, m, u) = (2,3000,1), (5,2777,12), (7,1500,511),
  (1000,1517,510), (3,50,30), (2,9,7), (100,101,2), (2,6000,360) について、
  T = 1, 2, 3, 7, 64, 999 と pari/gmp 両版の組み合わせ 96 通りすべてで一致。
  (範囲の端がブロックの途中になる場合、ブロック数 < T の場合を含む)
- 2^64 をまたぐ範囲 (u=6) と 2^100 付近 (u=1) でも、以前 gp で検証した結果と一致。
- 負荷分散: pari版 T=8, n=2, m=2000000 で各スレッドの所要時間が 1.58〜1.81 秒に揃い、
  全体 1.81 秒 (変更前の連続分割では 2.05 秒)。

## 2026年12月09日 (JST) 並べ替え方法を sort -n -m に統一 [ClaudeCode加筆]

### 変更理由
出力ファイルを `sort -n -m` (数値比較での併合) で並べられるようにしてほしいとの依頼を受けた。
依頼では out001.dat に小さい数字が割り当てられるようにすればよいのではとの提案があった。

### 確認結果
- 現行の実装のままで `sort -n -m out*.dat` により正しく x の昇順に並ぶことを確認した。
  - 各スレッドは担当ブロックを x の小さい順に処理して書き出すので、各ファイル内は x の昇順。
    `sort -m` は入力の各ファイルが昇順であれば正しく併合できる。
  - 前回の変更で、範囲 [n, m) と重なる最初のブロックを 1 番スレッドに割り当てているので、
    提案どおり out001.dat の先頭が最小の x になっている (例: n=2 なら out001.dat の先頭は x=2)。
    ただし `sort -m` の正しさにとってこれは必須ではない。
  - `-n` は行頭の数字列 (x) を数値として比較する。x の後ろは ':' または '/' なので、
    u=1 の形式 `x:...` と u≠1 の形式 `x/u:...` のどちらでも x で比較される。
    x は重複しないので、比較が同点になることはない。
- 確認内容: pari/gmp 両版 × 7 条件 (u=1, 2, 12, 511, 360, 30 等、T=3〜999) の 14 通りで
  `sort -t: -k1,1n` の結果と一致。2^64 をまたぐ範囲、2^100 付近 (20 桁超の整数) でも
  gp で検証済みの結果と一致し、`LC_ALL=C` でも同じ結果になった。
  この環境の sort は uutils coreutils 0.10.0 (GNU coreutils ではない)。

### 変更内容 (処理の変更なし)
- **main.c**: 冒頭コメントと help (日本語・英語) の並べ替えコマンドを `sort -n -m out*.dat` に変更。
- **Makefile**: `make test` の比較を `sort -n -m out*.dat` に変更。
- **README.md / README_en.md**: 並べ替えコマンドを `sort -n -m out*.dat` に変更し、
  各ファイルが昇順なので `-m` で併合できること、out001.dat の先頭が最小の x になることを追記。

### テスト結果
- `make test` は全て OK。
- help の各行は日本語 40 文字以下、英語 80 文字以下。

## 2026年12月09日 (JST) sort の例に区切り文字 -t: / -t/ を明記 [ClaudeCode加筆]

### 変更理由
念のため、並べ替えの例に区切り文字 `-t:` または `-t/` を指定する形を記載してほしいとの依頼を受けた。

### 変更内容 (プログラムの処理の変更なし)
- **README.md / README_en.md**
  - 並べ替えの例を次の 2 通りに変更:
    - u = 1 の場合 (行は `x:...`) : `sort -n -m -t: -k1,1 out*.dat`
    - u ≠ 1 の場合 (行は `x/u:...`) : `sort -n -m -t/ -k1,1 out*.dat`
  - 区切り文字と `-k1,1` を指定することで、行頭の x だけを数値として比較させていることと、
    `sort -n -m out*.dat` でも同じ結果になることを追記。
  - u = 1 と u ≠ 1 の出力例のコマンドもそれぞれ `-t:` / `-t/` 付きに変更。
- **Makefile**: `make test` の比較を u = 1 は `-t: -k1,1`、u = 2 は `-t/ -k1,1` 付きに変更。
- help は 1 行の文字数制限があるため変更せず、従来どおり `sort -n -m out*.dat` を表示。

### テスト結果
- u = 1 で `-t:`、u ≠ 1 で `-t/` を指定した `sort -n -m` の結果が、`sort -t: -k1,1n` と
  16 通り (pari/gmp 両版、T=2〜999、u=1, 2, 6, 12, 360, 511、2^64 をまたぐ範囲、2^100 付近) で一致。
- `make test` は全て OK。

## 2026年12月09日 (JST) help に sort の例を1行で記載 [ClaudeCode加筆]

### 変更理由
help の1行の文字数制限をはずすので、sort の例を1行で載せてほしいとの依頼を受けた。
従来の help は 40 文字制限のため区切り文字なしの `sort -n -m out*.dat` を表示していた。

### 変更内容
- **main.c**
  - 日本語 help の並べ替えの例を、u=1 用と u>1 用の 2 行に変更 (各 42 文字):
    - `  昇順(u=1): sort -n -m -t: -k1,1 out*.dat`
    - `  昇順(u>1): sort -n -m -t/ -k1,1 out*.dat`
  - 英語 help も同様に変更 (各 47 文字、80 文字以下):
    - `  sorted (u=1): sort -n -m -t: -k1,1 out*.dat`
    - `  sorted (u>1): sort -n -m -t/ -k1,1 out*.dat`
  - 冒頭コメントの並べ替えコマンドも `-t:` / `-t/` 付きに変更。
  - 上記 2 行は行の長さ制限の対象外である旨をコメントで明記。その他の help の行は従来どおり
    日本語 40 文字以下、英語 80 文字以下。

### テスト結果
- `make test` は全て OK。help の表示を日本語・英語の両方で確認。

## 2026年12月09日 (JST) help の文字数規定を削除 [ClaudeCode加筆]

### 変更理由
help の1行の文字数の規定 (日本語 40 文字以下、英語 80 文字以下) 自体を削除するよう依頼を受けた。

### 変更内容
- **CLAUDE.md**: 「コード修正時のお願い」から
  「helpの1行の文字数は40文字以下でお願いします。英文は80文字以下でお願いします。」を削除。
- **main.c**: 規定がなくなったため、help 関連のコメントから文字数制限の記述を削除
  (`usage` の「(1行40文字以下)」、`usage_en` の「(1行80文字以下)」、
  sort の例の「(行の長さ制限の対象外)」)。help の表示内容は変更なし。

### テスト結果
- `make test` は全て OK。

## 2026年12月09日 (JST) m の下限を 3 に修正 [ClaudeCode加筆]

### 変更理由
n は 2 以上かつ n < m なので、m は実際には 3 以上でなければならない。help などで
「m は 2 以上」と記載していた点の修正依頼を受けた。

### 変更内容
- **main.c**
  - m の検査を `mpz_cmp_ui(prm.m, 2) < 0` から `mpz_cmp_ui(prm.m, 3) < 0` に変更し、
    エラー文を「エラー: m は3以上の整数です」に変更。
    (従来も m=2 は n<m の検査でエラーになっていたので、動作上の違いはエラー文のみ)
  - help の m の説明を日本語「終了する数 (3以上, n<m)」、英語「end number (>= 3, n < m)」に変更。
- **README.md / README_en.md**: 引数表の m を「3 以上」/「>= 3」に変更。

### テスト結果
- `make test` は全て OK。
- m=2 は「m は3以上の整数です」でエラー終了。m=3 (T=4) は x=2 の 1 行 `2:5.` を出力し、
  ブロック数 1 に合わせてスレッド数が 1 になることを確認。

## 2026年12月09日 (JST) GPLv2 以降のライセンス表記を追加 [ClaudeCode加筆]

### 変更理由
本プログラムを GNU General Public License バージョン 2 またはそれ以降 (GPL-2.0-or-later) として
GitLab で公開するため。著作者は 松元隆二 <matsumoto.ryuji959(AT)mail.kyutech.jp>。
CLAUDE.md と LOG.txt は公開対象から除外する。

### ライセンスの整合性
- PARI/GP は GPL v2 以降、GMP は LGPL v3 または GPL v2 以降の選択制で、いずれも
  GPL-2.0-or-later と両立する。pari 版バイナリは PARI にリンクするため GPL 系での公開が必要であり、
  今回の選択はその条件を満たす。

### 変更内容
- **COPYING** (新規): GPLv2 の全文 (Debian/Ubuntu の /usr/share/common-licenses/GPL-2 を複製)。
- **main.c, factor.h, factor_pari.c, factor_gmp.c, Makefile**: 冒頭コメントに以下を追加。
  - `Copyright (C) 2026 松元隆二 <matsumoto.ryuji959(AT)mail.kyutech.jp>`
  - `SPDX-License-Identifier: GPL-2.0-or-later`
  - GPL の標準の告知文 (再配布・改変の許諾、無保証、ライセンス入手先 <https://www.gnu.org/licenses/>)
  - プログラムの処理は変更なし。
- **Makefile**: 公開しない CLAUDE.md を参照していたコメント 2 箇所を「仕様の出力例」
  (test/expect_u*.txt) に変更。
- **README.md / README_en.md**: 「ライセンス」/「License」節を追加 (著作権表示、GPL-2.0-or-later、
  無保証、COPYING への案内、PARI/GP と GMP のライセンス、Claude Code を使用して作成した旨)。
  ファイル構成の表に COPYING を追加。
- **.gitignore** (新規): git リポジトリにしたときに CLAUDE.md, LOG.txt, TODO.txt, RECHECK.txt,
  .claude/ とビルド・実行の生成物 (*.o, バイナリ, out*.dat) を含めないための設定。

### 注意
- 本 CHANGELOG.md の過去の記載には CLAUDE.md や LOG.txt への言及が残っている (履歴のため変更していない)。

### テスト結果
- `make clean; make` で警告なし、`make test` は全て OK。

## 2026年12月09日 (JST) 英語版 README の著作者名をローマ字表記に変更 [ClaudeCode加筆]

### 変更内容
- **README_en.md**: License 節の著作権表示を
  `Copyright (C) 2026 MATSUMOTO Ryuji <matsumoto.ryuji959(AT)mail.kyutech.jp>` に変更。
- README.md (日本語版) とソースファイル冒頭の著作権表示は「松元隆二」のまま変更なし。

## 2026年12月09日 (JST) ソース冒頭の著作者名を日本語・ローマ字併記に変更 [ClaudeCode加筆]

### 変更内容
- **main.c, factor.h, factor_pari.c, factor_gmp.c, Makefile**: 冒頭コメントの著作権表示を
  `Copyright (C) 2026 松元隆二 (MATSUMOTO Ryuji) <matsumoto.ryuji959(AT)mail.kyutech.jp>` に変更。
  ライセンスの告知文が英語のため、日本語を読まない利用者にも著作者名が分かるようにした。
- README.md (日本語版) は「松元隆二」、README_en.md (英語版) は「MATSUMOTO Ryuji」のまま。
- プログラムの処理は変更なし。`make` で警告なし、`make test` は全て OK。

## 2026年12月09日 (JST) 標準出力のログを英語化 [ClaudeCode加筆]

### 変更理由
親スレッドが標準出力に出すログを、日本語環境を含めて常に英語にするよう依頼を受けた。

### 変更内容
- **main.c**: `[log]` 行をすべて英語に変更。help と違いロケールによる切り替えはせず、常に英語。
  | 変更前 | 変更後 |
  |---|---|
  | `range   : x = A .. B (N 個)` | `range   : x = A .. B (count: N)` |
  | `u       : U (ブロック内の出力対象 P 個)` | `u       : U (outputs per block: P)` |
  | `blocks  : N 個 (1ブロック = u 個)` | `blocks  : N (block size = u)` |
  | `thread   i : ブロック N 個, 先頭 x = X -> F` | `thread   i : N blocks, first x = X -> F` |
  | `N スレッド起動` | `N threads started` |
  | `thread   i : エラー F (msg)` | `thread   i : error F (msg)` |
  | `thread   i : 出力 N 行, skip S, T 秒` | `thread   i : N lines, S skipped, T sec` |
  | `合計 : 出力 N 行, skip S` | `total   : N lines, S skipped` |
  | `経過時間 : T 秒` | `elapsed : T sec` |
  (`backend`, `threads` の行は元から英語)
  - 冒頭コメントに「(環境によらず英語)」を追記。
  - 標準エラー出力のエラーメッセージ (引数エラー等) は対象外で、日本語のまま。
- **README.md / README_en.md**: ログ例を新しい出力に差し替え、ログは環境によらず英語である旨を記載
  (英語版の「The log messages are in Japanese.」を「The log messages are always in English.」に変更)。

### テスト結果
- `make` で警告なし、`make test` は全て OK。
- `LANG=ja_JP.UTF-8` と `LANG=C` の両方でログが英語で出力されることを確認。

## 2026年12月09日 (JST) エラーメッセージを環境に応じて日本語・英語で切り替え [ClaudeCode加筆]

### 変更理由
引数が不正なときのエラーメッセージを、日本語環境では日本語 (従来どおり)、英語環境では英語で
表示するよう依頼を受けた。

### 変更内容
- **main.c**
  - 言語フラグ `g_japanese` (1:日本語, 0:英語) と、環境に応じて文字列を選ぶマクロ
    `MSG(ja, en)` を追加。`main` の先頭で help と同じ `is_japanese_env()`
    (LC_ALL > LC_MESSAGES > LANG で最初の空でない値が "ja" で始まるか) の結果を設定する。
  - 標準エラー出力のメッセージ 12 箇所を `MSG` で切り替え。日本語の文言は変更なし。
    | 日本語 (従来どおり) | 英語 |
    |---|---|
    | エラー: スレッド数は1〜999です | error: number of threads must be 1-999 |
    | エラー: n は2以上の整数です | error: n must be an integer >= 2 |
    | エラー: m は3以上の整数です | error: m must be an integer >= 3 |
    | エラー: m の最大値は ... です | error: maximum value of m is ... |
    | エラー: n < m としてください | error: n must be less than m |
    | エラー: u は1以上511以下の整数です | error: u must be an integer from 1 to 511 |
    | エラー: m-n が大きすぎます (2 箇所) | error: m-n is too large |
    | エラー: バックエンド初期化失敗 | error: backend initialization failed |
    | エラー: メモリ不足 | error: out of memory |
    | エラー: スレッド状態確保失敗 | error: cannot allocate thread state |
    | エラー: pthread_create: ... | error: pthread_create: ... |
  - 引数エラー以外の実行時エラー (メモリ不足など) も、一貫性のため同様に切り替えた。
  - 標準出力の `[log]` 行は従来どおり常に英語。
- **README.md / README_en.md**: エラーメッセージも help と同じ判定で日本語または英語になる旨を追記。

### テスト結果
- `make` で警告なし、`make test` は全て OK。
- `LANG=ja_JP.UTF-8` と `LANG=C` で、引数エラー 7 種 (スレッド数、n、m の下限、n<m、u の範囲、
  gmp 版の m の上限、m-n の大きさ) がそれぞれ日本語・英語で表示されることを確認。

## 2026年12月09日 (JST) 第4引数 u を必須化、第5引数 max_prime を追加 [ClaudeCode加筆]

### 変更理由
仕様変更の依頼を受けた。第4引数 u を必須にし、第5引数 max_prime を追加する。
max_prime 以下の素数だけで構成される (x^2+u^2 の素因数がすべて max_prime 以下の) 数だけを出力し、
0 の場合は制限なしですべて出力する。max_prime の上限は 2^32-1 (依頼文の 3^32-1 は 2^32-1 の誤記と確認済み)。
max_prime が小さい場合、gmp版は試し割りだけで結果が求まる。

### 使い方 (変更後)
```
./thread-factor2n1-pari T n m u max_prime
./thread-factor2n1-gmp  T n m u max_prime
```
- u : 1≦u<512 (必須、省略時 1 の扱いは廃止)
- max_prime : 0≦max_prime≦2^32-1 (4294967295)。0 は制限なし。

### 設計
- **素因数の性質の利用**: gcd(x,u)=1 のとき、奇素数 p が x^2+u^2 を割るなら (x/u)^2 ≡ -1 (mod p) なので
  p ≡ 1 (mod 4)。また x, u が両方奇数なら x^2+u^2 ≡ 2 (mod 4) なので 2 は高々 1 個。
  よって素因数は 2 と 4 で割って 1 余る素数だけで、試し割りはそれらの素数だけで十分 (手間が約半分)。
  出力対象はすべて gcd(x,u)=1 (それ以外は飛ばしている) なので常に成り立つ。
- **試し割りのみのモード**: max_prime が 2^20 (TRIAL_ONLY_MAX) 以下なら、両版とも max_prime 以下の
  素数による試し割りだけで判定する。割り切れずに残った部分が 1 でなければ、その素因数はすべて
  max_prime より大きいので出力しない。ログに `(trial division only)` と表示する。
- **それ以外のモード**: max_prime が 0 (制限なし) または 2^20 より大きい場合は従来どおり素因数分解し、
  最大の素因数が max_prime 以下かで判定する。

### 変更内容
- **factor.h**
  - `int fb_write_factors(FILE *fp, const mpz_t N)` を廃止し、
    `char *fb_factor_str(const mpz_t N, unsigned long max_prime)` に変更。素因数を
    "p1,p2,...,pk" の文字列 (malloc で確保、呼び出し側で free) で返し、max_prime を超える素因数が
    あれば NULL を返す。前提条件 (N = x^2+u^2, gcd(x,u)=1) と素因数の性質をコメントに明記。
  - `fb_global_init(void)` を `fb_global_init(unsigned long max_prime)` に変更。
  - 試し割りのみのモードかを返す `int fb_trial_only(void)` を追加 (ログ表示用)。
- **factor_gmp.c**
  - 試し割り用の素数表 `g_primes` (2 と 4k+1 型の素数、昇順) を `fb_global_init` で
    エラトステネスのふるいにより作成。上限 `g_bound` は、試し割りのみのモードでは max_prime、
    それ以外は SMALL_TRIAL (10000、従来の TRIAL_LIMIT と同じ)。`fb_global_end` で解放。
  - `factor_all`: 素数表で試し割り。n < p^2 になれば残りは 1 か素数 (素因数はすべて 2 か 4k+1 型で、
    p 未満のものは割り終えているため)。表を使い切ったら、試し割りのみのモードでは残りがあれば 0
    (条件外)。それ以外は、残りが g_bound^2 未満なら素数、そうでなければ `factor_rec` へ。
    max_prime を超える素数が見つかったら 0 を返す。
  - `factor_rec`: max_prime を超える素因数が見つかった時点で打ち切って 0 を返すように変更。
  - `fb_factor_str`: 素因数を昇順ソートし、`mpz_get_str` で文字列を組み立てて返す。
- **factor_pari.c**
  - 試し割りのみのモード (max_prime ≦ 2^20) では `Z_factor_limit(G, max_prime+1)` を使う。
    これは max_prime 以下の素数で試し割りし、割り切れずに残った部分を最後の要素として返すので、
    最後の要素が max_prime 以下であることが条件を満たす必要十分条件 (残りが合成数なら max_prime^2
    より大きい)。それ以外は従来どおり `Z_factor`。
  - `Z_factor_limit` の試し割りが事前計算した素数表に収まるよう、素数表の上限 `PARI_MAXPRIME` を
    2^20 から 2^20+1024 に変更。当初は max_prime < 2^20 のときだけ試し割りのみとしていたが、
    max_prime = 2^20 で 132 秒かかったため、gmp版と同じ ≦ 2^20 に揃えた (1.9 秒に短縮)。
  - mpz → 10進文字列の変換バッファを自前で確保するように変更 (GMP のメモリ関数に依存しないため)。
  - `fb_factor_str`: 文字列を組み立てて返す。
- **main.c**
  - 引数は 5 個必須 (`argc != 6` なら使い方を表示して終了)。u の省略時 1 の扱いを廃止。
  - `MAX_PRIME_LIMIT` (4294967295 = 2^32-1) を追加し、max_prime を検査。範囲外は
    「エラー: max_prime は0以上4294967295以下の整数です」/
    「error: max_prime must be an integer from 0 to 4294967295」。
  - `param_t` に `max_prime`、`work_t` に `filtered` (条件外で出力しなかった数) を追加。
  - `run_work`: N を計算して `fb_factor_str` を呼び、NULL なら filtered を数えて次へ。
    そうでなければ「x[/u]:素因数.」を出力。
  - `fb_global_init` の呼び出しを、ログ出力の前に移動 (`fb_trial_only()` をログに出すため)。
  - ログに `[log] max_prime : ...` 行 (0 なら `(no limit)`、試し割りのみなら
    `(trial division only)`) を追加。スレッドごとと合計の行に `filtered` を追加。
  - help (日本語・英語) を `T n m u max_prime` に変更し、max_prime の説明を追加。
- **Makefile**: `make test` を 5 引数に変更し、max_prime=13 (u=1, n=2, m=10) と max_prime=17
  (u=2, n=2, m=22) のテストを追加 (pari/gmp × T=1,3 の計 16 項目)。
- **test/expect_u1_p13.txt, test/expect_u2_p17.txt** (新規): 上記テストの期待値。
- **README.md / README_en.md**: 使い方・引数表を更新、「max_prime による絞り込み」節を追加、
  実行例とログ例を 5 引数に更新、注意事項に max_prime による高速化を追記。

### テスト結果
- `make test` は全 16 項目 OK。
- gp で独立に計算した結果との比較: (n, m, u) = (2, 20000, 1), (5, 8000, 12), (1000, 9000, 7),
  (2, 6000, 360), (10^12, 10^12+5000, 1), (4294900000, 4294905000, 3) と
  max_prime = 0, 1, 2, 5, 97, 1000, 2^20-1, 2^20, 2^20+1, 100000007, 2^32-1、pari/gmp 両版
  (スレッド数はランダムに 1〜9) の 132 通りすべて一致。閾値修正後も境界 (2^20-1, 2^20, 2^20+1) の
  18 通りで一致。
- max_prime=2^32 は日英それぞれのエラー、引数 5 個 (max_prime なし) は使い方を表示して終了。
- 速度 (x = 2^64-10^5 〜 2^64-2, u=1, 8 スレッド):
  | max_prime | gmp版 | pari版 |
  |---|---|---|
  | 1000 | 0.03 秒 | 0.27 秒 |
  | 2^20 | 7.0 秒 | 1.9 秒 |
  | 0 (制限なし) | 300 秒で打ち切り | 131 秒 |

## 2026年12月09日 (JST) gmp版の m の上限を試し割りのみのモードで撤廃、CLAUDE.md の仕様を更新 [ClaudeCode加筆]

### 変更理由
max_prime が 1〜2^20 の場合は試し割りだけで判定するので、x が 2^64 を超えても計算時間はほとんど
変わらない (多倍長の除算 1 回のコストが少し増えるだけ)。そのため gmp版の m の上限 (2^64-1) を
この場合に限り撤廃した。あわせて CLAUDE.md の仕様を新しい引数に合わせて更新した。

### 変更内容
- **factor.h**: `int fb_max_m(mpz_t lim)` を `int fb_max_m(mpz_t lim, unsigned long max_prime)` に変更。
  上限が max_prime によって変わることをコメントに明記。
- **factor_gmp.c**: `fb_max_m` は max_prime が 1〜TRIAL_ONLY_MAX (2^20) なら 0 (上限なし) を返し、
  それ以外は従来どおり 2^64-1。
- **factor_pari.c**: 引数の追加のみ (従来どおり上限なし)。
- **main.c**
  - m の上限検査を max_prime の検査の後に移動 (上限が max_prime に依存するため)。
  - エラー文を「エラー: m の最大値は 18446744073709551615 です (max_prime が1〜1048576なら制限なし)」/
    「error: maximum value of m is 18446744073709551615 (no limit if max_prime is 1-1048576)」に変更。
  - gmp版の help に「(max_prime が1〜2^20なら試し割りのみで制限なし)」/
    「(no limit if max_prime is 1-2^20: trial division only)」を追加。
- **README.md / README_en.md**: バイナリの表の gmp版の範囲と注意事項を更新。
- **CLAUDE.md**: 「依頼したい内容」の引数の仕様を更新 (引数は 5 つで必須、m は 3 以上、u は 1≦u<512、
  第 5 引数 max_prime の説明を追加)。出力例に対応する u と max_prime の値を追記。

### テスト結果
- `make test` は全 16 項目 OK。
- 2^64 をまたぐ範囲 (u=1, 6) と 2^100 付近で max_prime = 1000, 2^20 の 12 通り、gmp/pari/gp の結果が一致。
- x = 2^64 〜 2^64+10^6 (100 万個), max_prime=2^20 で gmp版 (88 秒) と pari版 (40 秒) の結果が一致。
- 提供されたサンプル x = 3368860595629684176737912447873 (31 桁、約 2^101、x^2+1 の最大素因数は 3449)
  の前後 1000 個で、max_prime = 3449, 3448, 2^20 の 6 通りが gmp/pari/gp で一致。3449 と 2^20 では
  この x の 1 行だけが出力され、3448 では出力されない (max_prime と等しい素因数を含む境界も正しい):
  `3368860595629684176737912447873:2,5,37,113,113,181,193,293,433,509,881,937,1093,1217,1301,1429,1489,2137,2161,2393,2693,3413,3449.`
- gmp版で max_prime が 0 または 2^20+1 のときは、従来どおり m > 2^64-1 がエラーになることを確認。

## 2026年12月09日 (JST) README_en.md に AtanList 用であることの説明を追加 [ClaudeCode加筆]

### 変更内容
- **README_en.md**: README.md の冒頭にユーザが追記した「別提供のプログラムAtanList用の素因数分解表を
  作成します。」を英訳し、
  「It creates prime factorization tables for AtanList, a separately distributed program.」
  として README.md と同じ位置 (概要の 2 文の直後、Japanese version へのリンクの前) に追加。
- プログラムの変更はなし。

## 2026年12月09日 (JST) README.md に必要なライブラリのインストール方法を追加 [ClaudeCode加筆]

### 変更内容
- **README.md**: 「必要なもの」節の下に「インストール方法」小節を追加。
  - `sudo apt update` / `sudo apt install build-essential libgmp-dev libpari-dev` のコマンド例を記載。
  - ユーザの指示により、コマンドは Ubuntu 26.04 限定 (同環境でのみ確認) である旨を注記。
    他の Debian 系でもほぼ同じはずだが、パッケージ名やバージョンが異なる場合がある旨も併記。
  - `build-essential` で gcc と make が入ること。
  - `libpari-dev` は `libpari-gmp-tls9` に依存しているため、スレッド対応の TLS 版が自動で入ること
    (Ubuntu 26.04 では `libpari.so` が `libpari-gmp-tls.so.2.17.3` へのリンクであることを確認済み)。
  - 検算用に `pari-gp` (ビルドには不要) を入れると便利であること。
- 確認した環境: Ubuntu 26.04.1 LTS、libgmp-dev 2:6.3.0+dfsg-5ubuntu2、libpari-dev 2.17.3-1、
  libpari-gmp-tls9 2.17.3-1 (`apt-cache depends libpari-dev` で依存関係を確認)。
- **README_en.md**: 同じ内容を英訳し、「Requirements」節の下に「Installation」小節として追加
  (Ubuntu 26.04 限定の注記は「tested on Ubuntu 26.04 only」と太字で記載)。
- プログラムの変更はなし。

## 2026年12月10日 (JST) README_en.md の冒頭をユーザによる README.md の書き換えに合わせて更新 [ClaudeCode加筆]

### 変更内容
- **README.md** (ユーザが編集): 見出しを「円周率のarctan関係式(Machin-like formula)を探索するときに用いる
  素因数分解表を作成するプログラムthread-factor2n1」に変更。見出し直後に用途の説明文
  (thread-factor2n1-pari/thread-factor2n1-gmp は arctan 関係式探索用の素因数分解表を作成し、
  別提供の AtanList で用いる) を追加し、従来の「別提供のプログラムAtanList用の素因数分解表を作成します。」の行を削除。
- **README_en.md**: 上記に合わせて英訳を更新。
  - 見出し: `# thread-factor2n1: a program that creates prime factorization tables for searching arctan formulas for pi (Machin-like formulas)`
  - 見出し直後に「thread-factor2n1-pari / thread-factor2n1-gmp are programs that create prime factorization
    tables used when searching for arctan formulas for pi (Machin-like formulas). The tables are used by AtanList,
    a separately distributed program.」を追加。
  - 従来の「It creates prime factorization tables for AtanList, a separately distributed program.」を削除。
- プログラムの変更はなし。

## 2026年12月10日 (JST) プログラム名を thread-factor2n1 から factor4n1 に変更 [ClaudeCode加筆]

### 変更内容
ユーザの指示により、名前が長いため先頭の "thread-" を削除し、数字を 2n1 から 4n1 に変更した。
- `thread-factor2n1-pari` → `factor4n1-pari`
- `thread-factor2n1-gmp`  → `factor4n1-gmp`
- 見出し等のプログラム全体の名前 `thread-factor2n1` → `factor4n1`

変更したファイル (いずれも `thread-factor2n1` → `factor4n1` の機械的な置換):
- **Makefile**: `PARI_BIN` / `GMP_BIN` の値と冒頭コメントの make pari / make gmp の説明。
  `last updated` を 2026年12月10日 に更新。clean / test ターゲットは変数経由なので自動的に新しい名前になる。
- **README.md / README_en.md**: 見出し、冒頭の説明文、バイナリ表、ビルド・使い方・実行例のコマンド。
- **.gitignore**: 除外するバイナリ名。
- **CLAUDE.md**: バイナリ名の仕様。
- ソースコード (main.c 等) にはプログラム名が埋め込まれていない (help は argv[0] を表示) ため変更なし。

### 確認
- 旧名のバイナリ (未登録の生成物) を削除し、make clean → make で factor4n1-pari / factor4n1-gmp が
  作成されることを確認。
- make test 全 16 項目 OK。`./factor4n1-gmp -h` で新しい名前が表示されることを確認。
- なお作業ディレクトリ名 (thread-factor.claude) やリポジトリ上の場所は変更していない。

## 2026年12月11日 (JST) 親スレッドのログを標準出力から out000.txt に変更、既存ならエラー [ClaudeCode加筆]

### 仕様変更
- これまで標準出力に出していた親スレッドのログ (`[log] ...` の行すべて) を、カレントディレクトリの
  `out000.txt` に出力するようにした。標準出力には何も表示しない。
- help (`-h` / `--help`、引数の個数が違う場合の使い方表示) はこれまでどおり標準出力に表示する。
- エラーメッセージはこれまでどおり標準エラー出力 (日本語環境では日本語、それ以外は英語)。
- `out000.txt` が既に存在する場合はエラーとし、計算も `out001.dat` 等の書き込みも行わずに
  終了コード 1 で終了する。
  - 日本語: `エラー: out000.txt が既に存在します (削除してから実行してください)`
  - 英語:   `error: out000.txt already exists (remove it before running)`
  - 存在以外の理由で作成できない場合 (書き込み権限がない等) は
    `エラー: out000.txt を作成できません: <理由>` / `error: cannot create out000.txt: <理由>`。

### 実装 (main.c)
- `#define LOG_FILE "out000.txt"` を追加。
- 引数チェックがすべて通った後、`fb_global_init()` の前で `fopen(LOG_FILE, "wx")` によりログファイルを開く。
  `"x"` は C11 の排他的作成モードで、ファイルが既に存在すると失敗し errno が EEXIST になる。
  存在確認と作成が 1 回の open (O_CREAT|O_EXCL) で行われるため、確認してから作るまでの間に
  別のプロセスがファイルを作ってしまう競合も起きない。
  引数が不正な場合はこれより前でエラー終了するので、`out000.txt` は作られない。
- ログ出力の `printf` / `gmp_printf` / `fflush(stdout)` を `fprintf(logfp, ...)` /
  `gmp_fprintf(logfp, ...)` / `fflush(logfp)` に置き換え (機械的な置換)。スレッドの書き込みエラー時の
  `[log] thread N : error ...` 行も同様に out000.txt へ出力する。
- 終了時に `fclose(logfp)`。
- help (日本語・英語) に `ログ: out000.txt (既にあればエラー)` / `Log   : out000.txt (error if it already exists)`
  の行を追加。
- ファイル冒頭コメントの出力の説明を更新、`last updated` を 2026年12月11日 に更新。

### Makefile
- `LOG_FILE = out000.txt` を追加。
- `make test` では各実行の前に `out*.dat` と一緒に `out000.txt` も削除する (2 回目以降の実行が
  エラーにならないように)。終了後も削除する。
- `make clean` で `out000.txt` も削除する。
- `last updated` を 2026年12月11日 に更新。

### その他
- **.gitignore**: `out000.txt` を追加。
- **README.md / README_en.md**: 使い方 (help は標準出力、ログは out000.txt)、出力 (ログファイルの説明、
  既存ならエラー、`out*.dat` に含まれないので sort の対象外)、ログの例 (`cat out000.txt` で表示、
  2 回目の実行でエラーになる例)、注意 (out000.txt が既存なら out001.dat 等も上書きされない) を更新。
- **CLAUDE.md**: 「親スレッドはstdout」の仕様を、ログは out000.txt に出力 (既存ならエラー)、ヘルプなどは stdout、
  という記述に更新し、文の形をそろえて 1 行ずつに整理。あわせて、pari 版と gmp 版のバイナリ名の 2 項目が
  1 行につながって「。。」で終わっていた箇所を 2 行に分けた。

### 確認
- make で警告なし。make test 全 16 項目 OK (test 後に out000.txt が残らないことも確認)。
- 作業用ディレクトリで pari 版 T=3, n=2, m=10, u=1 を実行し、標準出力は空、out000.txt に従来と同じログが
  出ることを確認。続けて gmp 版を実行すると日本語のエラー、`LANG=C` で英語のエラーになり、終了コード 1。
- 引数不足の場合は従来どおり help を標準出力に表示 (終了コード 1)。`-h` の help に out000.txt の行が出ることを確認。

## 2026年12月12日 (JST) 引数 n, m に指数形式 (仮数e指数) を追加 [ClaudeCode加筆]

### 仕様
- CLAUDE.md への追記 (「引数で指数形式を受け付けるように変更。」) に従い、第2引数 n と第3引数 m で
  「仮数e指数」形式を受け付けるようにした。値は 仮数 × 10^指数。
  - 仮数・指数とも符号なしの 10 進整数 (数字のみ)。`e` の代わりに大文字の `E` も可。
  - 例: `1e20` = 10^20、`25e3` = 25000、`3E30` = 3×10^30、`1001e0` = 1001。
  - 従来の通常の整数表記もそのまま使える。
  - 受け付けない例: `e5` (仮数なし)、`1e` (指数なし)、`+1e5`、`1e+5`、`1e-2` (符号)、`1.5e3` (小数)、
    `1ee2`、`1e2e3`、`1e5x`、`1e20+1000` (式)。いずれも従来と同じ「n は2以上の整数です」等のエラー。
  - `0e5` は形式としては受け付けるが値が 0 なので、範囲チェック (n ≧ 2, m ≧ 3) でエラーになる。
  - 指数の上限は 200 (MAX_EXP)。ユーザの指示による (当初は 100000 で実装したが 200 に変更)。
    `1e999999999` のような指定で巨大な数を作ろうとしてメモリと時間を大量に使うのを防ぐ意味もある。
    指数が 200 を超える場合もエラー。
- n, m 以外の引数 (T, u, max_prime) は従来どおり通常の整数のみ。

### 実装 (main.c)
- `parse_mpz()` を拡張:
  - `strpbrk(s, "eE")` で `e`/`E` を探し、無ければ従来どおり `is_digits` + `mpz_set_str`。
  - あれば、`e` より後を既存の `parse_ul()` で指数として解析し (数字のみ、unsigned long に収まること)、
    MAX_EXP 以下か確認。`e` より前を仮数として取り出し (malloc でコピー)、`is_digits` + `mpz_set_str`。
    2 個目の `e` は指数部の数字チェックで弾かれる。
  - 値は GMP の `mpz_ui_pow_ui(p10, 10, 指数)` と `mpz_mul` で正確に計算 (浮動小数点を使わないので誤差なし)。
  - `parse_ul()` が後ろで定義されているため、前方宣言を追加。
- n, m のエラーメッセージに「(指数形式 1e20 なども可、指数は200まで)」/
  「(exponent form such as 1e20 is allowed, exponent up to 200)」を追加。
- help (日本語・英語) に「n,m は指数形式も可 (例: 1e20 = 10^20, 25e3 = 25000)」/
  「n, m may be in exponent form (e.g. 1e20 = 10^20, 25e3 = 25000)」を追加。
- ファイル冒頭コメントに指数形式の説明を追加、`last updated` を 2026年12月12日 に更新。

### README.md / README_en.md
- 引数表の n, m に「指数形式も可」を追加。
- 指数形式の説明 (書式、E も可、指数の上限 200、例、使えない形式) とコマンド例を追加。
  m を 10^20+1000 のように指定したい場合は式が書けないので、通常の整数か `10000000000000001e4` のような
  仮数を工夫した形で書く例も載せた。

### 確認
- make で警告なし。make test 全 16 項目 OK。
- pari/gmp とも `2 1e3 1001e0 1 0` → x = 1000 のみ `1000:101,9901.`、`2 25e3 2501E1 1 0` → x = 25000..25009、
  `2 1e20 100000000000000000020 1 0` → x = 10^20..10^20+19 になることをログで確認
  (gmp 版の後者は max_prime=0 で m > 2^64-1 のため従来どおりエラー)。
- 上記の不正な形式 11 通りと `LANG=C` の英語メッセージがエラーになることを確認。
- pari 版 `3 3e30 <3*10^30+200> 2 0` の出力 100 行が gp の factor の結果と一致。
- 指数の上限を 200 に変更後、pari 版で n = 1e200 (上限ちょうど)、max_prime=1000 が受け付けられること、
  n = 1e201 / m = 1e201 がエラー (日本語・英語) になることを確認。make test 全 16 項目 OK。
- 確認作業中、pari 版で n = 1e100 (x^2+1 は約 200 桁) を max_prime=0 で完全分解しようとして終わらなかったため停止
  (指数形式の不具合ではなく、200 桁の分解が重いだけ)。
