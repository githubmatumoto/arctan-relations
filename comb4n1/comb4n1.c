/*
 * comb4n1.c  -- 4n+1型素数の組み合わせ num について
 *                num = x^2 + u^2, 2*num = x^2 + u^2 となる x, u を探索する
 *
 * [ClaudeCode加筆] 初期実装 (依頼したい内容1: シングルスレッド + GMP 版)
 * [ClaudeCode加筆] 2026-12-10: プログラム名を comb4n1 に変更、u < 512 に変更、
 *                  シングルスレッド版の計算結果を標準出力に変更
 * [ClaudeCode加筆] 2026-12-10: 依頼したい内容2: __uint128_t による高速化。
 *                  num < 2^127 の間は uint128 で計算し、それ以上は GMP に切り替える。
 * [ClaudeCode加筆] 2026-12-10: 依頼したい内容3: 128bit を超える場合は GMP ではなく
 *                  簡易多倍長 (256bit 固定長) で計算する (GMP は -DUSE_GMP 時のみ)。
 *                  sqrt(num) の近似値による高速な事前判定 (フィルタ) を追加。
 * [ClaudeCode加筆] 2026-12-10: 仕様変更 max_num < 2^133 に対応 (LOG2_MAX 既定 133)。
 *                  大きい num 用に余り r = n - x0^2 を使うフィルタを追加し、
 *                  256bit 経路にもフィルタを適用。
 * [ClaudeCode加筆] 2026-12-10: 依頼したい内容4: マルチスレッド化 (pthread)。
 *                  親スレッドは標準出力にログ、子スレッド i は outNNN.dat に結果を出力。
 * [ClaudeCode加筆] 2026-12-10: 依頼したい内容5: 中断と再スタート (-DENABLE_RESTART 時のみ)。
 * [ClaudeCode加筆] 2026-12-10: -DENABLE_RESTART 版のプログラム名を comb4n1_re に (Makefile で両方生成)。
 * [ClaudeCode加筆] 2026-12-10: 進捗ログは定期的に出さず SIGUSR2 を受けたときに出す。
 *                  中断 (SIGINT/SIGTERM) と再スタート位置の表示は通常版でも行う
 *                  (-DENABLE_RESTART で変わるのは -r による再開の可否のみ)。
 * [ClaudeCode加筆] 2026-12-11: T = 1 の計算結果も out001.dat に出力する (標準出力はログのみ)。
 * [ClaudeCode加筆] 2026-12-11: ログを標準出力ではなく out000.txt に出力する。comb4n1 は
 *                  out000.txt が既にあればエラーで停止、comb4n1_re は out000.txt に追記する。
 * [ClaudeCode加筆] 2026-12-11: ヘルプの T の説明を「計算を行う子スレッドの数」に変更
 *                  (T = 1 を「シングルスレッド」と書くとスレッド未使用と誤解されるため)。
 * [ClaudeCode加筆] 2026-12-11: スレッド数の上限を 1024 から 999 に変更 (outNNN.dat が 3 桁のため)。
 * [ClaudeCode加筆] 2026-12-18: 0.8: 引数の順を T max_prime depth log2_max_num に変更し、
 *                  d の名称を depth に変更 (他のプログラムとの都合)。
 *
 * last updated : 2026年12月18日 (JST)
 *
 * Copyright (C) 2026  松元隆二 (MATSUMOTO Ryuji) <matsumoto.ryuji959(AT)mail.kyutech.jp>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

/*
 * [ClaudeCode加筆] 処理概要
 *   1. max_prime 以下の 4n+1 型素数をエラトステネスの篩で作る。
 *   2. 素数 p1 < p2 < ... < pk (k <= depth) と指数 e_i >= 1 で
 *        num = p1^e1 * ... * pk^ek,  1 < num < max_num (= 2^L)
 *      を深さ優先探索ですべて列挙する。(e_i = 0 の場合は k の小さい
 *      組み合わせとして列挙されるため、重複なく depth 以下をすべて調べる)
 *   3. 各 num と 2*num について
 *        x = isqrt(n), u2 = n - x^2
 *      を求め、u2 < U_LIMIT^2 かつ u2 が平方数 u^2 (u >= 1, x > u) なら
 *      結果として出力する。
 *   4. num < 2^127 (2*num < 2^128) の間は __uint128_t で計算する (dfs_u128)。
 *      乗算で 2^127 以上になる場合のみ 256bit 経路 (dfs_u256) に切り替える
 *      (-DUSE_GMP 時は GMP 経路 dfs_mpz)。
 *      オーバーフローと max_num の判定は、素数ごとに事前計算した商
 *      floor((2^127-1)/p), floor((max_num-1)/p) との比較で厳密に行う。
 *   5. [ClaudeCode加筆] sqrt(num) の近似値 s を sqrt(p) の積として持ち回り、
 *      u2 < U_LIMIT^2 になり得ない num を安価に捨てる。
 *        s <  2^PURE_FILTER_LOG2S : double 演算だけで判定 (filter_pass)
 *        s >= 2^PURE_FILTER_LOG2S : x0 = floor(s) と余り r = n - x0^2 を整数で
 *                                   1 回だけ計算して判定 (resid_pass)
 *      通過したものだけ厳密に isqrt して判定する。
 *   6. [ClaudeCode加筆] 探索木の上位の段を作業単位に分けて、T 個のスレッドに
 *      動的に配る (詳細は「並列化」の説明を参照)。
 *   7. [ClaudeCode加筆] SIGINT/SIGTERM で中断すると、進捗と一番遅いスレッドが
 *      処理中の素数の組み合わせ (再スタート位置) を表示して終了する。
 *      SIGUSR2 では進捗と再スタート位置を表示して計算を続ける。
 *      -DENABLE_RESTART 版 (comb4n1_re) では -r でその位置から再開できる
 *      (詳細は「中断と再スタート」の説明を参照)。
 *
 *   出力フォーマット: "x:素因数,...,素因数."    (u == 1 の場合)
 *                     "x/u:素因数,...,素因数."  (u != 1 の場合)
 *   素因数は昇順、重複込み。2*num の場合は先頭に 2 が付く。
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <math.h>
#include <time.h>
#include <pthread.h>     /* [ClaudeCode加筆] */
#include <stdatomic.h>   /* [ClaudeCode加筆] */
#include <signal.h>      /* [ClaudeCode加筆] 依頼5 */
#include <fcntl.h>       /* [ClaudeCode加筆] 依頼5 */
#include <unistd.h>      /* [ClaudeCode加筆] 依頼5 */
#include <sys/stat.h>    /* [ClaudeCode加筆] 依頼5 */
#include <semaphore.h>   /* [ClaudeCode加筆] シグナルで親スレッドを起こすため */
#ifdef USE_GMP
#include <gmp.h>   /* [ClaudeCode加筆] -DUSE_GMP 時のみ使用 */
#endif

/* [ClaudeCode加筆] __uint128_t の存在チェック (GCC/Clang は 128bit 整数が
 * 使える場合に __SIZEOF_INT128__ を定義する)。 */
#ifndef __SIZEOF_INT128__
#error "__uint128_t is not supported by this compiler/target."
#endif
typedef __uint128_t u128;   /* [ClaudeCode加筆] */

/* [ClaudeCode加筆] unsigned long が 64bit であることを前提とする
 * (2^36 程度の値を unsigned long で扱うため)。Ubuntu (LP64) では成立。 */
_Static_assert(sizeof(unsigned long) >= 8, "unsigned long must be 64-bit");

/* [ClaudeCode加筆] 再スタート版 (-DENABLE_RESTART) はバイナリ名 comb4n1_re */
#ifdef ENABLE_RESTART
#define PROG_NAME   "comb4n1_re" /* [ClaudeCode加筆] */
#else
#define PROG_NAME   "comb4n1"    /* [ClaudeCode加筆] */
#endif
#define PROG_NAME_RE "comb4n1_re" /* [ClaudeCode加筆] 再開の例に表示する再スタート版の名前 */
#define PROG_VER    "0.8"        /* [ClaudeCode加筆] */
#define LOG_FILE    "out000.txt" /* [ClaudeCode加筆] ログの出力先 (2026-12-11) */

/* [ClaudeCode加筆] パラメータ上限 */
#define D_MAX         5
#define MAX_PRIME_LIM 65536UL   /* max_prime の上限 2^16 */
/* [ClaudeCode加筆] max_num の log2 の上限。仕様は 133 (2026-12-10 に 67 から変更)。
 * 多倍長経路の動作確認用に -DLOG2_MAX=255 などで拡張できる (最大 255)。 */
#ifndef LOG2_MAX
#define LOG2_MAX      133
#endif
_Static_assert(LOG2_MAX >= 1 && LOG2_MAX <= 255, "LOG2_MAX must be 1..255");

/* [ClaudeCode加筆] sqrt(num) の近似値の求め方 (0, 1, 2)。詳細は T_STEP の定義を参照 */
#ifndef ISQRT_METHOD
#define ISQRT_METHOD 2
#endif

/* [ClaudeCode加筆] フィルタの安全係数 FILTER_K (2E に安全率を掛けたもの。
 * E は sqrt(num) の近似値の相対誤差の上限) と、フィルタを使う L の上限 */
#if ISQRT_METHOD == 0
#define FILTER_K (1.0 / 281474976710656.0)      /* 2^-48 (2E = 2^-51) */
#elif ISQRT_METHOD == 1
#define FILTER_K (1.0 / 68719476736.0)          /* 2^-36 (2E = 2^-41) */
#else
#define FILTER_K (1.0 / 4398046511104.0)        /* 2^-42 (2E = 2^-45) */
#endif
/* [ClaudeCode加筆] s < 2^PURE_FILTER_LOG2S なら double だけのフィルタ、
 * それ以上なら余り r を使うフィルタを使う */
#ifndef PURE_FILTER_LOG2S
#define PURE_FILTER_LOG2S 40
#endif

/* [ClaudeCode加筆] u の上限 (u < U_LIMIT, すなわち u2 < U_LIMIT^2 = 512^2)。
 * コンパイル時に -DU_LIMIT=... で変更可能。 */
#ifndef U_LIMIT
#define U_LIMIT 512UL
#endif
#define U2_LIMIT ((unsigned long)U_LIMIT * (unsigned long)U_LIMIT)

/* [ClaudeCode加筆] スレッド数の上限と分割の深さ (0 = 自動: depth <= 3 なら 1, depth >= 4 なら 2) */
#define THREAD_MAX 999   /* [ClaudeCode加筆] outNNN.dat のファイル名が 3 桁のため 999 まで */
#ifndef SPLIT_DEPTH
#define SPLIT_DEPTH 0
#endif

/* ---------------------------------------------------------------------- */
/* [ClaudeCode加筆] グローバル状態 (シングルスレッド版)                   */
/* ---------------------------------------------------------------------- */
static unsigned int *g_primes  = NULL;  /* 4n+1 型素数 (昇順) */
static int           g_nprimes = 0;
static int           g_d       = 0;     /* 最大の素数の種類数 */
/* [ClaudeCode加筆] 以下の __thread 変数はスレッドごとに別々に持つ (依頼4) */
static __thread unsigned int g_fac_p[D_MAX];   /* 深さごとの素数 */
static __thread unsigned int g_fac_e[D_MAX];   /* 深さごとの指数 */
#ifdef NO_FILTER
static const int     g_use_filter = 0;  /* 事前判定を使うか [ClaudeCode加筆] */
#else
static const int     g_use_filter = 1;  /* 事前判定を使うか [ClaudeCode加筆] */
#endif

/* [ClaudeCode加筆] 中断要求 (依頼5)。シグナルハンドラがシグナル番号を書き、
 * 探索ループが各素数の処理の前に確認する (通常版・再スタート版共通。
 * 確認は relaxed の読み込み 1 回で、速度への影響は測定誤差以下)。 */
static _Atomic int g_stop = 0;
#define STOP_REQUESTED() (atomic_load_explicit(&g_stop, memory_order_relaxed) != 0)
/* [ClaudeCode加筆] SIGUSR2 を受けたら 1 (親スレッドが進捗を表示して 0 に戻す) */
static _Atomic int g_usr2 = 0;
/* [ClaudeCode加筆] 親スレッドを起こすセマフォ (シグナル受信時と子スレッド終了時に post) */
static sem_t g_wake;

#ifdef USE_GMP
static mpz_t g_max_num;                  /* num < g_max_num (= 2^L) */
static __thread mpz_t g_prod[D_MAX + 1]; /* 深さごとの積 (g_prod[0] = 1) */
static __thread mpz_t g_n2, g_x, g_r;    /* 作業用 */
#endif

/* ---------------------------------------------------------------------- */
/* [ClaudeCode加筆] 簡易多倍長整数 (256bit 固定長, 64bit limb x 4, 下位から) */
/*   依頼したい内容3。GMP の代わりに 128bit を超える num に使う。          */
/* ---------------------------------------------------------------------- */
typedef struct { uint64_t w[4]; } u256;

/* [ClaudeCode加筆] u128 → u256 */
static inline u256 u256_from_u128(u128 v)
{
    u256 r = {{(uint64_t)v, (uint64_t)(v >> 64), 0, 0}};
    return r;
}

/* [ClaudeCode加筆] 上位/下位 128bit の取り出し */
static inline u128 u256_lo(const u256 *a) { return ((u128)a->w[1] << 64) | a->w[0]; }
static inline u128 u256_hi(const u256 *a) { return ((u128)a->w[3] << 64) | a->w[2]; }
static inline u256 u256_make(u128 hi, u128 lo)
{
    u256 r = {{(uint64_t)lo, (uint64_t)(lo >> 64), (uint64_t)hi, (uint64_t)(hi >> 64)}};
    return r;
}

/* [ClaudeCode加筆] 比較 (a < b: -1, a == b: 0, a > b: 1)
 *   128bit 単位で比較する (limb ごとのループより分岐が少ない) */
static inline int u256_cmp(const u256 *a, const u256 *b)
{
    u128 ah = u256_hi(a), bh = u256_hi(b);
    if (ah != bh) return ah < bh ? -1 : 1;
    u128 al = u256_lo(a), bl = u256_lo(b);
    return (al > bl) - (al < bl);
}

/* [ClaudeCode加筆] 64bit 数との乗算 (結果が 2^256 未満であること) */
static inline u256 u256_mul_u64(const u256 *a, uint64_t m)
{
    u256 r;
    u128 c = 0;
    for (int k = 0; k < 4; k++) {
        c += (u128)a->w[k] * m;
        r.w[k] = (uint64_t)c;
        c >>= 64;
    }
    return r;
}

/* [ClaudeCode加筆] 64bit 数による割り算 (商を返す) */
static inline u256 u256_div_u64(const u256 *a, uint64_t m)
{
    u256 q;
    u128 rem = 0;
    for (int k = 3; k >= 0; k--) {
        u128 cur = (rem << 64) | a->w[k];
        q.w[k] = (uint64_t)(cur / m);
        rem = cur % m;
    }
    return q;
}

/* [ClaudeCode加筆] 減算 a - b (a >= b であること)
 *   128bit 単位で計算する (コンパイラが sub/sbb の列を生成する) */
static inline u256 u256_sub(const u256 *a, const u256 *b)
{
    u128 al = u256_lo(a), bl = u256_lo(b);
    u128 lo = al - bl;
    u128 hi = u256_hi(a) - u256_hi(b) - (al < bl);
    return u256_make(hi, lo);
}

/* [ClaudeCode加筆] 1bit 左シフト (2 倍) */
static inline u256 u256_shl1(const u256 *a)
{
    u256 r;
    r.w[3] = (a->w[3] << 1) | (a->w[2] >> 63);
    r.w[2] = (a->w[2] << 1) | (a->w[1] >> 63);
    r.w[1] = (a->w[1] << 1) | (a->w[0] >> 63);
    r.w[0] =  a->w[0] << 1;
    return r;
}

/* [ClaudeCode加筆] uint128 経路用の商テーブル (素数ごと) */
static u128 *g_qmax = NULL;              /* floor((max_num-1)/p) (2^128 以上は飽和) */
static u128 *g_q127 = NULL;              /* floor((2^127-1)/p) */
static u256 *g_qmax256 = NULL;           /* floor((max_num-1)/p) (256bit) [ClaudeCode加筆] */
static double *g_sqrtp = NULL;           /* sqrt(p)  [ClaudeCode加筆] */
static double *g_log2p = NULL;           /* log2(p)  [ClaudeCode加筆] */

static __thread FILE *g_out = NULL;      /* 結果出力先 (子スレッド i は outNNN.dat) [ClaudeCode加筆] */

/* [ClaudeCode加筆] 統計 */
/* [ClaudeCode加筆] 統計 (スレッドごと) */
static __thread unsigned long long g_cnt_num[D_MAX + 1];  /* k 種類の素数からなる num の数 */
static __thread unsigned long long g_cnt_hit1 = 0;        /* num = x^2+u^2 の個数 */
static __thread unsigned long long g_cnt_hit2 = 0;        /* 2num = x^2+u^2 の個数 */
static __thread unsigned long long g_cnt_big   = 0;       /* 多倍長 (u256/GMP) 経路で検査した num の数 */
static __thread unsigned long long g_cnt_exact = 0;       /* フィルタ通過後に厳密判定した回数 */

static struct timespec g_t_start;

/* ---------------------------------------------------------------------- */
/* [ClaudeCode加筆] 言語判定: LC_ALL > LC_MESSAGES > LANG の順で見て       */
/* "ja" で始まれば日本語                                                   */
/* ---------------------------------------------------------------------- */
static int is_japanese(void)
{
    const char *envs[] = { "LC_ALL", "LC_MESSAGES", "LANG" };
    for (size_t i = 0; i < sizeof(envs) / sizeof(envs[0]); i++) {
        const char *v = getenv(envs[i]);
        if (v != NULL && v[0] != '\0')
            return strncmp(v, "ja", 2) == 0;
    }
    return 0;
}

/* [ClaudeCode加筆] ヘルプ表示 */
static void print_help(FILE *fp)
{
    if (is_japanese()) {
        fprintf(fp,
"使い方: %s T max_prime depth log2_max_num\n"
"        %s -h\n"
"\n"
"  max_prime 以下の 4n+1 型素数 p1<p2<...<pk (k<=depth) と指数 e_i>=1 から\n"
"    num = p1^e1 * ... * pk^ek  (1 < num < 2^log2_max_num)\n"
"  を作り、num および 2*num が\n"
"    x = isqrt(n),  n - x^2 = u^2,  x > u,  1 <= u < %lu\n"
"  となるとき x, u と素因数を出力します。\n"
"\n"
"引数:\n"
"  T             計算を行う子スレッドの数 1..%d (T=1の場合は親スレッドと含めて合計2スレッド)\n"
"  max_prime     素数の上限 5..%lu\n"
"  depth         素数の種類数 1..%d (depth 以下をすべて調べる)\n"
"  log2_max_num  max_num の log2 1..%d (num <= 2^log2_max_num - 1)\n"
"  -r 位置       中断した位置から再スタート (例: -r 5^1,13^2。4 つの引数の後に指定)\n"
"                comb4n1_re (-DENABLE_RESTART 版) でのみ有効\n"
"  -h            このヘルプを表示\n"
"\n"
"出力:\n"
"  ログ (行頭 '#', 英語) は out000.txt、子スレッド i の計算結果は outNNN.dat\n"
"  (T = 1 なら out001.dat、T = 2 なら out001.dat, out002.dat, ...)\n"
"  comb4n1 は out000.txt が既にあればエラーで停止、comb4n1_re は out000.txt に追記\n"
"  計算結果: \"x:素因数,...\" (u=1) / \"x/u:素因数,...\" (u>1)\n"
"\n"
"シグナル:\n"
"  kill -USR2 PID      進捗と再スタート位置を表示 (計算は続ける)\n"
"  kill PID / Ctrl-C   中断。進捗と再スタート位置、再開のコマンド例を表示して終了\n"
"                      (再開は comb4n1_re ... -r 位置。終了コード 128+シグナル番号)\n",
            PROG_NAME, PROG_NAME, (unsigned long)U_LIMIT, THREAD_MAX,
            MAX_PRIME_LIM, D_MAX, LOG2_MAX);
    } else {
        fprintf(fp,
"Usage: %s T max_prime depth log2_max_num\n"
"       %s -h\n"
"\n"
"  Builds every num = p1^e1 * ... * pk^ek (1 < num < 2^log2_max_num)\n"
"  from primes p1<p2<...<pk (k<=depth) of the form 4n+1 up to max_prime,\n"
"  exponents e_i>=1, and reports num and 2*num satisfying\n"
"    x = isqrt(n),  n - x^2 = u^2,  x > u,  1 <= u < %lu.\n"
"\n"
"Arguments:\n"
"  T             number of worker threads that compute 1..%d (T=1 means 2 threads in total, including the parent)\n"
"  max_prime     upper bound of primes 5..%lu\n"
"  depth         number of distinct primes 1..%d (all k <= depth are searched)\n"
"  log2_max_num  log2 of max_num 1..%d (num <= 2^log2_max_num - 1)\n"
"  -r POINT      restart from an interrupted point (e.g. -r 5^1,13^2, after the 4 args)\n"
"                only in comb4n1_re (built with -DENABLE_RESTART)\n"
"  -h            show this help\n"
"\n"
"Output:\n"
"  log (lines start with '#') to out000.txt, results of child thread i to outNNN.dat\n"
"  (out001.dat for T = 1; out001.dat, out002.dat, ... for T >= 2)\n"
"  comb4n1 stops with an error if out000.txt exists; comb4n1_re appends to it\n"
"  results: \"x:factors,...\" (u=1) / \"x/u:factors,...\" (u>1)\n"
"\n"
"Signals:\n"
"  kill -USR2 PID      show progress and the restart point (keeps running)\n"
"  kill PID / Ctrl-C   stop; show progress, the restart point and a restart command\n"
"                      (restart with comb4n1_re ... -r POINT; exit code 128+signal)\n",
            PROG_NAME, PROG_NAME, (unsigned long)U_LIMIT, THREAD_MAX,
            MAX_PRIME_LIM, D_MAX, LOG2_MAX);
    }
}

/* [ClaudeCode加筆] 引数エラーを表示して終了 */
static void arg_error(const char *msg_ja, const char *msg_en, const char *arg)
{
    if (is_japanese()) {
        fprintf(stderr, "%s: エラー: %s", PROG_NAME, msg_ja);
        if (arg) fprintf(stderr, " (\"%s\")", arg);
        fprintf(stderr, "\n詳しくは '%s -h' を参照してください。\n", PROG_NAME);
    } else {
        fprintf(stderr, "%s: error: %s", PROG_NAME, msg_en);
        if (arg) fprintf(stderr, " (\"%s\")", arg);
        fprintf(stderr, "\nTry '%s -h' for more information.\n", PROG_NAME);
    }
    exit(EXIT_FAILURE);
}

/* [ClaudeCode加筆] 10進整数の厳密な解析 (範囲外・余計な文字はエラー) */
static long parse_long(const char *s, long lo, long hi,
                       const char *name_ja, const char *name_en)
{
    char buf_ja[256], buf_en[256];
    char *end;
    long v;

    errno = 0;
    v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0') {
        snprintf(buf_ja, sizeof(buf_ja), "%s は整数で指定してください", name_ja);
        snprintf(buf_en, sizeof(buf_en), "%s must be an integer", name_en);
        arg_error(buf_ja, buf_en, s);
    }
    if (v < lo || v > hi) {
        snprintf(buf_ja, sizeof(buf_ja), "%s は %ld 以上 %ld 以下で指定してください",
                 name_ja, lo, hi);
        snprintf(buf_en, sizeof(buf_en), "%s must be between %ld and %ld",
                 name_en, lo, hi);
        arg_error(buf_ja, buf_en, s);
    }
    return v;
}

/* [ClaudeCode加筆] 経過時間 (秒) */
static double elapsed(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)(t.tv_sec - g_t_start.tv_sec)
         + (double)(t.tv_nsec - g_t_start.tv_nsec) * 1e-9;
}

/* ---------------------------------------------------------------------- */
/* [ClaudeCode加筆] 4n+1 型素数の生成 (エラトステネスの篩)               */
/* ---------------------------------------------------------------------- */
static void make_primes(unsigned long max_prime)
{
    unsigned char *sieve = calloc(max_prime + 1, 1);   /* 1 = 合成数 */
    if (sieve == NULL) { perror("calloc"); exit(EXIT_FAILURE); }

    for (unsigned long i = 2; i * i <= max_prime; i++)
        if (!sieve[i])
            for (unsigned long j = i * i; j <= max_prime; j += i)
                sieve[j] = 1;

    g_nprimes = 0;
    for (unsigned long i = 5; i <= max_prime; i += 4)
        if (!sieve[i]) g_nprimes++;

    g_primes = malloc(sizeof(unsigned int) * (size_t)(g_nprimes > 0 ? g_nprimes : 1));
    if (g_primes == NULL) { perror("malloc"); exit(EXIT_FAILURE); }

    int k = 0;
    for (unsigned long i = 5; i <= max_prime; i += 4)
        if (!sieve[i]) g_primes[k++] = (unsigned int)i;

    free(sieve);
}

/* ---------------------------------------------------------------------- */
/* [ClaudeCode加筆] 64bit 整数の平方数判定                                */
/*   r < 2^36 程度を想定。mod 64 の平方剰余で大半を早期に除外し、         */
/*   double の sqrt で求めた値を ±1 補正して厳密に判定する。              */
/* ---------------------------------------------------------------------- */
/* 平方数 mod 64 の剰余は {0,1,4,9,16,17,25,33,36,41,49,57} */
#define SQ_MOD64_MASK 0x0202021202030213ULL

static int is_square_u64(uint64_t r, uint64_t *root)
{
    if (!((SQ_MOD64_MASK >> (r & 63)) & 1))
        return 0;
    uint64_t s = (uint64_t)sqrt((double)r);
    while (s * s > r) s--;
    while ((s + 1) * (s + 1) <= r) s++;
    if (s * s != r) return 0;
    *root = s;
    return 1;
}

/* [ClaudeCode加筆] 素因数リスト部分 "素因数,...,素因数.\n" の出力
 *   with2 != 0 なら 2*num の結果として先頭に素因数 2 を付ける */
static void print_factors(int depth, int with2)
{
    int first = 1;
    if (with2) {
        fputc('2', g_out);
        first = 0;
    }
    for (int j = 0; j < depth; j++) {
        for (unsigned int e = 0; e < g_fac_e[j]; e++) {
            if (!first) fputc(',', g_out);
            fprintf(g_out, "%u", g_fac_p[j]);
            first = 0;
        }
    }
    fputs(".\n", g_out);
}

/* [ClaudeCode加筆] 結果 1 行の出力 (x が 64bit に収まる場合: uint128 経路) */
static void print_result_u64(uint64_t x, uint64_t u, int depth, int with2)
{
    if (u != 1)
        fprintf(g_out, "%llu/%llu:", (unsigned long long)x, (unsigned long long)u);
    else
        fprintf(g_out, "%llu:", (unsigned long long)x);
    print_factors(depth, with2);
}

/* [ClaudeCode加筆] uint64 → double (分岐なし)
 *   x86-64 (AVX-512 なし) では (double)(uint64_t) が最上位ビットによる
 *   分岐を含む。下位 limb のようにランダムな値では分岐予測が半分外れて
 *   遅いので、符号付き変換 2 回に分ける (v >> 11 < 2^53 なので誤差なし)。 */
static inline double u64_to_double(uint64_t v)
{
    return (double)(int64_t)(v >> 11) * 2048.0 + (double)(int64_t)(v & 2047);
}

/* [ClaudeCode加筆] u128 → double */
static inline double u128_to_double(u128 n)
{
    return u64_to_double((uint64_t)(n >> 64)) * 18446744073709551616.0
         + u64_to_double((uint64_t)n);
}

/* [ClaudeCode加筆] sqrt(num) の近似値の求め方 (ISQRT_METHOD)
 *   t は深さ優先探索で積と一緒に持ち回る値。
 *   0: 毎回 sqrt((double)num)                       (t は未使用)
 *   1: t = log2(num) = Σ e_i*log2(p_i)、s = exp2(t/2)  (依頼の log_sum 方式)
 *   2: t = sqrt(num) = Π sqrt(p_i)^e_i、s = t         (乗算 1 回で済む) */
#if ISQRT_METHOD == 0
#define T_INIT          0.0
#define T_STEP(t, i)    (0.0)
#define T_SQRT(t, num)  sqrt(u128_to_double(num))
#define T_SQRT256(t, np) sqrt(u256_to_double(np))
#elif ISQRT_METHOD == 1
#define T_INIT          0.0
#define T_STEP(t, i)    ((t) + g_log2p[i])
#define T_SQRT(t, num)  exp2(0.5 * (t))
#define T_SQRT256(t, np) exp2(0.5 * (t))
#elif ISQRT_METHOD == 2
#define T_INIT          1.0
#define T_STEP(t, i)    ((t) * g_sqrtp[i])
#define T_SQRT(t, num)  (t)
#define T_SQRT256(t, np) (t)
#else
#error "ISQRT_METHOD must be 0, 1 or 2"
#endif

/* ---------------------------------------------------------------------- */
/* [ClaudeCode加筆] double による高速な事前判定 (フィルタ)                */
/*                                                                        */
/*   s を sqrt(n) の近似値 (相対誤差 E 以下) とし、x = floor(s), f = s - x */
/*   とすると                                                              */
/*     d  = f * (s + x)           ≈ s^2 - x^2     ≈ n - x^2                */
/*     d1 = (1 - f) * (s + x + 1) ≈ (x+1)^2 - s^2                          */
/*   |s^2 - n| <= 約 2nE なので、slack = n * FILTER_K + 4                  */
/*   (FILTER_K は 2E に安全率を掛けたもの) として                          */
/*     d  < U2_LIMIT + slack  : isqrt(n) = x で u2 < U2_LIMIT の可能性     */
/*     d1 < slack             : s が整数境界の手前に丸められ、本当は       */
/*                              isqrt(n) = x+1 で u2 が小さい可能性        */
/*   のどちらかなら候補として厳密判定 (check_exact_u128) に回す。           */
/*   どちらでもなければ u2 >= U2_LIMIT が確定するので捨てる。               */
/*                                                                        */
/*   u2 = n - isqrt(n)^2 は 0..2*isqrt(n) にほぼ一様に分布するので、       */
/*   n が大きいほど大半を u128 演算なしで捨てられる。                      */
/*   slack は n に比例するので、n が大きいと効かなくなる。                 */
/*   そのため s < 2^PURE_FILTER_LOG2S のときだけ使い、それ以上は           */
/*   resid_pass を使う。                                                   */
/* ---------------------------------------------------------------------- */
static inline int filter_pass(double s, double slack)
{
    double x  = (double)(int64_t)s;      /* floor (s >= 0) */
    double f  = s - x;                   /* 誤差なし (Sterbenz) */
    double sx = s + x;
    if (f * sx < (double)U2_LIMIT + slack)
        return 1;
    return (1.0 - f) * (sx + 1.0) < slack;
}

/* ---------------------------------------------------------------------- */
/* [ClaudeCode加筆] 余り r を使う事前判定 (大きい n 用)                    */
/*                                                                        */
/*   x0 を sqrt(n) より必ず小さい整数とし (s は相対誤差 FILTER_K/2 未満なの */
/*   で x0 = floor(s (1 - FILTER_K)) - 1 とする)、r = n - x0^2 (>= 0) を    */
/*   整数演算で厳密に求めておく (呼び出し側)。D = sqrt(n) - x0 (> 0) とすると*/
/*     r = D (2 x0 + D)   より   delta = r / (2 x0) = D + D^2 / (2 x0)     */
/*   なので delta は sqrt(n) - x0 の良い近似で、誤差は                      */
/*     偏り D^2/(2x0) (>= 0) + double の丸め (|delta| * 2^-51 程度)         */
/*   だけ。D は s * FILTER_K 程度なので、n = 2^134 でも delta の誤差は     */
/*   2^-20 程度に収まる。                                                  */
/*   x0 を小さめに取るのは delta >= 0 にして floor を分岐予測の外れない    */
/*   切り捨てで済ませるため (符号がランダムだと分岐予測が半分外れて遅い)。 */
/*   k = floor(delta), f = delta - k とすると isqrt(n) は x0+k (付近) で    */
/*     u2 = n - (x0+k)^2 ≈ 2(x0+k) f                                      */
/*   誤差を上から押さえた slack を使い、                                    */
/*     2X f < U2_LIMIT + slack  または  2X (1 - f) < slack                   */
/*   (2X = 2(x0+k)+2) なら候補として厳密判定に回す。                        */
/*   正しい解を捨てることはない (候補が増えるのは速度に影響するだけ)。       */
/* ---------------------------------------------------------------------- */
static inline int resid_pass(double x0d, double r)
{
    double delta = r / (2.0 * x0d);
    double k = (double)(int64_t)delta;            /* 0 方向への切り捨て */
    if (__builtin_expect(k > delta, 0)) k -= 1.0; /* floor (delta < 0 は通常起きない) */
    double f = delta - k;
    double ad = fabs(delta);
    /* delta の誤差の上限 (偏り D^2/(2x0) の 2 倍 + 丸めの数倍 + 余裕) */
    double err = ad * ad / x0d + ad * 0x1p-48 + 0x1p-60;
    double two_x = 2.0 * (x0d + k) + 2.0;
    double slack = two_x * err * 4.0 + 4.0;
    if (f * two_x < (double)U2_LIMIT + slack)
        return 1;
    return (1.0 - f) * two_x < slack;
}

/* [ClaudeCode加筆] __int128 → double */
static inline double i128_to_double(__int128 v)
{
    return (double)(int64_t)(v >> 64) * 18446744073709551616.0
         + u64_to_double((uint64_t)v);
}

#ifdef USE_GMP
/* ====================================================================== */
/* [ClaudeCode加筆] GMP 経路 (-DUSE_GMP 時のみ。num >= 2^127 の場合)       */
/*   多倍長経路 (u256) の検証用に残している                               */
/* ====================================================================== */

/* [ClaudeCode加筆] 結果 1 行の出力 (x が mpz_t の場合: GMP 経路) */
static void print_result_mpz(const mpz_t x, uint64_t u, int depth, int with2)
{
    mpz_out_str(g_out, 10, x);
    if (u != 1)
        fprintf(g_out, "/%llu", (unsigned long long)u);
    fputc(':', g_out);
    print_factors(depth, with2);
}

/* [ClaudeCode加筆] n = x^2 + u^2 (x = isqrt(n), x > u >= 1, u < U_LIMIT) の判定
 *   成立すれば 1 を返し、x を g_x に、u を *u_out に入れる */
static int check_one_mpz(const mpz_t n, uint64_t *u_out)
{
    mpz_sqrtrem(g_x, g_r, n);              /* g_x = isqrt(n), g_r = n - x^2 */
    if (mpz_sgn(g_r) == 0)                 /* u = 0 は対象外 */
        return 0;
    if (mpz_cmp_ui(g_r, U2_LIMIT) >= 0)    /* u >= U_LIMIT */
        return 0;

    uint64_t u;
    if (!is_square_u64((uint64_t)mpz_get_ui(g_r), &u))
        return 0;
    if (mpz_cmp_ui(g_x, (unsigned long)u) <= 0)   /* x > u が必要 */
        return 0;
    *u_out = u;
    return 1;
}

/* [ClaudeCode加筆] num (= g_prod[depth]) とその 2 倍を検査する (GMP 経路) */
static void check_num_mpz(int depth)
{
    uint64_t u;

    g_cnt_num[depth]++;
    g_cnt_big++;

    if (check_one_mpz(g_prod[depth], &u)) {          /* num = x^2 + u^2 */
        print_result_mpz(g_x, u, depth, 0);
        g_cnt_hit1++;
    }
    mpz_mul_2exp(g_n2, g_prod[depth], 1);            /* 2*num = x^2 + u^2 */
    if (check_one_mpz(g_n2, &u)) {
        print_result_mpz(g_x, u, depth, 1);
        g_cnt_hit2++;
    }
}

static void dfs_mpz(int start, int depth);

/* [ClaudeCode加筆] 素数 g_primes[i] の指数ループ (GMP 経路)
 *   呼び出し時: g_prod[depth+1] = g_prod[depth] * p^e (< max_num),
 *               g_fac_p[depth] = p, g_fac_e[depth] = e が設定済み。 */
static void powloop_mpz(int i, int depth)
{
    mpz_ptr cur = g_prod[depth + 1];
    unsigned int p = g_primes[i];

    do {
        check_num_mpz(depth + 1);
        if (depth + 1 < g_d)
            dfs_mpz(i + 1, depth + 1);
        mpz_mul_ui(cur, cur, p);
        g_fac_e[depth]++;
    } while (mpz_cmp(cur, g_max_num) < 0);
}

/* [ClaudeCode加筆] 深さ優先探索 (GMP 経路)。積は g_prod[depth] (mpz_t) */
static void dfs_mpz(int start, int depth)
{
    mpz_ptr cur = g_prod[depth + 1];

    for (int i = start; i < g_nprimes; i++) {
        unsigned int p = g_primes[i];

        if (STOP_REQUESTED()) return;             /* 中断 (依頼5) */
        mpz_mul_ui(cur, g_prod[depth], p);
        if (mpz_cmp(cur, g_max_num) >= 0)
            break;
        g_fac_p[depth] = p;
        g_fac_e[depth] = 1;
        powloop_mpz(i, depth);
    }
}

/* [ClaudeCode加筆] u128 -> mpz_t の変換 */
static void mpz_set_u128(mpz_t z, u128 v)
{
    mpz_set_ui(z, (unsigned long)(uint64_t)(v >> 64));
    mpz_mul_2exp(z, z, 64);
    mpz_add_ui(z, z, (unsigned long)(uint64_t)v);
}

/* [ClaudeCode加筆] 積 prod (u128) * p^e を GMP 経路に引き継ぐ
 *   g_fac_p[depth] は設定済みであること */
static void handoff_big(u128 prod, int i, int depth, unsigned int e, double t)
{
    (void)t;   /* GMP 経路ではフィルタを使わない */
    mpz_set_u128(g_prod[depth + 1], prod);
    mpz_mul_ui(g_prod[depth + 1], g_prod[depth + 1], g_primes[i]);
    if (mpz_cmp(g_prod[depth + 1], g_max_num) >= 0)
        return;
    g_fac_e[depth] = e;
    powloop_mpz(i, depth);
}

#else /* !USE_GMP */
/* ====================================================================== */
/* [ClaudeCode加筆] 簡易多倍長 (256bit) 経路 (2^127 <= num < 2^255)        */
/*   依頼したい内容3: GMP を使わずに 128bit を超える num を扱う。          */
/*   必要な演算は「小さい素数 p (< 2^16) との乗算」「比較」「減算」        */
/*   「128bit 数の 2 乗」「平方根」だけなので、固定長 4 limb で実装する。   */
/* ====================================================================== */

/* [ClaudeCode加筆] 256bit 整数の 2 乗 (x < 2^128 → x^2 < 2^256) */
static inline u256 u256_sqr_u128(u128 x)
{
    uint64_t a = (uint64_t)x, b = (uint64_t)(x >> 64);
    u128 aa = (u128)a * a, ab = (u128)a * b, bb = (u128)b * b;
    u256 r;
    /* x^2 = bb*2^128 + 2*ab*2^64 + aa */
    u128 t = (aa >> 64) + (u128)(uint64_t)ab + (u128)(uint64_t)ab;  /* < 2^66 */
    r.w[0] = (uint64_t)aa;
    r.w[1] = (uint64_t)t;
    t = (t >> 64) + (ab >> 64) + (ab >> 64) + (u128)(uint64_t)bb;
    r.w[2] = (uint64_t)t;
    t = (t >> 64) + (bb >> 64);
    r.w[3] = (uint64_t)t;
    return r;
}

/* [ClaudeCode加筆] 256bit 整数 → double (丸め誤差は相対 2^-52 程度) */
static inline double u256_to_double(const u256 *a)
{
    const double T64 = 18446744073709551616.0;   /* 2^64 */
    return ((u64_to_double(a->w[3]) * T64 + u64_to_double(a->w[2])) * T64
            + u64_to_double(a->w[1])) * T64 + u64_to_double(a->w[0]);
}

/* [ClaudeCode加筆] double (0 <= v) → u128 (切り捨て, 2^128 以上は飽和)
 *   libgcc の __fixunsdfti より速い。v は仮数 53bit なので、
 *   v - hi*2^64 は誤差なく計算できる。 */
static inline u128 double_to_u128(double v)
{
    const double T64 = 18446744073709551616.0;   /* 2^64 */
    if (v >= T64 * T64) return ~(u128)0;
    if (v < T64) return (u128)(uint64_t)v;
    uint64_t hi = (uint64_t)(v * (1.0 / T64));
    uint64_t lo = (uint64_t)(v - (double)hi * T64);
    return ((u128)hi << 64) | lo;
}

/* [ClaudeCode加筆] 256bit 整数の平方根と余り: x = floor(sqrt(n)), r = n - x^2 (n < 2^256)
 *   1. double の sqrt で初期値 (相対誤差 2^-52 程度) を求める。
 *   2. 残差 r = n - x^2 を 256bit で厳密に計算し、
 *        x <- x + r / (2x)   (割り算は double で近似)
 *      を |r/(2x)| < 1 になるまで繰り返す (Newton 法と同じ)。
 *      256bit の割り算を使わずに済むのがポイント。初期誤差 2^76 程度から
 *      1 回で 2^25 程度、2 回で 1 未満に収束する。
 *   3. 最後の ±1 補正は 2 乗を計算し直さず、残差を差分で更新する。
 *        (x-1)^2 = x^2 - (2x - 1),  (x+1)^2 = x^2 + (2x + 1) */
static void isqrt_rem_u256(const u256 *n, u128 *x_out, u256 *r_out)
{
    double s = sqrt(u256_to_double(n));
    u128 x = double_to_u128(s);
    u256 r;          /* |n - x^2| */
    int neg;         /* n - x^2 < 0 なら 1 */

    for (;;) {
        u256 xx = u256_sqr_u128(x);
        neg = (u256_cmp(&xx, n) > 0);
        r = neg ? u256_sub(&xx, n) : u256_sub(n, &xx);
        double delta = u256_to_double(&r) / (2.0 * (double)x);
        if (delta < 1.0)
            break;
        if (neg) x -= double_to_u128(delta); else x += double_to_u128(delta);
    }

    /* ここでは |n - x^2| < 2x 程度。差分で ±1 補正する。 */
    u256 t;
    if (neg) {                                   /* x^2 > n → x を減らす */
        do {
            t = u256_from_u128(2 * x - 1);       /* x^2 - (x-1)^2 */
            x--;
            if (u256_cmp(&r, &t) <= 0) {         /* (x-1)^2 <= n */
                r = u256_sub(&t, &r);
                neg = 0;
            } else {
                r = u256_sub(&r, &t);
            }
        } while (neg);
    }
    for (;;) {                                   /* (x+1)^2 <= n なら増やす */
        t = u256_from_u128(2 * x + 1);           /* (x+1)^2 - x^2 */
        if (u256_cmp(&r, &t) < 0) break;
        r = u256_sub(&r, &t);
        x++;
    }
    *x_out = x;
    *r_out = r;
}

/* [ClaudeCode加筆] u128 の 10 進出力 */
static void fput_u128(u128 v, FILE *fp)
{
    char buf[48];
    int k = (int)sizeof(buf) - 1;
    buf[k] = '\0';
    do {
        buf[--k] = (char)('0' + (int)(v % 10));
        v /= 10;
    } while (v != 0);
    fputs(buf + k, fp);
}

/* [ClaudeCode加筆] n = x^2 + u^2 の判定 (256bit 経路) */
static int check_one_u256(const u256 *n, u128 *x_out, uint64_t *u_out)
{
    u128 x;
    u256 r;
    isqrt_rem_u256(n, &x, &r);                 /* u2 = r = n - x^2 */
    if (r.w[3] | r.w[2] | r.w[1])              /* u2 >= 2^64 */
        return 0;
    if (r.w[0] == 0 || r.w[0] >= U2_LIMIT)     /* u = 0 / u >= U_LIMIT */
        return 0;

    uint64_t u;
    if (!is_square_u64(r.w[0], &u))
        return 0;
    if (x <= u)                                /* x > u が必要 */
        return 0;
    *x_out = x;
    *u_out = u;
    return 1;
}

/* [ClaudeCode加筆] 余りを使う判定 (256bit 経路, s ≈ sqrt(n)) */
static inline int resid_pass_u256(const u256 *n, double s)
{
    u128 x0 = double_to_u128(s * (1.0 - FILTER_K)) - 1;   /* x0 < sqrt(n) */
    u256 xx = u256_sqr_u128(x0), r;
    double rd;
    if (u256_cmp(&xx, n) > 0) { r = u256_sub(&xx, n); rd = -u256_to_double(&r); }
    else                      { r = u256_sub(n, &xx); rd =  u256_to_double(&r); }
    return resid_pass(u128_to_double(x0), rd);
}

/* [ClaudeCode加筆] num とその 2 倍を検査する (256bit 経路)
 *   s: sqrt(num) の近似値 */
static void check_num_u256(const u256 *num, int depth, double s)
{
    u128 x;
    uint64_t u;

    g_cnt_num[depth]++;
    g_cnt_big++;

    for (int with2 = 0; with2 <= 1; with2++) {
        u256 n = with2 ? u256_shl1(num) : *num;
        if (g_use_filter && !resid_pass_u256(&n, with2 ? s * M_SQRT2 : s))
            continue;
        g_cnt_exact++;
        if (check_one_u256(&n, &x, &u)) {
            fput_u128(x, g_out);
            if (u != 1)
                fprintf(g_out, "/%llu", (unsigned long long)u);
            fputc(':', g_out);
            print_factors(depth, with2);
            if (with2) g_cnt_hit2++; else g_cnt_hit1++;
        }
    }
}

static void dfs_u256(int start, int depth, u256 prod, double t);

/* [ClaudeCode加筆] 素数 g_primes[i] の指数ループ (256bit 経路)
 *   cur = prod * p^e (< max_num)、tc は cur に対応する T 値。
 *   g_fac_p[depth] は設定済み。 */
static void powloop_u256(int i, int depth, u256 cur, unsigned int e, double tc)
{
    (void)tc;
    for (;;) {
        g_fac_e[depth] = e;
        check_num_u256(&cur, depth + 1, T_SQRT256(tc, &cur));
        if (depth + 1 < g_d)
            dfs_u256(i + 1, depth + 1, cur, tc);
        if (u256_cmp(&cur, &g_qmax256[i]) > 0)       /* cur * p >= max_num */
            break;
        cur = u256_mul_u64(&cur, g_primes[i]);
        tc = T_STEP(tc, i);
        e++;
    }
}

/* [ClaudeCode加筆] 深さ優先探索 (256bit 経路)
 *   num < max_num <= 2^LOG2_MAX <= 2^255 なので 2*num も 256bit に収まり、
 *   この経路では max_num の判定 (g_qmax256) だけでよい。 */
static void dfs_u256(int start, int depth, u256 prod, double t)
{
    (void)t;
    for (int i = start; i < g_nprimes; i++) {
        if (u256_cmp(&prod, &g_qmax256[i]) > 0)     /* prod * p >= max_num */
            break;
        if (STOP_REQUESTED()) return;               /* 中断 (依頼5) */
        g_fac_p[depth] = g_primes[i];
        powloop_u256(i, depth, u256_mul_u64(&prod, g_primes[i]), 1, T_STEP(t, i));
    }
}

/* [ClaudeCode加筆] 積 prod (u128) * p^e を 256bit 経路に引き継ぐ
 *   g_fac_p[depth] は設定済みであること */
static void handoff_big(u128 prod, int i, int depth, unsigned int e, double t)
{
    (void)t;
    u256 p256 = u256_from_u128(prod);
    if (u256_cmp(&p256, &g_qmax256[i]) > 0)          /* prod * p >= max_num */
        return;
    powloop_u256(i, depth, u256_mul_u64(&p256, g_primes[i]), e, T_STEP(t, i));
}
#endif /* USE_GMP */

/* ====================================================================== */
/* [ClaudeCode加筆] uint128 経路 (num < 2^127, すなわち 2*num < 2^128)     */
/* ====================================================================== */

/* [ClaudeCode加筆] 128bit 整数の平方根 floor(sqrt(n)) (n < 2^128)
 *   double の sqrt を初期値にする。double の相対誤差は 2^-52 程度なので
 *     n < 2^100 なら初期値の誤差は 1 未満 → ±1 の補正のみ
 *     n >= 2^100 なら Newton 法を 1 回適用してから ±1 補正 */
static inline uint64_t isqrt_u128(u128 n)
{
    double ds = sqrt(u128_to_double(n));
    uint64_t x = (ds >= 18446744073709551615.0) ? UINT64_MAX : (uint64_t)ds;

    if ((uint64_t)(n >> 64) >= ((uint64_t)1 << 36) && x != 0) {   /* n >= 2^100 */
        u128 t = ((u128)x + n / x) >> 1;
        x = (t > UINT64_MAX) ? UINT64_MAX : (uint64_t)t;
    }

    while ((u128)x * x > n) x--;
    while (x != UINT64_MAX && (u128)(x + 1) * (x + 1) <= n) x++;
    return x;
}

/* [ClaudeCode加筆] n = x^2 + u^2 の厳密な判定 (uint128 経路) */
static inline int check_one_u128(u128 n, uint64_t *x_out, uint64_t *u_out)
{
    uint64_t x = isqrt_u128(n);
    u128 r = n - (u128)x * x;               /* u2 = n - x^2 */
    if (r == 0 || r >= U2_LIMIT)            /* u = 0 / u >= U_LIMIT は対象外 */
        return 0;

    uint64_t u;
    if (!is_square_u64((uint64_t)r, &u))
        return 0;
    if (x <= u)                             /* x > u が必要 */
        return 0;
    *x_out = x;
    *u_out = u;
    return 1;
}

/* [ClaudeCode加筆] 厳密判定して、成立すれば出力する */
static inline void check_exact_u128(u128 n, int depth, int with2)
{
    uint64_t x, u;
    g_cnt_exact++;
    if (check_one_u128(n, &x, &u)) {
        print_result_u64(x, u, depth, with2);
        if (with2) g_cnt_hit2++; else g_cnt_hit1++;
    }
}

/* [ClaudeCode加筆] 余りを使う判定 (uint128 経路, n < 2^128, s ≈ sqrt(n)) */
static inline int resid_pass_u128(u128 n, double s)
{
    /* x0 < sqrt(n) となるよう小さめに取る (s < 2^64 なので変換は安全) */
    uint64_t x0 = (uint64_t)(s * (1.0 - FILTER_K)) - 1;
    __int128 r = (__int128)(n - (u128)x0 * x0);   /* 0 <= r < 2^100 */
    return resid_pass((double)x0, i128_to_double(r));
}

/* [ClaudeCode加筆] num とその 2 倍を検査する (uint128 経路, num < 2^127)
 *   s: sqrt(num) の近似値 */
static inline void check_num_u128(u128 num, int depth, double s)
{
    g_cnt_num[depth]++;

    if (!g_use_filter) {
        check_exact_u128(num, depth, 0);
        check_exact_u128(num << 1, depth, 1);
    } else if (s < (double)((uint64_t)1 << PURE_FILTER_LOG2S)) {
        double slack = s * s * FILTER_K + 4.0;
        if (filter_pass(s, slack))
            check_exact_u128(num, depth, 0);
        if (filter_pass(s * M_SQRT2, 2.0 * slack))   /* sqrt(2num) = sqrt(2)*sqrt(num) */
            check_exact_u128(num << 1, depth, 1);
    } else {
        if (resid_pass_u128(num, s))
            check_exact_u128(num, depth, 0);
        if (resid_pass_u128(num << 1, s * M_SQRT2))
            check_exact_u128(num << 1, depth, 1);
    }
}

/* ---------------------------------------------------------------------- */
/* [ClaudeCode加筆] 深さ優先探索 (uint128 経路)                           */
/*   prod : これまでの積 (< 2^127)                                        */
/*   t    : prod に対応する sqrt 近似用の値 (ISQRT_METHOD 参照)。          */
/*          多倍長経路に引き継ぐときも一緒に渡す                          */
/*   depth: これまでに使った素数の種類数                                  */
/*   start: 次に使う素数のインデックスの下限 (素数は昇順に選ぶ)            */
/*                                                                        */
/*   オーバーフロー検出と max_num 判定は、事前計算した商のテーブル         */
/*     g_qmax[i] = floor((max_num - 1) / p_i)   (2^128 以上は飽和)         */
/*     g_q127[i] = floor((2^127 - 1) / p_i)                                */
/*   との比較 1 回ずつで行う (依頼したい内容2)。                           */
/*   prod * p が 2^127 以上になる場合は多倍長経路 (handoff_big) に切り替える。*/
/* ---------------------------------------------------------------------- */
static void dfs_u128(int start, int depth, u128 prod, double t)
{
    (void)t;
    for (int i = start; i < g_nprimes; i++) {
        /* g_qmax[i] は i について単調減少なので、以降の素数も max_num を超える */
        if (prod > g_qmax[i])
            break;
        if (STOP_REQUESTED()) return;       /* 中断 (依頼5) */

        unsigned int p = g_primes[i];
        g_fac_p[depth] = p;

        if (prod > g_q127[i]) {             /* prod * p >= 2^127 → 多倍長へ */
            handoff_big(prod, i, depth, 1, t);
            continue;
        }

        u128 cur = prod * p;
        double tc = T_STEP(t, i);
        unsigned int e = 1;
        for (;;) {
            g_fac_e[depth] = e;
            check_num_u128(cur, depth + 1, T_SQRT(tc, cur));
            if (depth + 1 < g_d)
                dfs_u128(i + 1, depth + 1, cur, tc);

            if (cur > g_qmax[i])            /* cur * p >= max_num */
                break;
            if (cur > g_q127[i]) {          /* cur * p >= 2^127 → 多倍長へ */
                handoff_big(cur, i, depth, e + 1, tc);
                break;
            }
            cur *= p;
            tc = T_STEP(tc, i);
            e++;
        }
    }
}

/* ====================================================================== */
/* [ClaudeCode加筆] 並列化 (依頼したい内容4)                              */
/*                                                                        */
/*   探索木の上位 s 段 (分割の深さ) のノードを、深さ優先の順に 1 つずつ    */
/*   「作業単位」として各スレッドに配る (mutex で守った生成器から取る)。   */
/*     深さ s のノード : その num の判定 + その下の部分木すべて            */
/*     深さ s 未満     : その num の判定のみ (子は別の作業単位になる)       */
/*   s は depth <= 3 なら 1、depth >= 4 なら 2 (-DSPLIT_DEPTH=n で変更可)。  */
/*   小さい素数から始まる大きな作業単位が先に配られるので、終盤には小さな  */
/*   作業単位だけが残り、負荷が偏りにくい。                                 */
/*   作業単位には通し番号 (seq) を付けてあり、再スタート位置の計算に使う。 */
/*   T = 1 でも子スレッドを 1 つ作り (結果は out001.dat)、親スレッドは     */
/*   シグナルを待つ。                                                       */
/* ====================================================================== */

/* [ClaudeCode加筆] 作業単位 */
typedef struct {
    int      k;                  /* ノードの深さ (= 使っている素数の種類数) */
    int      idx[D_MAX];         /* 各深さの素数のインデックス */
    unsigned exp[D_MAX];         /* 各深さの指数 */
    u256     prod;               /* 積 (= この作業単位の num) */
    double   t;                  /* prod に対応する T 値 (ISQRT_METHOD 参照) */
    unsigned long long seq;      /* 通し番号 (0 から) */
} work_unit;

/* [ClaudeCode加筆] 作業単位の生成器 (上位 s 段の深さ優先探索を 1 ステップずつ進める) */
typedef struct {
    pthread_mutex_t mu;
    int      s;                  /* 分割の深さ */
    int      k;                  /* 現在のノードの深さ (0 = 開始前) */
    int      done;
    int      idx[D_MAX];
    unsigned exp[D_MAX];
    u256     prod[D_MAX + 1];    /* prod[k] = 深さ k のノードの積 (prod[0] = 1) */
    double   t[D_MAX + 1];
    unsigned long long seq;      /* 次に払い出す通し番号 */
    int      pending;            /* 1: 現在のノードをまだ払い出していない (再スタート時) */
} work_gen;

static work_gen g_gen;           /* [ClaudeCode加筆] */

/* [ClaudeCode加筆] 生成器の初期化 */
static void gen_init(work_gen *g, int s)
{
    memset(g, 0, sizeof(*g));
    pthread_mutex_init(&g->mu, NULL);
    g->s = s;
    g->prod[0] = u256_from_u128(1);
    g->t[0] = T_INIT;
}

/* [ClaudeCode加筆] 次のノードへ進める (呼び出し側でロックすること)。
 *   dfs_u128 と同じ順序 (素数は昇順、各素数で指数 1,2,... の順、
 *   各ノードの直後にその子) で進む。終わりなら 0 を返す。 */
static int gen_advance(work_gen *g)
{
    if (g->done)
        return 0;
    int k = g->k;

    /* 1. 子へ降りる (深さ s 未満のノードのみ) */
    if (k < g->s && k < g_d) {
        int i = (k == 0) ? 0 : g->idx[k - 1] + 1;
        if (i < g_nprimes && u256_cmp(&g->prod[k], &g_qmax256[i]) <= 0) {
            g->idx[k] = i;
            g->exp[k] = 1;
            g->prod[k + 1] = u256_mul_u64(&g->prod[k], g_primes[i]);
            g->t[k + 1] = T_STEP(g->t[k], i);
            g->k = k + 1;
            return 1;
        }
    }
    /* 2. 同じ深さで指数を増やす → 次の素数へ → だめなら 1 段戻る */
    while (k > 0) {
        int i = g->idx[k - 1];
        if (u256_cmp(&g->prod[k], &g_qmax256[i]) <= 0) {          /* 指数 +1 */
            g->prod[k] = u256_mul_u64(&g->prod[k], g_primes[i]);
            g->t[k] = T_STEP(g->t[k], i);
            g->exp[k - 1]++;
            g->k = k;
            return 1;
        }
        i++;
        if (i < g_nprimes && u256_cmp(&g->prod[k - 1], &g_qmax256[i]) <= 0) {  /* 次の素数 */
            g->idx[k - 1] = i;
            g->exp[k - 1] = 1;
            g->prod[k] = u256_mul_u64(&g->prod[k - 1], g_primes[i]);
            g->t[k] = T_STEP(g->t[k - 1], i);
            g->k = k;
            return 1;
        }
        k--;
    }
    g->done = 1;
    return 0;
}

/* [ClaudeCode加筆] スレッドごとの情報 (キャッシュラインを分けるため 64 バイト境界に置く) */
typedef struct {
    _Alignas(64) int id;                 /* 1 から */
    pthread_t th;
    FILE     *out;
    char      outname[32];
    /* 親スレッドが進捗表示に読む値 (子スレッドが作業単位ごとに更新) */
    _Atomic unsigned long long a_nums, a_hit1, a_hit2, a_units;
    /* 終了時の集計 */
    unsigned long long cnt_num[D_MAX + 1], cnt_big, cnt_exact, hit1, hit2, units;
    /* 再スタート位置の計算用 (g_gen.mu で保護。依頼5) */
    work_unit cur;           /* 処理中の作業単位 (最後に取り出したもの) */
    int       has_cur;       /* 1: cur が未完了の可能性がある */
} thread_ctx;

/* [ClaudeCode加筆] 次の作業単位を取り出す。なければ 0。
 *   取り出した作業単位をスレッドの「処理中」として
 *   同じロックの中で記録する (再スタート位置の計算に使う)。 */
static int gen_next(work_unit *u, thread_ctx *c)
{
    int ok;
    pthread_mutex_lock(&g_gen.mu);
    if (g_gen.pending) {             /* 再スタート位置 (gen_skip_to で位置合わせ済み) */
        g_gen.pending = 0;
        ok = 1;
    } else {
        ok = gen_advance(&g_gen);
    }
    if (ok) {
        int k = g_gen.k;
        u->k = k;
        for (int j = 0; j < k; j++) {
            u->idx[j] = g_gen.idx[j];
            u->exp[j] = g_gen.exp[j];
        }
        u->prod = g_gen.prod[k];
        u->t    = g_gen.t[k];
        u->seq  = g_gen.seq++;
        c->cur = *u;         /* 前の作業単位は完了済み、これが処理中になる */
    }
    c->has_cur = ok;         /* 払い出す作業単位がなければ処理中のものはない */
    pthread_mutex_unlock(&g_gen.mu);
    return ok;
}

/* [ClaudeCode加筆] 作業単位 1 つを処理する */
static void process_unit(const work_unit *u)
{
    int k = u->k;
    for (int j = 0; j < k; j++) {
        g_fac_p[j] = g_primes[u->idx[j]];
        g_fac_e[j] = u->exp[j];
    }
    int recurse = (k == g_gen.s && k < g_d);
    int start = u->idx[k - 1] + 1;

    if (u->prod.w[3] == 0 && u->prod.w[2] == 0 && (u->prod.w[1] >> 63) == 0) {
        u128 p = u256_lo(&u->prod);                 /* < 2^127: uint128 経路 */
        check_num_u128(p, k, T_SQRT(u->t, p));
        if (recurse)
            dfs_u128(start, k, p, u->t);
    } else {
#ifdef USE_GMP
        mpz_import(g_prod[k], 4, -1, sizeof(uint64_t), 0, 0, u->prod.w);
        check_num_mpz(k);
        if (recurse)
            dfs_mpz(start, k);
#else
        check_num_u256(&u->prod, k, T_SQRT256(u->t, &u->prod));
        if (recurse)
            dfs_u256(start, k, u->prod, u->t);
#endif
    }
}

static thread_ctx     *g_ctx  = NULL;      /* [ClaudeCode加筆] */
static int             g_nthreads = 1;     /* [ClaudeCode加筆] */
static _Atomic int     g_ndone = 0;        /* 終了した子スレッドの数 [ClaudeCode加筆] */

/* ====================================================================== */
/* [ClaudeCode加筆] 中断と再スタート (依頼したい内容5)                     */
/*                                                                        */
/*   作業単位は深さ優先の順に通し番号 (seq) 付きで払い出される。各スレッド */
/*   は払い出された順に作業単位を処理するので、                            */
/*     「処理中の作業単位のうち seq が最小のもの」(= 一番遅いスレッドが    */
/*     処理中のもの) より前の作業単位はすべて完了している                  */
/*   ことが保証される。そこで、この作業単位の素数の組み合わせ (例 5^1,13^2)*/
/*   を再スタート位置として表示し、-r で与えるとそこから再開する。          */
/*   - 中断: SIGINT (Ctrl-C) / SIGTERM で g_stop を立てる。各スレッドは      */
/*     探索ループの中で g_stop を見て処理中の作業単位を途中で打ち切り、     */
/*     出力を書き出して終了する。出力は行単位なので中途半端な行は残らない。*/
/*     親スレッドは全スレッドの終了を待ってから、進捗・再スタート位置・    */
/*     再開のコマンド例を表示して終了する (終了コード 128 + シグナル番号)。 */
/*   - SIGUSR2: 親スレッドが進捗と再スタート位置を表示する (計算は続ける)。 */
/*   - 中断と再スタート位置の表示は通常版 (comb4n1) でも行う。-r による     */
/*     再開は -DENABLE_RESTART 版 (comb4n1_re) だけが受け付ける。作業単位の */
/*     順序は両者で同じなので、comb4n1 で中断した位置から comb4n1_re で     */
/*     再開してよい。                                                       */
/*   - 出力は stdio のバッファに溜め、定期的な書き出しはしない。中断時も   */
/*     親スレッドは全スレッドの終了を待ち、fclose / exit で書き出すので、   */
/*     結果は失われない。中断で止まったスレッドの作業単位は「処理中」の     */
/*     まま残し、それ以外は完了扱いにする。                                 */
/*   - SIGUSR2 の進捗ログにも再スタート位置を出すが、kill -9 などで終了処理 */
/*     ができなかった場合はバッファ内の結果が失われるので、その位置からの  */
/*     再開は保証されない (kill -9 ではなく kill / Ctrl-C で止めること)。   */
/*   - 再開時は出力ファイルに追記する。再開位置より後の作業単位で中断前に   */
/*     完了していたもの・途中まで出力していたものは、もう一度出力される    */
/*     (重複は sort -u で除ける。行の順番は元々意味を持たない)。            */
/* ====================================================================== */

/* [ClaudeCode加筆] シグナルハンドラ (非同期シグナル安全な処理のみ)。
 *   2 回目以降のシグナルも同じく無視する (timeout コマンドなどは同じシグナルを
 *   2 回送ることがあるため、「2 回目で強制終了」にはしない)。
 *   止まらない場合は kill -9 で終了させ、最後の進捗ログの位置から再開する。 */
static void on_stop_signal(int sig)
{
    int saved = errno;
    if (atomic_load(&g_stop) == 0)
        atomic_store(&g_stop, sig);
    sem_post(&g_wake);        /* 親スレッドを起こす (sem_post は非同期シグナル安全) */
    errno = saved;
}

/* [ClaudeCode加筆] SIGUSR2 のハンドラ: 親スレッドに進捗の表示を頼む */
static void on_usr2_signal(int sig)
{
    int saved = errno;
    (void)sig;
    atomic_store(&g_usr2, 1);
    sem_post(&g_wake);
    errno = saved;
}

/* [ClaudeCode加筆] 作業単位の位置を "5^1,13^2" の形式で書く */
static void format_point(char *buf, size_t n, int k, const int *idx, const unsigned *exp)
{
    size_t len = 0;
    buf[0] = '\0';
    for (int j = 0; j < k && len < n; j++)
        len += (size_t)snprintf(buf + len, n - len, "%s%u^%u",
                                j ? "," : "", g_primes[idx[j]], exp[j]);
}

/* [ClaudeCode加筆] 現在の再スタート位置を求める。
 *   処理中のスレッドがあればその中で seq 最小の作業単位、なければ
 *   次に払い出す作業単位。すべて終わっていれば 0 を返す。 */
static int restart_point(char *buf, size_t n, unsigned long long *seq_out)
{
    int found = 0;
    pthread_mutex_lock(&g_gen.mu);
    const work_unit *best = NULL;
    for (int i = 0; i < g_nthreads; i++) {
        thread_ctx *c = &g_ctx[i];
        if (c->has_cur && (best == NULL || c->cur.seq < best->seq))
            best = &c->cur;
    }
    if (best != NULL) {
        format_point(buf, n, best->k, best->idx, best->exp);
        *seq_out = best->seq;
        found = 1;
    } else {
        /* 処理中の作業単位がない: 次に払い出す作業単位
         * (生成器の複製を進めて調べる) */
        work_gen tmp = g_gen;
        if (tmp.pending || gen_advance(&tmp)) {
            format_point(buf, n, tmp.k, tmp.idx, tmp.exp);
            *seq_out = tmp.seq;
            found = 1;
        }
    }
    pthread_mutex_unlock(&g_gen.mu);
    return found;
}

#ifdef ENABLE_RESTART
/* [ClaudeCode加筆] 再スタート時に出力ファイルを追記用に開く。
 *   kill -9 などで強制終了すると、stdio のバッファが行の途中で書き出された
 *   まま終わり、ファイルの末尾に不完全な行が残ることがある。そのまま追記すると
 *   次の行とつながって壊れた行になるので、最後の改行より後ろを切り詰める。
 *   (切り詰める部分は再スタート位置より後の結果なので、再開後に再び出力される) */
static int open_append_fd(const char *name, long long *removed)
{
    *removed = 0;
    int fd = open(name, O_RDWR | O_CREAT | O_APPEND, 0666);
    if (fd < 0)
        return -1;
    struct stat st;
    if (fstat(fd, &st) == 0 && st.st_size > 0) {
        off_t end = st.st_size, keep = 0;
        char buf[4096];
        while (end > 0) {                          /* 末尾から改行を探す */
            off_t from = (end > (off_t)sizeof(buf)) ? end - (off_t)sizeof(buf) : 0;
            ssize_t n = pread(fd, buf, (size_t)(end - from), from);
            if (n <= 0) break;
            ssize_t j;
            for (j = n - 1; j >= 0 && buf[j] != '\n'; j--)
                ;
            if (j >= 0) { keep = from + j + 1; break; }
            end = from;
        }
        if (keep < st.st_size) {
            if (ftruncate(fd, keep) != 0) { close(fd); return -1; }
            *removed = (long long)(st.st_size - keep);
        }
    }
    return fd;
}

/* [ClaudeCode加筆] open_append_fd で開いた FILE を返す (切り詰めたらログに出す) */
static FILE *open_append_fixed(const char *name)
{
    long long removed;
    int fd = open_append_fd(name, &removed);
    if (fd < 0)
        return NULL;
    if (removed > 0)
        printf("# %s: removed an incomplete last line (%lld bytes)\n", name, removed);
    return fdopen(fd, "a");
}

/* [ClaudeCode加筆] 再スタート位置 "p^e,p^e,..." を解析して生成器をそこまで進める。
 *   引数エラーは日本語/英語で表示して終了する。 */
static void gen_skip_to(const char *spec)
{
    int      k = 0, idx[D_MAX];
    unsigned exp[D_MAX];
    const char *p = spec;

    while (*p != '\0') {
        char *end;
        errno = 0;
        unsigned long pr = strtoul(p, &end, 10);
        unsigned long ex = 1;
        if (end == p || errno != 0)
            arg_error("再スタート位置の形式が正しくありません (例: 5^1,13^2)",
                      "invalid restart point (example: 5^1,13^2)", spec);
        p = end;
        if (*p == '^') {
            p++;
            errno = 0;
            ex = strtoul(p, &end, 10);
            if (end == p || errno != 0 || ex == 0 || ex > 1000)
                arg_error("再スタート位置の指数が正しくありません",
                          "invalid exponent in restart point", spec);
            p = end;
        }
        if (*p == ',') p++;
        else if (*p != '\0')
            arg_error("再スタート位置の形式が正しくありません (例: 5^1,13^2)",
                      "invalid restart point (example: 5^1,13^2)", spec);
        if (k >= g_gen.s)
            arg_error("再スタート位置の素数が多すぎます (max_prime, depth, log2_max_num が中断前と同じか確認してください)",
                      "too many primes in restart point (check that max_prime, depth and log2_max_num are the same as before)", spec);
        /* 素数表から二分探索 */
        int lo = 0, hi = g_nprimes - 1, found = -1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            if (g_primes[mid] == pr) { found = mid; break; }
            if (g_primes[mid] < pr) lo = mid + 1; else hi = mid - 1;
        }
        if (found < 0 || (k > 0 && found <= idx[k - 1]))
            arg_error("再スタート位置の素数が正しくありません (max_prime 以下の 4n+1 型素数を昇順に指定)",
                      "invalid prime in restart point (primes of the form 4n+1 up to max_prime, in ascending order)", spec);
        idx[k] = found;
        exp[k] = (unsigned)ex;
        k++;
    }
    if (k == 0)
        arg_error("再スタート位置が空です", "empty restart point", spec);

    /* 生成器を先頭から進めて一致するノードを探す */
    unsigned long long skipped = 0;
    while (gen_advance(&g_gen)) {
        int match = (g_gen.k == k);
        for (int j = 0; match && j < k; j++)
            match = (g_gen.idx[j] == idx[j] && g_gen.exp[j] == exp[j]);
        if (match) {
            g_gen.pending = 1;       /* 次の gen_next でこのノードを払い出す */
            printf("# restart: skipped %llu work units\n", skipped);
            return;
        }
        skipped++;
    }
    arg_error("再スタート位置が見つかりません (max_prime, depth, log2_max_num が中断前と同じか確認してください)",
              "restart point not found (check that max_prime, depth and log2_max_num are the same as before)", spec);
}
#endif /* ENABLE_RESTART */

/* [ClaudeCode加筆] ログの出力先 out000.txt を開き、標準出力をそこへ切り替える (2026-12-11)。
 *   通常版 (comb4n1)   : out000.txt が既にあればエラーで停止する (前回のログを消さないため)。
 *                        O_EXCL で「なければ作る」を 1 回の open で行う。
 *   再スタート版        : out000.txt に追記する (末尾の不完全な行は切り詰める)。
 *   以降の printf はすべて out000.txt に出る。ヘルプと引数エラーはこれより前に
 *   標準出力・標準エラー出力へ出す。 */
static void redirect_log(void)
{
    long long removed = 0;
#ifdef ENABLE_RESTART
    int fd = open_append_fd(LOG_FILE, &removed);
#else
    int fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0 && errno == EEXIST) {
        if (is_japanese())
            fprintf(stderr, "%s: エラー: %s が既に存在するので停止します。\n"
                    "前回の結果を移動または削除してから実行してください"
                    " (中断した計算を再開する場合は comb4n1_re を使ってください)。\n",
                    PROG_NAME, LOG_FILE);
        else
            fprintf(stderr, "%s: error: %s already exists; stopping.\n"
                    "Move or remove the previous results first"
                    " (use comb4n1_re to resume an interrupted run).\n",
                    PROG_NAME, LOG_FILE);
        exit(EXIT_FAILURE);
    }
#endif
    if (fd < 0) {
        fprintf(stderr, "%s: %s: %s\n", PROG_NAME, LOG_FILE, strerror(errno));
        exit(EXIT_FAILURE);
    }
    fflush(stdout);
    if (dup2(fd, STDOUT_FILENO) < 0) {
        fprintf(stderr, "%s: dup2: %s\n", PROG_NAME, strerror(errno));
        exit(EXIT_FAILURE);
    }
    close(fd);
    if (removed > 0)
        printf("# %s: removed an incomplete last line (%lld bytes)\n", LOG_FILE, removed);
}

/* [ClaudeCode加筆] 進捗ログ (標準出力 = out000.txt)。親スレッドだけが呼ぶ */
static void print_progress(void)
{
    unsigned long long nums = 0, h1 = 0, h2 = 0, units = 0, seq;
    unsigned int p1 = 0;
    int i1 = 0;
    for (int i = 0; i < g_nthreads; i++) {
        nums  += atomic_load_explicit(&g_ctx[i].a_nums,  memory_order_relaxed);
        h1    += atomic_load_explicit(&g_ctx[i].a_hit1,  memory_order_relaxed);
        h2    += atomic_load_explicit(&g_ctx[i].a_hit2,  memory_order_relaxed);
        units += atomic_load_explicit(&g_ctx[i].a_units, memory_order_relaxed);
    }
    pthread_mutex_lock(&g_gen.mu);
    seq = g_gen.seq;
    if (g_gen.k > 0) { i1 = g_gen.idx[0]; p1 = g_primes[i1]; }
    pthread_mutex_unlock(&g_gen.mu);

    char buf[128];
    unsigned long long rs;
    int have_rp = restart_point(buf, sizeof(buf), &rs);

    printf("# progress: units=%llu/%llu  p1=%u (%d/%d)  nums=%llu  hits=%llu+%llu  %.1fs\n",
           units, seq, p1, i1 + 1, g_nprimes, nums, h1, h2, elapsed());
    if (have_rp)
        printf("# restart point: -r %s\n", buf);
    fflush(stdout);
}

/* [ClaudeCode加筆] 作業ループ (子スレッド) */
static void *worker(void *arg)
{
    thread_ctx *c = (thread_ctx *)arg;
    work_unit u;

    g_out = c->out;
#ifdef USE_GMP
    for (int k = 0; k <= D_MAX; k++) mpz_init(g_prod[k]);
    mpz_set_ui(g_prod[0], 1);
    mpz_inits(g_n2, g_x, g_r, NULL);
#endif

    while (!STOP_REQUESTED() && gen_next(&u, c)) {
        process_unit(&u);
        c->units++;

        unsigned long long nums = 0;
        for (int k = 1; k <= g_d; k++) nums += g_cnt_num[k];
        atomic_store_explicit(&c->a_nums,  nums,       memory_order_relaxed);
        atomic_store_explicit(&c->a_hit1,  g_cnt_hit1, memory_order_relaxed);
        atomic_store_explicit(&c->a_hit2,  g_cnt_hit2, memory_order_relaxed);
        atomic_store_explicit(&c->a_units, c->units,   memory_order_relaxed);
    }
    /* 中断で抜けた場合 has_cur は 1 のまま (打ち切ったかもしれない作業単位)。
     * 作業単位を終えた直後に中断を見て抜けた場合も 1 のままだが、
     * 再スタート位置が 1 つ手前になるだけで正しさには影響しない。 */

    fflush(g_out);
    for (int k = 0; k <= D_MAX; k++) c->cnt_num[k] = g_cnt_num[k];
    c->cnt_big   = g_cnt_big;
    c->cnt_exact = g_cnt_exact;
    c->hit1      = g_cnt_hit1;
    c->hit2      = g_cnt_hit2;
#ifdef USE_GMP
    for (int k = 0; k <= D_MAX; k++) mpz_clear(g_prod[k]);
    mpz_clears(g_n2, g_x, g_r, NULL);
#endif

    atomic_fetch_add(&g_ndone, 1);
    sem_post(&g_wake);                 /* 親スレッドを起こす */
    return NULL;
}

/* ---------------------------------------------------------------------- */
int main(int argc, char *argv[])
{
    /* [ClaudeCode加筆] ログは標準出力経由で out000.txt に出す (redirect_log)。
     * 計算結果は T によらず outNNN.dat。ログはまとまった箇所で fflush するので、
     * stdout は全バッファリングにしておく (setvbuf は最初の出力より前に呼ぶ必要がある)。 */
    setvbuf(stdout, NULL, _IOFBF, 1 << 16);

    /* [ClaudeCode加筆] 引数解析 */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_help(stdout);
            return EXIT_SUCCESS;
        }
    }
    const char *restart_spec = NULL;           /* [ClaudeCode加筆] -r (依頼5) */
    if (argc == 7 && strcmp(argv[5], "-r") == 0) {
#ifdef ENABLE_RESTART
        restart_spec = argv[6];
#else
        arg_error("-r はこのビルドでは使えません (再スタート版 comb4n1_re を使ってください)",
                  "-r is not available in this build (use comb4n1_re, the restart-enabled build)", NULL);
#endif
    } else if (argc != 5) {
        arg_error("引数の数が正しくありません (4 個必要です)",
                  "wrong number of arguments (4 required)", NULL);
    }
    (void)restart_spec;                         /* ENABLE_RESTART なしでは未使用 */

    long T         = parse_long(argv[1], 1, THREAD_MAX, "T (子スレッド数)", "T (worker threads)");
    /* [ClaudeCode加筆] 2026-12-18: 引数の順を T max_prime depth log2_max_num に変更 */
    long max_prime = parse_long(argv[2], 5, (long)MAX_PRIME_LIM, "max_prime", "max_prime");
    long depth     = parse_long(argv[3], 1, D_MAX, "depth", "depth");
    long log2max   = parse_long(argv[4], 1, LOG2_MAX, "log2_max_num", "log2_max_num");

    g_d = (int)depth;

    clock_gettime(CLOCK_MONOTONIC, &g_t_start);

    /* [ClaudeCode加筆] ログを out000.txt へ (引数の確認が済んでから、最初のログより前) */
    redirect_log();

    /* [ClaudeCode加筆] シグナルの設定 (最初のログより前、スレッド作成前に行い、
     * 全スレッドで共通)。SIGINT/SIGTERM: 中断、SIGUSR2: 進捗を表示 */
    sem_init(&g_wake, 0, 0);
    {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART;
        sa.sa_handler = on_stop_signal;
        sigaction(SIGINT,  &sa, NULL);
        sigaction(SIGTERM, &sa, NULL);
        sa.sa_handler = on_usr2_signal;
        sigaction(SIGUSR2, &sa, NULL);
    }

    g_nthreads = (int)T;
    int split = (SPLIT_DEPTH > 0) ? SPLIT_DEPTH : ((depth <= 3) ? 1 : 2);
    if (split > depth) split = (int)depth;

#ifdef USE_GMP
    printf("# %s %s (uint128+GMP)\n", PROG_NAME, PROG_VER);
#else
    printf("# %s %s (uint128+u256)\n", PROG_NAME, PROG_VER);
#endif
    printf("# T=%ld  max_prime=%ld  depth=%ld  max_num=2^%ld-1  u<%lu  split_depth=%d\n",
           T, max_prime, depth, log2max, (unsigned long)U_LIMIT, split);
    printf("# isqrt method=%d  filter=%s\n", ISQRT_METHOD, g_use_filter ? "on" : "off");
#ifdef ENABLE_RESTART
    printf("# restart support: on%s%s\n", restart_spec ? "  restart from: " : "",
           restart_spec ? restart_spec : "");
#endif

    /* [ClaudeCode加筆] 素数生成 */
    make_primes((unsigned long)max_prime);
    if (g_nprimes > 0)
        printf("# primes(4n+1): %d  (%u .. %u)\n",
               g_nprimes, g_primes[0], g_primes[g_nprimes - 1]);
    else
        printf("# primes(4n+1): 0\n");
    fflush(stdout);

#ifdef USE_GMP
    /* [ClaudeCode加筆] GMP 変数の初期化 */
    mpz_init(g_max_num);
    mpz_setbit(g_max_num, (mp_bitcnt_t)log2max);   /* num < 2^L */
    /* g_prod などスレッドごとの変数は worker() で初期化する */
#endif

    /* [ClaudeCode加筆] 素数ごとのテーブルの事前計算
     *   g_qmax256[i] = floor((2^L - 1) / p)   (256bit の小さい数による割り算)
     *   g_qmax[i]    = 同上を u128 に飽和させたもの
     *   g_q127[i]    = floor((2^127 - 1) / p)
     *   g_sqrtp[i]   = sqrt(p),  g_log2p[i] = log2(p) */
    {
        size_t n = (size_t)(g_nprimes > 0 ? g_nprimes : 1);
        g_qmax    = malloc(sizeof(u128) * n);
        g_q127    = malloc(sizeof(u128) * n);
        g_qmax256 = malloc(sizeof(u256) * n);
        g_sqrtp   = malloc(sizeof(double) * n);
        g_log2p   = malloc(sizeof(double) * n);
        if (!g_qmax || !g_q127 || !g_qmax256 || !g_sqrtp || !g_log2p) {
            perror("malloc");
            return EXIT_FAILURE;
        }

        u256 m1 = {{0, 0, 0, 0}};                /* 2^L - 1 */
        for (long b = 0; b < log2max; b++)
            m1.w[b / 64] |= (uint64_t)1 << (b % 64);

        for (int i = 0; i < g_nprimes; i++) {
            u256 q = u256_div_u64(&m1, g_primes[i]);
            g_qmax256[i] = q;
            g_qmax[i] = (q.w[3] | q.w[2]) ? ~(u128)0
                      : (((u128)q.w[1] << 64) | q.w[0]);
            g_q127[i] = ((((u128)1) << 127) - 1) / g_primes[i];
            g_sqrtp[i] = sqrt((double)g_primes[i]);
            g_log2p[i] = log2((double)g_primes[i]);
        }
    }

    /* [ClaudeCode加筆] スレッドの準備と出力先 */
    g_ctx = aligned_alloc(64, sizeof(thread_ctx) * (size_t)g_nthreads);
    if (g_ctx == NULL) { perror("aligned_alloc"); return EXIT_FAILURE; }
    memset(g_ctx, 0, sizeof(thread_ctx) * (size_t)g_nthreads);
    for (int i = 0; i < g_nthreads; i++) {
        thread_ctx *c = &g_ctx[i];
        c->id = i + 1;
        /* T = 1 でも out001.dat に出力する (2026-12-11 に仕様を戻した) [ClaudeCode加筆] */
        snprintf(c->outname, sizeof(c->outname), "out%03d.dat", c->id);
        /* 再スタート時は前回の結果を消さないよう追記 [ClaudeCode加筆] */
#ifdef ENABLE_RESTART
        c->out = restart_spec ? open_append_fixed(c->outname) : fopen(c->outname, "w");
#else
        c->out = fopen(c->outname, "w");
#endif
        if (c->out == NULL) { perror(c->outname); return EXIT_FAILURE; }
        setvbuf(c->out, NULL, _IOFBF, 1 << 20);
    }
    if (g_nthreads == 1)
        printf("# output: %s\n", g_ctx[0].outname);
    else
        printf("# output: %s .. %s\n", g_ctx[0].outname, g_ctx[g_nthreads - 1].outname);
    fflush(stdout);

    gen_init(&g_gen, split);
#ifdef ENABLE_RESTART
    if (restart_spec)
        gen_skip_to(restart_spec);           /* 生成器を再スタート位置まで進める */
#endif
    printf("# pid %ld: kill -USR2 %ld shows progress, kill %ld (or Ctrl-C) stops\n",
           (long)getpid(), (long)getpid(), (long)getpid());
    fflush(stdout);

    /* [ClaudeCode加筆] 探索 (T = 1 でも子スレッドで行い、親スレッドはシグナルを待つ) */
    for (int i = 0; i < g_nthreads; i++) {
        int rc = pthread_create(&g_ctx[i].th, NULL, worker, &g_ctx[i]);
        if (rc != 0) {
            fprintf(stderr, "%s: pthread_create: %s\n", PROG_NAME, strerror(rc));
            return EXIT_FAILURE;
        }
    }
    /* 親スレッド: 子スレッドの終了・SIGUSR2・中断のいずれかで起こされる。
     * 中断時は子スレッドが自分で止まるので、ここでは終了を待つだけ */
    while (atomic_load(&g_ndone) < g_nthreads) {
        if (sem_wait(&g_wake) != 0 && errno != EINTR)
            break;
        if (atomic_exchange(&g_usr2, 0) && atomic_load(&g_stop) == 0)
            print_progress();
    }
    for (int i = 0; i < g_nthreads; i++) {
        pthread_join(g_ctx[i].th, NULL);
        fclose(g_ctx[i].out);
    }
    fflush(stdout);

    /* [ClaudeCode加筆] 結果のまとめ (全スレッドの合計) */
    unsigned long long cnt_num[D_MAX + 1] = {0}, cnt_big = 0, cnt_exact = 0,
                       hit1 = 0, hit2 = 0, units = 0;
    for (int i = 0; i < g_nthreads; i++) {
        thread_ctx *c = &g_ctx[i];
        unsigned long long n = 0;
        for (int k = 1; k <= g_d; k++) { cnt_num[k] += c->cnt_num[k]; n += c->cnt_num[k]; }
        cnt_big += c->cnt_big;  cnt_exact += c->cnt_exact;
        hit1 += c->hit1;  hit2 += c->hit2;  units += c->units;
        if (g_nthreads > 1)
            printf("# thread %d: units=%llu  nums=%llu  hits=%llu+%llu  -> %s\n",
                   c->id, c->units, n, c->hit1, c->hit2, c->outname);
    }
    unsigned long long total = 0;
    for (int k = 1; k <= g_d; k++) {
        printf("# nums with %d distinct prime(s): %llu\n", k, cnt_num[k]);
        total += cnt_num[k];
    }
    printf("# total nums: %llu  (work units: %llu)\n", total, units);
    printf("# exact checks (after filter): %llu\n", cnt_exact);
#ifdef USE_GMP
    printf("# nums checked by GMP path: %llu\n", cnt_big);
#else
    printf("# nums checked by u256 path: %llu\n", cnt_big);
#endif
    printf("# hits: num=x^2+u^2: %llu, 2*num=x^2+u^2: %llu\n", hit1, hit2);
    printf("# elapsed: %.3f s\n", elapsed());

    int exit_code = EXIT_SUCCESS;
    /* [ClaudeCode加筆] 中断された場合は進捗と再スタートの方法を表示する
     * (-r は再スタート版だけが受け付けるので、例は常に comb4n1_re で示す) */
    {
        int sig = atomic_load(&g_stop);
        char buf[128];
        unsigned long long rs;
        if (sig != 0) {
            print_progress();
            if (restart_point(buf, sizeof(buf), &rs)) {
                printf("# interrupted by signal %d. the slowest thread was at: %s\n", sig, buf);
                printf("# to restart: %s %ld %ld %ld %ld -r %s\n",
                       PROG_NAME_RE, T, max_prime, depth, log2max, buf);
                exit_code = 128 + sig;
            } else {
                printf("# interrupted by signal %d, but all work units were finished\n", sig);
            }
        }
    }

    /* [ClaudeCode加筆] 後始末 */
#ifdef USE_GMP
    mpz_clear(g_max_num);
#endif
    sem_destroy(&g_wake);
    free(g_ctx);
    free(g_qmax);
    free(g_q127);
    free(g_qmax256);
    free(g_sqrtp);
    free(g_log2p);
    free(g_primes);
    fflush(stdout);
    return exit_code;
}
