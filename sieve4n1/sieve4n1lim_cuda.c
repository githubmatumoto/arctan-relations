/*
 * sieve4n1lim_cuda.c -- sieve4n1lim の GPU (CUDA) 版 (試作): ホスト側
 *
 * last updated : 2026年12月14日 (JST)
 * 記入者 : [ClaudeCode加筆] (新規作成)
 *
 * 論文 "計算効率の良い arctan 関係式の探索の試み" (atan-factor-x21.pdf)
 *   https://www.pluto.ai.kyutech.ac.jp/~matumoto/atan-factor-x21.pdf
 * 4.1 "フルイを使った高速化" のフルイを GPU で行う。
 *
 * Copyright (C) 2026  松元隆二 (MATSUMOTO Ryuji)
 *                     <matsumoto.ryuji959(AT)mail.kyutech.jp>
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
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ---------------------------------------------------------------------
 * 概要 [ClaudeCode加筆]
 *  - sieve4n1lim (max_prime=3733、u=1、uint8 の配列、LOG_SCALE=2) と同じフルイを GPU で行う。
 *    引数・出力ファイル・出力形式は sieve4n1lim と同じ。第1引数のスレッド数は、GPU を操作する
 *    ホストのスレッド数 (スレッド k は GPU (k-1) mod GPU数 を使い、outNNN.dat に出力する)。
 *  - 根 (t, P^n)、初期値パターン (2,5^2,13,17,29) の作り方は sieve4n1.c と同じ。
 *    根は P^n < GPU_GSEG (小さい根) と P^n > GPU_GSEG (大きい根) に分けて GPU に渡す。
 *  - 範囲を「ユニット」(GPU の区間 GPU_GSEG 個 × 最大 SM数×GPU_BLOCKS_PER_SM×GPU_WAVES×GPU_SPB 個)
 *    に分け、各スレッドが atomic カウンタでユニットを取る。各スレッドは作業領域2組を交互に使い、
 *    GPU の計算中に前のユニットの結果 (候補の x) を並べ替えて出力する。
 *  - 閾値 T8 は sieve4n1lim -t2 と同じく、n から数えた 32768 個ごとの区間の先頭の x で計算する
 *    (この表をホストで作って GPU に渡す)。このため既定の出力 (x:.) は sieve4n1lim と一致する。
 *  - -f の場合は、候補 x の x^2+1 をホストで割り算して素因数を求め、正確な判定
 *    (log の和 > log(x^2+1)*0.9) と出力は sieve4n1.c と同じ手順で行う。
 *  - 既定はフルイを引いていく実装 (GPU_SUBTRACT=1、2026-12-14) で、出力は sieve4n1lim_sub
 *    (sieve4n1.c を -DLIMITED_SEARCH -DSIEVE_SUBTRACT でコンパイルしたもの) と一致する。
 *    -DGPU_SUBTRACT=0 では加算の実装になり、出力は sieve4n1lim と一致する。[ClaudeCode加筆]
 *  - コンパイル時に GPU_EMULATION を定義すると GPU 側を CPU で模擬する版 (sieve4n1lim_gpuemu) になる。
 * ---------------------------------------------------------------------
 */

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef __SIZEOF_INT128__
#error "This program requires __uint128_t (GCC/Clang on a 64-bit target)."
#endif
typedef __uint128_t u128;

#include "sieve4n1_common.h"
#include "sieve4n1lim_gpu.h"

#ifdef GPU_EMULATION
#define PROGRAM_NAME "sieve4n1lim_gpuemu"
#else
#define PROGRAM_NAME "sieve4n1lim_cuda"
#endif
#define LIM_MAX_PRIME 3733u
#define N_MIN 1000000000ull
#define LOG_SCALE 2.0f            /* sieve4n1lim と同じ */
#ifndef THRESHOLD_RATIO
#define THRESHOLD_RATIO 0.9
#endif
#define CPU_SEG (1ull << 15)      /* 閾値の区間 (sieve4n1lim -t2 の SEG2_SIZE) */
#define PATTERN_NPRIMES 4         /* 初期値パターンの素数 5,13,17,29 (と 2)。5 は 5^2 まで */
#define PATTERN_POW5 2
#define MAX_FACTORS 160
#ifndef PROGRESS_SEC
#define PROGRESS_SEC 60
#endif

static int g_factor_output = 0;   /* -f */

/* ---------------- 言語判定・メッセージ [ClaudeCode加筆] ---------------- */

static int is_japanese(void)
{
    const char *names[] = { "LC_ALL", "LC_MESSAGES", "LANG" };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        const char *v = getenv(names[i]);
        if (v != NULL && v[0] != '\0')
            return strncmp(v, "ja", 2) == 0;
    }
    return 0;
}

static void print_help(FILE *fp)
{
    if (is_japanese()) {
        fprintf(fp,
            "使い方: %s [-f] スレッド数 n m 3733\n"
            "       %s -h\n"
            "\n"
            "sieve4n1lim の GPU (CUDA) 版 (試作)。x^2+1 (n <= x < m) を 3733 以下の素数で\n"
            "GPU を使ってフルイにかけ、素因数分解できた x を出力します。\n"
            "出力は sieve4n1lim と同じです。\n"
            "\n"
            "引数:\n"
            "  スレッド数  GPU を操作するスレッド数 (1 以上 999 以下)。スレッド k は\n"
            "              GPU (k-1) mod GPU数 を使い、out%03d.dat 形式のファイルに出力します。\n"
            "              GPU 1個なら 1 または 2 を推奨\n"
            "  n           フルイを開始する値 (10^9 = 1000000000 以上)\n"
            "  m           フルイを終了する値。m は含まず m-1 までをフルイにかける\n"
            "              (2^64-1 = 18446744073709551615 以下, n < m)\n"
            "              n, m は指数形式 '仮数e指数' も可 (例: 1e15, 25e14。仮数は整数、指数は 0..19)\n"
            "  max_prime   使用する最大の素数 (3733 のみ)\n"
            "\n"
            "オプション:\n"
            "  -f          候補の素因数を求めて出力する (ホストの CPU で計算。既定は候補の x のみ 'x:.')\n"
            "  -h          このヘルプを表示\n"
            "\n"
            "出力ファイル (カレントディレクトリ):\n"
            "  out000.txt  ログ ('#' で始まる行)。既に存在する場合はエラー\n"
            "  out001.dat  スレッド1の計算結果、out002.dat はスレッド2、... (ファイル内は x の昇順)\n"
            "\n"
            "ライセンス: GPL v2 またはそれ以降\n",
            PROGRAM_NAME, PROGRAM_NAME, 1);
    } else {
        fprintf(fp,
            "Usage: %s [-f] threads n m 3733\n"
            "       %s -h\n"
            "\n"
            "GPU (CUDA) version of sieve4n1lim (prototype). Sieves x^2+1 (n <= x < m) with the\n"
            "primes up to 3733 on the GPU and prints the x whose x^2+1 is factored.\n"
            "The output is the same as that of sieve4n1lim.\n"
            "\n"
            "Arguments:\n"
            "  threads     number of host threads driving the GPUs (1 .. 999). Thread k uses\n"
            "              GPU (k-1) mod (number of GPUs) and writes outNNN.dat (e.g. out%03d.dat).\n"
            "              1 or 2 is recommended for one GPU\n"
            "  n           first value of x (>= 10^9 = 1000000000)\n"
            "  m           end of the range; m itself is excluded (the last x is m-1)\n"
            "              (<= 2^64-1 = 18446744073709551615, n < m)\n"
            "              n and m may also be written as 'MANTISSAeEXPONENT' (e.g. 1e15, 25e14;\n"
            "              integer mantissa, exponent 0..19)\n"
            "  max_prime   largest prime used by the sieve (3733 only)\n"
            "\n"
            "Options:\n"
            "  -f          factor the candidates (on the host CPU) and print the factors\n"
            "              (default: print only the candidates as 'x:.')\n"
            "  -h          show this help\n"
            "\n"
            "Output files (current directory):\n"
            "  out000.txt  log ('#' lines); error if it already exists\n"
            "  out001.dat  results of thread 1, out002.dat of thread 2, ... (ascending within a file)\n"
            "\n"
            "License: GPL v2 or later\n",
            PROGRAM_NAME, PROGRAM_NAME, 1);
    }
}

static void arg_error(const char *msg_ja, const char *msg_en, const char *arg)
{
    if (is_japanese())
        fprintf(stderr, "%s: エラー: %s", PROGRAM_NAME, msg_ja);
    else
        fprintf(stderr, "%s: error: %s", PROGRAM_NAME, msg_en);
    if (arg != NULL)
        fprintf(stderr, " '%s'", arg);
    fputc('\n', stderr);
    if (is_japanese())
        fprintf(stderr, "'%s -h' でヘルプを表示します。\n", PROGRAM_NAME);
    else
        fprintf(stderr, "Try '%s -h' for help.\n", PROGRAM_NAME);
    exit(EXIT_FAILURE);
}

/* 10進の符号なし整数 (sieve4n1.c と同じ) */
static int parse_u64(const char *s, uint64_t *out)
{
    if (s == NULL || *s < '0' || *s > '9')
        return 0;
    errno = 0;
    char *end;
    unsigned long long v = strtoull(s, &end, 10);
    if (errno != 0 || *end != '\0')
        return 0;
    *out = (uint64_t)v;
    return 1;
}

/* 10進の整数または指数形式 "仮数e指数" (sieve4n1.c と同じ) */
static int parse_num(const char *str, uint64_t *out)
{
    const char *ep = strpbrk(str, "eE");
    if (ep == NULL)
        return parse_u64(str, out);
    size_t mlen = (size_t)(ep - str);
    char mbuf[32];
    if (mlen == 0 || mlen >= sizeof(mbuf))
        return 0;
    memcpy(mbuf, str, mlen);
    mbuf[mlen] = '\0';
    uint64_t mant, ex;
    if (!parse_u64(mbuf, &mant) || !parse_u64(ep + 1, &ex) || ex > 19)
        return 0;
    u128 v = mant;
    for (uint64_t k = 0; k < ex; k++) {
        v *= 10;
        if (v > (u128)UINT64_MAX) {
            if (mant == 0)
                break;
            return 0;
        }
    }
    *out = (uint64_t)v;
    return 1;
}

static void *xmalloc(size_t n)
{
    void *p = malloc(n);
    if (p == NULL) {
        fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
        exit(EXIT_FAILURE);
    }
    return p;
}

/* ---------------- 整数論 (sieve4n1.c と同じ) [ClaudeCode加筆] ---------------- */

static uint64_t powmod32(uint64_t a, uint64_t b, uint64_t m)
{
    uint64_t r = 1 % m;
    a %= m;
    while (b > 0) {
        if (b & 1)
            r = r * a % m;
        a = a * a % m;
        b >>= 1;
    }
    return r;
}

static uint64_t sqrt_minus1_mod_p(uint64_t p)
{
    for (uint64_t c = 2; c < p; c++) {
        uint64_t t = powmod32(c, (p - 1) / 4, p);
        if (t * t % p == p - 1)
            return t;
    }
    return 0;
}

static uint64_t hensel_lift(uint64_t t, uint64_t pk, uint64_t p)
{
    u128 q = ((u128)t * t + 1) / pk;
    uint64_t qm = (uint64_t)(q % p);
    uint64_t inv2t = powmod32((2 * t) % p, p - 2, p);
    uint64_t j = (p - qm) % p * inv2t % p;
    return t + j * pk;
}

static uint32_t *make_primes_1mod4(uint32_t max_prime, size_t *count)
{
    uint8_t *comp = calloc((size_t)max_prime + 1, 1);
    uint32_t *list = xmalloc(sizeof(uint32_t) * ((size_t)max_prime / 2 + 1));
    if (comp == NULL) {
        fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
        exit(EXIT_FAILURE);
    }
    size_t n = 0;
    for (uint32_t i = 2; i <= max_prime; i++) {
        if (comp[i])
            continue;
        if (i % 4 == 1)
            list[n++] = i;
        for (uint64_t j = (uint64_t)i * i; j <= max_prime; j += i)
            comp[j] = 1;
    }
    free(comp);
    *count = n;
    return list;
}

/* log(P) を配列に加算する値 ceil(log(P)*LOG_SCALE) (sieve4n1.c の to_slot と同じ) */
static uint8_t to_slot(float lp)
{
    return (uint8_t)(uint32_t)ceilf(lp * LOG_SCALE);
}

/* ---------------- 根と初期値パターン [ClaudeCode加筆] ---------------- */

/* GPU に渡す表と、その元の配列 */
struct tables {
    struct gpu_tables g;
    uint32_t *sm_m, *sm_t;
    uint32_t *sm_r;               /* (-GPU_GSEG) mod P^n (gpu_tables.sm_r) [ClaudeCode加筆] */
    uint8_t *sm_add;
    uint64_t *lg_m, *lg_t;
    uint8_t *lg_add;
    uint32_t *pat4, *pat2_4;      /* パターンの4組 (gpu_tables.pat4, pat2_4) [ClaudeCode加筆] */
    uint32_t *tk;                 /* 小さい根の仕事の表 (gpu_tables.tk) [ClaudeCode加筆] */
    uint32_t ntasks;              /* 仕事の個数 [ClaudeCode加筆] */
    double tk_max, tk_mean;       /* 1スレッドの当たりの見積もりの最大と平均 [ClaudeCode加筆] */
    uint64_t total_cells;
};

/*
 * 全ての P^n (P^n < 2^64) の根 t, P^n-t を作る (sieve4n1.c の build_roots と同じ)。
 * パターンに含めた 5,5^2,13,17,29 と、第2のパターンの 37,41,53 (先頭 GPU_PAT2 個の P^1) は除く。
 * P^n < GPU_GSEG は小さい根、それ以外は大きい根。
 */
static void build_roots(struct tables *T, const uint32_t *primes, size_t np)
{
    size_t cap = 8192, ns = 0, nl = 0;
    T->sm_m = xmalloc(cap * sizeof(uint32_t));
    T->sm_t = xmalloc(cap * sizeof(uint32_t));
    T->sm_add = xmalloc(cap);
    T->lg_m = xmalloc(cap * sizeof(uint64_t));
    T->lg_t = xmalloc(cap * sizeof(uint64_t));
    T->lg_add = xmalloc(cap);
    T->total_cells = 0;
    for (size_t i = 0; i < np; i++) {
        uint64_t p = primes[i];
        uint8_t lp = to_slot((float)log((double)p));
        uint64_t t = sqrt_minus1_mod_p(p);
        uint64_t m = p;
        for (;;) {
            T->total_cells += 2;
            int in_pat = ((i < PATTERN_NPRIMES) && (m == p || (p == 5 && m <= 25))) ||
                         (i >= PATTERN_NPRIMES && i < PATTERN_NPRIMES + GPU_PAT2 && m == p);
            if (!in_pat) {
                if (ns + 2 > cap || nl + 2 > cap) {
                    fprintf(stderr, "%s: too many roots\n", PROGRAM_NAME);
                    exit(EXIT_FAILURE);
                }
                if (m < GPU_GSEG) {
                    T->sm_m[ns] = (uint32_t)m; T->sm_t[ns] = (uint32_t)t; T->sm_add[ns++] = lp;
                    T->sm_m[ns] = (uint32_t)m; T->sm_t[ns] = (uint32_t)(m - t); T->sm_add[ns++] = lp;
                } else {
                    T->lg_m[nl] = m; T->lg_t[nl] = t; T->lg_add[nl++] = lp;
                    T->lg_m[nl] = m; T->lg_t[nl] = m - t; T->lg_add[nl++] = lp;
                }
            }
            if (m > UINT64_MAX / p)
                break;
            t = hensel_lift(t, m, p);
            m *= p;
        }
    }
    /*
     * 小さい根を P^n の昇順に並べ替え、P^n < GPU_MID (warp 単位) の個数 nsw を求める [ClaudeCode加筆]
     * (2026-12-13 改良版。個数は 600 未満なので挿入ソート)
     */
    for (size_t i = 1; i < ns; i++) {
        uint32_t m = T->sm_m[i], tt = T->sm_t[i];
        uint8_t a = T->sm_add[i];
        size_t j = i;
        while (j > 0 && T->sm_m[j - 1] > m) {
            T->sm_m[j] = T->sm_m[j - 1];
            T->sm_t[j] = T->sm_t[j - 1];
            T->sm_add[j] = T->sm_add[j - 1];
            j--;
        }
        T->sm_m[j] = m;
        T->sm_t[j] = tt;
        T->sm_add[j] = a;
    }
    size_t nsw = 0;
    const uint64_t mid = GPU_MID;     /* 変数にする (GPU_MID=0 のとき常に偽という警告を避ける) */
    while (nsw < ns && T->sm_m[nsw] < mid)
        nsw++;
    T->g.nsw = (uint32_t)nsw;
    T->g.sm_m = T->sm_m;
    T->g.sm_t = T->sm_t;
    /* 区間を1つ進めたときの位置の増分 (改良版4) [ClaudeCode加筆] */
    T->sm_r = xmalloc((ns ? ns : 1) * sizeof(uint32_t));
    for (size_t i = 0; i < ns; i++)
        T->sm_r[i] = (T->sm_m[i] - GPU_GSEG % T->sm_m[i]) % T->sm_m[i];
    T->g.sm_r = T->sm_r;
    T->g.sm_add = T->sm_add;
    T->g.nsmall = (uint32_t)ns;
    T->g.lg_m = T->lg_m;
    T->g.lg_t = T->lg_t;
    T->g.lg_add = T->lg_add;
    T->g.nlarge = (uint32_t)nl;
}

/*
 * 小さい根の仕事の表を作る [ClaudeCode加筆] (2026-12-13 改良版3)
 * 根 i (P^n = m) の区間あたりの当たりは h = GPU_GSEG/m 回 (見積もり)。これを s = ceil(h / GPU_TASK_HITS)
 * 個の仕事 (a = 0..s-1。当たり o + (a + s*q)*m、q = 0,1,...) に分け、見積もり h/s の大きい順に、
 * その時点で合計の最も小さいスレッドに割り当てる (LPT)。同じ大きさの仕事が同じ k 番目に並ぶので、
 * warp の中の分岐も揃いやすい。表の形は sieve4n1lim_gpu.h の struct gpu_tables を参照。
 */
#if GPU_TASK_HITS > 0
struct task {
    double w;                     /* 見積もりの当たりの回数 */
    uint32_t am, step, ia;
};

static int task_cmp(const void *x, const void *y)
{
    double a = ((const struct task *)x)->w, b = ((const struct task *)y)->w;
    return (a < b) - (a > b);     /* 降順 */
}
#endif

static void build_tasks(struct tables *T)
{
    T->tk = NULL;
    T->ntasks = 0;
    T->tk_max = T->tk_mean = 0.0;
    T->g.tk = NULL;
    T->g.ntk = 0;
#if GPU_TASK_HITS > 0
    const uint32_t ns = T->g.nsmall;
    size_t n = 0, cap = 0;
    for (uint32_t i = 0; i < ns; i++) {
        double h = (double)GPU_GSEG / T->sm_m[i];
        cap += (size_t)ceil(h / GPU_TASK_HITS);
    }
    struct task *ts = xmalloc((cap ? cap : 1) * sizeof(*ts));
    for (uint32_t i = 0; i < ns; i++) {
        uint32_t m = T->sm_m[i];
        double h = (double)GPU_GSEG / m;
        uint32_t sn = (uint32_t)ceil(h / GPU_TASK_HITS);
        for (uint32_t a = 0; a < sn; a++) {
            ts[n].w = h / sn;
            ts[n].am = a * m;                     /* a < sn <= ceil(h) なので a*m < GPU_GSEG + m */
            ts[n].step = sn * m;
            ts[n].ia = i | ((uint32_t)T->sm_add[i] << 16);
            n++;
        }
    }
    qsort(ts, n, sizeof(*ts), task_cmp);
    double load[GPU_NT];
    uint32_t cnt[GPU_NT];
    uint32_t *who = xmalloc((n ? n : 1) * sizeof(uint32_t));
    uint32_t *pos = xmalloc((n ? n : 1) * sizeof(uint32_t));
    for (uint32_t t = 0; t < GPU_NT; t++) {
        load[t] = 0.0;
        cnt[t] = 0;
    }
    uint32_t ntk = 0;
    for (size_t k = 0; k < n; k++) {
        uint32_t best = 0;                        /* 合計の最も小さいスレッド (同じなら番号の小さい方) */
        for (uint32_t t = 1; t < GPU_NT; t++)
            if (load[t] < load[best])
                best = t;
        load[best] += ts[k].w;
        who[k] = best;
        pos[k] = cnt[best]++;
        if (cnt[best] > ntk)
            ntk = cnt[best];
    }
    T->tk = xmalloc((size_t)3 * (ntk ? ntk : 1) * GPU_NT * sizeof(uint32_t));
    for (uint32_t k = 0; k < ntk; k++)
        for (uint32_t t = 0; t < GPU_NT; t++) {
            T->tk[(3u * k + 0u) * GPU_NT + t] = GPU_GSEG;   /* 空き (当たり無し) */
            T->tk[(3u * k + 1u) * GPU_NT + t] = 1;
            T->tk[(3u * k + 2u) * GPU_NT + t] = 0;
        }
    for (size_t k = 0; k < n; k++) {
        uint32_t t = who[k], q = pos[k];
        T->tk[(3u * q + 0u) * GPU_NT + t] = ts[k].am;
        T->tk[(3u * q + 1u) * GPU_NT + t] = ts[k].step;
        T->tk[(3u * q + 2u) * GPU_NT + t] = ts[k].ia;
    }
    double sum = 0.0;
    for (uint32_t t = 0; t < GPU_NT; t++) {
        sum += load[t];
        if (load[t] > T->tk_max)
            T->tk_max = load[t];
    }
    T->tk_mean = sum / GPU_NT;
    T->ntasks = (uint32_t)n;
    T->g.tk = T->tk;
    T->g.ntk = ntk;
    free(ts);
    free(who);
    free(pos);
#endif
}

/*
 * 周期 period のパターン pat[] を、0..3 バイトずらした4組の 32bit 語の配列にする [ClaudeCode加筆]
 * 組 k の語 j のバイト b = pat[(4j + b + k) mod period]。1組 *words = (period + GPU_GSEG + 8)/4 語。
 * (リトルエンディアン: 語のバイト b が x = 4j + b に当たる。CUDA と x86 はリトルエンディアン)
 */
static uint32_t *make_shift4(const uint8_t *pat, uint64_t period, uint32_t *words)
{
    uint32_t w = (uint32_t)((period + GPU_GSEG + 8u) / 4u);
    uint8_t *b = calloc((size_t)w * 4u, 4);
    if (b == NULL) {
        fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
        exit(EXIT_FAILURE);
    }
    for (uint32_t k = 0; k < 4; k++)
        for (uint32_t j = 0; j < w * 4u; j++)
            b[(size_t)k * w * 4u + j] = pat[((uint64_t)j + k) % period];
    *words = w;
    return (uint32_t *)b;
}

/*
 * 第2のパターン: 37, 41, 53 の先頭 GPU_PAT2 個 (primes[4..]) [ClaudeCode加筆] (2026-12-13 改良版2)
 * pat2[r] = r^2+1 ≡ 0 (mod p) となる p の加算値の和。GPU_PAT2=0 なら周期 1 の 0。
 */
static void build_pattern2(struct tables *T, const uint32_t *primes)
{
    uint64_t period = 1;
    for (int j = 0; j < GPU_PAT2; j++)
        period *= primes[PATTERN_NPRIMES + j];
    uint8_t *pat = xmalloc(period);
    for (uint64_t r = 0; r < period; r++) {
        uint8_t v = 0;
        for (int j = 0; j < GPU_PAT2; j++) {
            uint64_t p = primes[PATTERN_NPRIMES + j], rr = r % p;
            if ((rr * rr + 1) % p == 0)
                v += to_slot((float)log((double)p));
        }
        pat[r] = v;
    }
    T->pat2_4 = make_shift4(pat, period, &T->g.pat2_words);
    free(pat);
    T->g.pat2_4 = T->pat2_4;
    T->g.period2 = (uint32_t)period;
}

/* 初期値パターン (sieve4n1.c の build_pattern と同じ値。u=1) */
static void build_pattern(struct tables *T, const uint32_t *primes)
{
    uint32_t pp[8], pm[8];
    int nb = 0;
    uint64_t period = 2;
    pp[nb] = 2;
    pm[nb++] = 2;
    for (int j = 0; j < PATTERN_NPRIMES; j++) {
        uint32_t p = primes[j], m = p;
        int kmax = (p == 5) ? PATTERN_POW5 : 1;
        for (int k = 1; k <= kmax; k++, m *= p) {
            pp[nb] = p;
            pm[nb++] = m;
        }
        period *= m / p;
    }
    uint8_t *pat = xmalloc(period);
    for (uint64_t r = 0; r < period; r++) {
        uint8_t v = 0;
        for (int b = 0; b < nb; b++) {
            uint64_t m = pm[b], rr = r % m;
            int hit = (m == 2) ? (rr == 1) : ((rr * rr + 1) % m == 0);
            if (hit)
                v += to_slot((float)log((double)pp[b]));
        }
        pat[r] = v;
    }
    T->pat4 = make_shift4(pat, period, &T->g.pat_words);
    free(pat);
    T->g.pat4 = T->pat4;
    T->g.period = (uint32_t)period;
}

#if !GPU_SUBTRACT
/* 区間の先頭 lo の閾値 (sieve4n1lim -t2 の T8 と同じ計算) */
static uint8_t threshold8(uint64_t lo)
{
    double xlo = (double)lo;
    double thr_lo = log(xlo * xlo + 1.0) * THRESHOLD_RATIO;
    int64_t T8i = (int64_t)floor(thr_lo * LOG_SCALE) - 2;
    if (T8i < 0)
        T8i = 0;
    if (T8i > 255)
        T8i = 255;
    return (uint8_t)T8i;
}
#endif

#if GPU_SUBTRACT
/*
 * 引いていく実装 (GPU_SUBTRACT): 32768 個ごとの区間 [lo, min(lo+32767, e)] の初期値 [ClaudeCode加筆]
 * sieve4n1.c (-DSIEVE_SUBTRACT) の process_segment と同じ計算 (区間の末尾 xh の log)。
 * init[0] = 偶数の x、init[1] = 奇数の x (どちらも GPU_SUB_BIAS 込み)。
 */
static void subinit8(uint64_t lo, uint64_t e, uint8_t *init)
{
    uint64_t hi = (lo <= e && e - lo >= CPU_SEG - 1) ? lo + (CPU_SEG - 1) : e;
    double xh = (double)hi;
    double lh = LOG_SCALE * log(xh * xh + 1.0);
    init[0] = (uint8_t)((int)ceil(lh) + GPU_SUB_BIAS);
    init[1] = (uint8_t)((int)ceil(lh - LOG_SCALE * log(2.0)) + GPU_SUB_BIAS);
}

/*
 * 引いていく実装の判定値 (sieve4n1.c と同じ) [ClaudeCode加筆]
 * d = 5^2*13*17*29 (第1のパターンの素数の積の最大値)。残り <= バイアス + ceil(2 log d + 1) + 余裕 を候補とする。
 */
static uint32_t g_sub_th;
static double g_sub_logd;
static void sub_threshold(const uint32_t *primes)
{
    double logd = 0.0;
    for (int j = 0; j < PATTERN_NPRIMES; j++) {
        int kmax = (primes[j] == 5) ? 2 : 1;
        for (int k = 0; k < kmax; k++)
            logd += log((double)primes[j]);
    }
    int th = GPU_SUB_BIAS + (int)ceil(LOG_SCALE * logd + 1.0) + GPU_SUB_MARGIN;
    if (th > 127)                         /* 語の判定は sub_th + 1 <= 128 が必要 */
        th = 127;
    g_sub_th = (uint32_t)th;
    g_sub_logd = logd;
}
#endif

/* ---------------- -f: 素因数分解と出力 (sieve4n1.c と同じ判定) [ClaudeCode加筆] ---------------- */

static uint32_t *g_primes;        /* 4n+1 型素数 (3733 以下) */
static size_t g_np;
static int *g_nmax;               /* P^n < 2^64 となる最大の n (セルの個数) */
static float g_logtab[LIM_MAX_PRIME + 1];

static void sort_u32(uint32_t *a, int n)
{
    for (int i = 1; i < n; i++) {
        uint32_t v = a[i];
        int j = i - 1;
        while (j >= 0 && a[j] > v) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = v;
    }
}

/* sieve4n1.c の output_candidate と同じ。戻り値: 1=完全分解 */
static int output_candidate(FILE *fp, uint64_t x, uint32_t *fac, int nf)
{
    u128 rem = (u128)x * x + 1;
    for (int i = 0; i < nf; i++)
        rem /= fac[i];
    sort_u32(fac, nf);
    int nf0 = nf;
    for (int i = 0; i < nf0; i++) {
        if (i > 0 && fac[i] == fac[i - 1])
            continue;
        while (rem % fac[i] == 0 && nf < MAX_FACTORS) {
            rem /= fac[i];
            fac[nf++] = fac[i];
        }
    }
    if (nf != nf0)
        sort_u32(fac, nf);
    fprintf(fp, "%llu:", (unsigned long long)x);
    if (rem != 1) {
        fputs(".\n", fp);
        return 0;
    }
    for (int i = 0; i < nf; i++) {
        if (i > 0)
            fputc(',', fp);
        fprintf(fp, "%u", fac[i]);
    }
    fputs(".\n", fp);
    return 1;
}

/*
 * 候補 x の素因数 (フルイで当たるもの = 2 と P^n < 2^64 の P^n) を割り算で求め、
 * 正確な判定 (float の log の和 > log(x^2+1)*0.9) を行い、通れば出力する。
 * 戻り値: 0=出力なし, 1=出力 (余因数あり), 2=出力 (完全分解)
 * 注: log の和の加算順は CPU 版 (当たった順) と異なり素数の昇順。判定の境界ちょうどの x では
 *     float の丸めの差で結果が変わる可能性がある (CPU 版の -t1 と -t2 の間でも同様)。
 */
static int factor_and_output(FILE *fp, uint64_t x)
{
    uint32_t fac[MAX_FACTORS];
    int nf = 0;
    if (x & 1)
        fac[nf++] = 2;
    u128 N = (u128)x * x + 1;
    for (size_t i = 0; i < g_np; i++) {
        uint64_t p = g_primes[i], xm = x % p;
        if ((xm * xm + 1) % p != 0)
            continue;
        u128 r = N;
        for (int k = 0; k < g_nmax[i] && r % p == 0 && nf < MAX_FACTORS - 8; k++) {
            r /= p;
            fac[nf++] = (uint32_t)p;
        }
    }
    float sum = 0.0f;
    for (int k = 0; k < nf; k++)
        sum += g_logtab[fac[k]];
    double xd = (double)x;
    if (!((double)sum > log(xd * xd + 1.0) * THRESHOLD_RATIO))
        return 0;
    return output_candidate(fp, x, fac, nf) ? 2 : 1;
}

/* ---------------- スレッド [ClaudeCode加筆] ---------------- */

struct shared_ctx {
    uint64_t s, e;
    uint64_t nseg_total;        /* GPU の区間の個数 */
    uint64_t unit_seg;          /* 1ユニットの区間の個数 */
    uint64_t nunits;
    uint32_t cap;
    int ngpu;
    struct tables *tab;
    atomic_uint_fast64_t next_unit;
    atomic_uint_fast64_t done_units;
    pthread_mutex_t mtx;
    pthread_cond_t cond;
    uint64_t finished;
    FILE *logfp;
};

struct stats {
    uint64_t n_cand, n_out, n_complete;
};

struct thread_arg {
    int id;
    int dev;
    pthread_t th;
    struct shared_ctx *ctx;
    FILE *out;
    struct stats st;
    uint64_t nunits;
    double sec;
};

static double now_sec(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

/* GPU のエラー: ログと標準エラーに出して終了 (out000.txt に正常終了の行は書かれない) */
static void gpu_fatal(struct shared_ctx *ctx, int id, const char *msg)
{
    pthread_mutex_lock(&ctx->mtx);
    fprintf(ctx->logfp, "# error: thread %d: GPU: %s\n", id, msg);
    fflush(ctx->logfp);
    fprintf(stderr, "%s: thread %d: GPU error: %s\n", PROGRAM_NAME, id, msg);
    exit(EXIT_FAILURE);
}

static int cmp_u64(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

/* 1ユニットの結果を並べ替えて出力する */
static void output_unit(struct thread_arg *ta, uint64_t *xs, uint32_t n)
{
    qsort(xs, n, sizeof(*xs), cmp_u64);
    ta->st.n_cand += n;
    for (uint32_t i = 0; i < n; i++) {
        if (!g_factor_output) {
            fprintf(ta->out, "%llu:.\n", (unsigned long long)xs[i]);
            ta->st.n_out++;
        } else {
            int r = factor_and_output(ta->out, xs[i]);
            if (r > 0)
                ta->st.n_out++;
            if (r == 2)
                ta->st.n_complete++;
        }
    }
}

static void *worker(void *argp)
{
    struct thread_arg *ta = argp;
    struct shared_ctx *ctx = ta->ctx;
    double t0 = now_sec();
    struct gpu_ctx *g = gpu_create(ta->dev, &ctx->tab->g, ctx->unit_seg, ctx->cap);
    if (g == NULL)
        gpu_fatal(ctx, ta->id, gpu_error(NULL));
    uint8_t *T8 = xmalloc((((size_t)((ctx->unit_seg << GPU_GSEG_BITS) >> GPU_CPU_SEG_BITS)) + 3) * GPU_T8_PER_SEG);

    int slot = 0, have_prev = 0, prev_slot = 0;
    for (;;) {
        uint64_t u = atomic_fetch_add(&ctx->next_unit, 1);
        if (u < ctx->nunits) {
            struct gpu_unit gu;
            gu.gseg0 = u * ctx->unit_seg;
            gu.nseg = ctx->nseg_total - gu.gseg0;
            if (gu.nseg > ctx->unit_seg)
                gu.nseg = ctx->unit_seg;
            gu.L0 = ctx->s + gu.gseg0 * GPU_GSEG;
            gu.e = ctx->e;
            /*
             * 閾値の表: 32768 個ごとの区間 c0..c1 [ClaudeCode加筆]
             * c1 は最後の GPU の区間の最後 (範囲外を含む) を含む区間 (区間 2^16 の後半のため)。
             * x の位置 (n からの距離) は 2^64 未満なので桁あふれしない。
             */
            uint64_t c0 = (gu.gseg0 << GPU_GSEG_BITS) >> GPU_CPU_SEG_BITS;
            uint64_t c1 = (((gu.gseg0 + gu.nseg - 1) << GPU_GSEG_BITS) + (GPU_GSEG - 1)) >> GPU_CPU_SEG_BITS;
            gu.c0 = c0;
#if GPU_SUBTRACT
            /* 引いていく実装: 32768 個ごとに初期値2バイト [ClaudeCode加筆] */
            for (uint64_t c = c0; c <= c1; c++)
                subinit8(ctx->s + c * CPU_SEG, ctx->e, T8 + 2u * (c - c0));
            gu.sub_th = g_sub_th;
#else
            for (uint64_t c = c0; c <= c1; c++)
                T8[c - c0] = threshold8(ctx->s + c * CPU_SEG);
            gu.sub_th = 0;
#endif
            gu.T8 = T8;
            gu.nT8 = (uint32_t)(c1 - c0 + 1) * GPU_T8_PER_SEG;
            if (gpu_launch(g, slot, &gu) != 0)
                gpu_fatal(ctx, ta->id, gpu_error(g));
        }
        if (have_prev) {
            const uint64_t *xs;
            uint32_t n;
            int overflow;
            if (gpu_wait(g, prev_slot, &xs, &n, &overflow) != 0)
                gpu_fatal(ctx, ta->id, gpu_error(g));
            if (overflow)
                gpu_fatal(ctx, ta->id, "too many candidates in a unit (output buffer overflow)");
            output_unit(ta, (uint64_t *)xs, n);
            ta->nunits++;
            atomic_fetch_add(&ctx->done_units, 1);
        }
        if (u >= ctx->nunits)
            break;
        have_prev = 1;
        prev_slot = slot;
        slot ^= 1;
    }
    free(T8);
    gpu_destroy(g);
    ta->sec = now_sec() - t0;
    pthread_mutex_lock(&ctx->mtx);
    ctx->finished++;
    pthread_cond_signal(&ctx->cond);
    pthread_mutex_unlock(&ctx->mtx);
    return NULL;
}

static void time_str(char *buf, size_t n)
{
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    strftime(buf, n, "%Y-%m-%d %H:%M:%S %Z", &tm);
}

/* ---------------- メイン [ClaudeCode加筆] ---------------- */

int main(int argc, char **argv)
{
    char *pos[4];
    int npos = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_help(stdout);
            return EXIT_SUCCESS;
        }
    }
    for (int i = 1; i < argc; i++) {
        char *a = argv[i];
        if (strcmp(a, "-f") == 0) {
            g_factor_output = 1;
        } else if (a[0] == '-') {
            arg_error("不明なオプションです:", "unknown option:", a);
        } else {
            if (npos >= 4)
                arg_error("引数の個数が正しくありません。", "wrong number of arguments.", NULL);
            pos[npos++] = a;
        }
    }
    if (npos != 4)
        arg_error("引数の個数が正しくありません。", "wrong number of arguments.", NULL);

    uint64_t threads, s, e, max_prime;
    if (!parse_u64(pos[0], &threads) || threads < 1 || threads > MAX_THREADS)
        arg_error("スレッド数は 1 以上 999 以下の整数で指定してください:",
                  "threads must be an integer in [1, 999]:", pos[0]);
    if (!parse_num(pos[1], &s) || s < N_MIN)
        arg_error("n は 10^9 以上 2^64-1 以下の整数 (または 1e15 のような指数形式) で指定してください:",
                  "n must be an integer in [10^9, 2^64-1] (or in a form like 1e15):", pos[1]);
    if (!parse_num(pos[2], &e))
        arg_error("m は 2^64-1 以下の整数 (または 1e15 のような指数形式) で指定してください:",
                  "m must be an integer <= 2^64-1 (or in a form like 1e15):", pos[2]);
    if (!(s < e))
        arg_error("n < m となるように指定してください。", "n must be less than m.", NULL);
    const uint64_t m_arg = e;
    e = m_arg - 1;                      /* n <= x < m */
    if (!parse_u64(pos[3], &max_prime) || max_prime < MAX_PRIME_MIN || max_prime > MAX_PRIME_LIMIT)
        arg_error("max_prime は 101 以上 65536 以下の整数で指定してください:",
                  "max_prime must be an integer in [101, 65536]:", pos[3]);
    if (max_prime != LIM_MAX_PRIME)
        arg_error("max_prime は 3733 のみ指定できます:",
                  "only max_prime = 3733 is accepted:", pos[3]);

    /* GPU の確認 (ファイルを作る前) */
    int ngpu = gpu_count();
    if (ngpu <= 0) {
        if (is_japanese())
            fprintf(stderr, "%s: エラー: 使用できる GPU がありません: %s\n", PROGRAM_NAME,
                    ngpu < 0 ? gpu_error(NULL) : "0 devices");
        else
            fprintf(stderr, "%s: error: no usable GPU: %s\n", PROGRAM_NAME,
                    ngpu < 0 ? gpu_error(NULL) : "0 devices");
        return EXIT_FAILURE;
    }

    int fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        if (errno == EEXIST) {
            if (is_japanese())
                fprintf(stderr, "%s: エラー: %s が既に存在します。削除するか別のディレクトリで実行してください。\n",
                        PROGRAM_NAME, LOG_FILE);
            else
                fprintf(stderr, "%s: error: %s already exists. Remove it or run in another directory.\n",
                        PROGRAM_NAME, LOG_FILE);
        } else {
            fprintf(stderr, "%s: %s: %s\n", PROGRAM_NAME, LOG_FILE, strerror(errno));
        }
        return EXIT_FAILURE;
    }
    FILE *logfp = fdopen(fd, "w");
    if (logfp == NULL) {
        fprintf(stderr, "%s: %s: %s\n", PROGRAM_NAME, LOG_FILE, strerror(errno));
        return EXIT_FAILURE;
    }

    struct thread_arg *ta = calloc(threads, sizeof(*ta));
    if (ta == NULL) {
        fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
        return EXIT_FAILURE;
    }
    for (uint64_t k = 0; k < threads; k++) {
        char name[32];
        snprintf(name, sizeof(name), DAT_FILE_FMT, (int)(k + 1));
        ta[k].id = (int)(k + 1);
        ta[k].dev = (int)(k % (uint64_t)ngpu);
        ta[k].out = fopen(name, "w");
        if (ta[k].out == NULL) {
            fprintf(stderr, "%s: %s: %s\n", PROGRAM_NAME, name, strerror(errno));
            return EXIT_FAILURE;
        }
        setvbuf(ta[k].out, NULL, _IOFBF, 1 << 20);
    }

    double t0 = now_sec();
    char tbuf[64];
    time_str(tbuf, sizeof(tbuf));
    fprintf(logfp, "# %s multi thread, method: GPU segmented sieve (uint8, shared memory)\n", PROGRAM_NAME);
    fprintf(logfp, "# start: %s\n", tbuf);
    fprintf(logfp, "# output: %s\n", g_factor_output
            ? "factors (-f): x:p1,...,pn.  or  x:.  if a factor > max_prime remains"
            : "candidates only: x:.  (factor them later)");
    fprintf(logfp, "# threads=%llu n=%llu m=%llu max_prime=%llu  (sieve range: %llu <= x <= %llu)\n",
            (unsigned long long)threads, (unsigned long long)s,
            (unsigned long long)m_arg, (unsigned long long)max_prime,
            (unsigned long long)s, (unsigned long long)e);
    int sm0 = 0;
    for (int d = 0; d < ngpu; d++) {
        char name[256];
        int sm, major, minor;
        size_t mem;
        if (gpu_info(d, name, sizeof(name), &sm, &major, &minor, &mem) != 0) {
            fprintf(stderr, "%s: GPU %d: %s\n", PROGRAM_NAME, d, gpu_error(NULL));
            return EXIT_FAILURE;
        }
        if (d == 0)
            sm0 = sm;
        fprintf(logfp, "# GPU %d: %s  SMs=%d  compute capability=%d.%d  memory=%.1f GiB\n",
                d, name, sm, major, minor, (double)mem / (1024.0 * 1024.0 * 1024.0));
    }

    /* 表の準備 */
    size_t np;
    uint32_t *primes = make_primes_1mod4((uint32_t)max_prime, &np);
    struct tables tab;
    memset(&tab, 0, sizeof(tab));
    build_roots(&tab, primes, np);
    build_tasks(&tab);                    /* [ClaudeCode加筆] (改良版3) */
    build_pattern(&tab, primes);
    build_pattern2(&tab, primes);
#if GPU_SUBTRACT
    sub_threshold(primes);                /* [ClaudeCode加筆] */
#endif
    g_primes = primes;
    g_np = np;
    g_nmax = xmalloc(np * sizeof(int));
    for (size_t i = 0; i < np; i++) {
        uint64_t p = primes[i], m = p;
        int n = 1;
        while (m <= UINT64_MAX / p) {
            m *= p;
            n++;
        }
        g_nmax[i] = n;
    }
    for (uint32_t p = 2; p <= LIM_MAX_PRIME; p++)
        g_logtab[p] = (float)log((double)p);

    /* ユニットの大きさ: GPU 0 の SM 数に合わせる。範囲が狭い場合はスレッド数で分ける */
    struct shared_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.s = s;
    ctx.e = e;
    ctx.tab = &tab;
    ctx.ngpu = ngpu;
    ctx.logfp = logfp;
    ctx.nseg_total = (e - s) / GPU_GSEG + 1;
    uint64_t unit = (uint64_t)sm0 * GPU_BLOCKS_PER_SM * GPU_WAVES * GPU_SPB;
    uint64_t per_thread = (ctx.nseg_total + threads - 1) / threads;
    if (unit > per_thread)
        unit = per_thread;
    if (unit < 1)
        unit = 1;
    ctx.unit_seg = unit;
    ctx.nunits = (ctx.nseg_total + unit - 1) / unit;
    uint64_t cap = unit * GPU_GSEG / 256;  /* 候補の割合は 1/256 よりずっと小さい (n >= 10^9) */
    if (cap < 65536)
        cap = 65536;
    ctx.cap = (uint32_t)cap;
    atomic_init(&ctx.next_unit, 0);
    atomic_init(&ctx.done_units, 0);
    pthread_mutex_init(&ctx.mtx, NULL);
    pthread_cond_init(&ctx.cond, NULL);

    fprintf(logfp, "# primes(p=1 mod 4)=%zu  root cells(p^n<2^64)=%llu  roots used=%u (small p^n<%u: %u, large: %u)\n",
            np, (unsigned long long)tab.total_cells, tab.g.nsmall + tab.g.nlarge,
            (unsigned)GPU_GSEG, tab.g.nsmall, tab.g.nlarge);
    fprintf(logfp, "# GPU segment=%u  threads/block=%u  blocks/SM=%u  segments/block<=%u  pattern primes=2,5^2,13,17,29%s  slot=uint8\n",
            (unsigned)GPU_GSEG, (unsigned)GPU_NT, (unsigned)GPU_BLOCKS_PER_SM, (unsigned)GPU_SPB,
            GPU_PAT2 == 0 ? "" : GPU_PAT2 == 1 ? " + 37" : GPU_PAT2 == 2 ? " + 37,41" : " + 37,41,53");
#if GPU_SUBTRACT
    /* 引いていく実装 (試作) [ClaudeCode加筆] */
    fprintf(logfp, "# subtract sieve: d=%.0f  remaining <= %u (bias %d, margin %d, ceil)\n",
            exp(g_sub_logd), g_sub_th, GPU_SUB_BIAS, GPU_SUB_MARGIN);
#endif
    /* 調整用マクロの値とカーネルの資源 (2026-12-13 改良版) [ClaudeCode加筆] */
    {
        int abps = 0, regs = 0, lbytes = 0;
        if (gpu_kernel_info(0, &abps, &regs, &lbytes) != 0) {
            fprintf(stderr, "%s: GPU 0: %s\n", PROGRAM_NAME, gpu_error(NULL));
            return EXIT_FAILURE;
        }
        fprintf(logfp, "# tune: GPU_GSEG_BITS=%d GPU_NT=%d GPU_BLOCKS_PER_SM=%d GPU_WAVES=%d GPU_SPB=%d GPU_KL=%d GPU_PAT2=%d GPU_TASK_HITS=%d GPU_SMALL_UNROLL=%d GPU_SCAN_HIBIT=%d GPU_FUSE_SCAN=%d GPU_FUSE_CHUNK=%d GPU_SUBTRACT=%d",
                GPU_GSEG_BITS, GPU_NT, GPU_BLOCKS_PER_SM, GPU_WAVES, GPU_SPB, (int)GPU_KL, GPU_PAT2, GPU_TASK_HITS,
                GPU_SMALL_UNROLL, GPU_SCAN_HIBIT, GPU_FUSE_SCAN, GPU_FUSE_CHUNK, GPU_SUBTRACT);
        if (GPU_TASK_HITS > 0)            /* 均等な割り当て (改良版3) [ClaudeCode加筆] */
            fprintf(logfp, "  small-root tasks=%u  tasks/thread=%u  hits/thread max=%.1f mean=%.1f\n",
                    tab.ntasks, tab.g.ntk, tab.tk_max, tab.tk_mean);
        else
            fprintf(logfp, " GPU_MID=%d  warp roots (p^n<%d)=%u  thread roots=%u\n",
                    GPU_MID, GPU_MID, tab.g.nsw, tab.g.nsmall - tab.g.nsw);
        fprintf(logfp, "# kernel: active blocks/SM=%d  registers/thread=%d  local memory=%d bytes  shared memory/block=%u bytes\n",
                abps, regs, lbytes, (unsigned)GPU_SMEM_BYTES);
    }
    fprintf(logfp, "# unit size=%llu  units=%llu  candidate buffer=%u  init=%.3fs\n",
            (unsigned long long)(ctx.unit_seg * GPU_GSEG), (unsigned long long)ctx.nunits,
            ctx.cap, now_sec() - t0);
    fflush(logfp);

    double t1 = now_sec();
    for (uint64_t k = 0; k < threads; k++) {
        ta[k].ctx = &ctx;
        int rc = pthread_create(&ta[k].th, NULL, worker, &ta[k]);
        if (rc != 0) {
            fprintf(stderr, "%s: pthread_create: %s\n", PROGRAM_NAME, strerror(rc));
            return EXIT_FAILURE;
        }
    }

    /* 進捗 (PROGRESS_SEC 秒ごと) */
    pthread_mutex_lock(&ctx.mtx);
    while (ctx.finished < threads) {
        struct timespec dl;
        clock_gettime(CLOCK_REALTIME, &dl);
        dl.tv_sec += (time_t)PROGRESS_SEC;
        int rc = 0;
        while (ctx.finished < threads && rc != ETIMEDOUT)
            rc = pthread_cond_timedwait(&ctx.cond, &ctx.mtx, &dl);
        if (ctx.finished >= threads)
            break;
        uint64_t d = atomic_load(&ctx.done_units);
        double el = now_sec() - t1;
        double eta = (d > 0) ? el * (double)(ctx.nunits - d) / (double)d : 0.0;
        time_str(tbuf, sizeof(tbuf));
        fprintf(logfp, "# progress: %s  units %llu/%llu (%.2f%%)  elapsed=%.0fs  remaining=%.0fs\n",
                tbuf, (unsigned long long)d, (unsigned long long)ctx.nunits,
                100.0 * (double)d / (double)ctx.nunits, el, eta);
        fflush(logfp);
    }
    pthread_mutex_unlock(&ctx.mtx);

    struct stats tot;
    memset(&tot, 0, sizeof(tot));
    int io_error = 0;
    for (uint64_t k = 0; k < threads; k++) {
        pthread_join(ta[k].th, NULL);
        if (ferror(ta[k].out) || fclose(ta[k].out) != 0) {
            fprintf(logfp, "# error: writing out%03d.dat failed: %s\n", ta[k].id, strerror(errno));
            io_error = 1;
        }
        if (g_factor_output)
            fprintf(logfp, "# thread %d (GPU %d): units=%llu  output=%llu  complete=%llu  with cofactor=%llu  time=%.3fs\n",
                    ta[k].id, ta[k].dev, (unsigned long long)ta[k].nunits,
                    (unsigned long long)ta[k].st.n_out, (unsigned long long)ta[k].st.n_complete,
                    (unsigned long long)(ta[k].st.n_out - ta[k].st.n_complete), ta[k].sec);
        else
            fprintf(logfp, "# thread %d (GPU %d): units=%llu  output=%llu (x:., not factored)  time=%.3fs\n",
                    ta[k].id, ta[k].dev, (unsigned long long)ta[k].nunits,
                    (unsigned long long)ta[k].st.n_out, ta[k].sec);
        tot.n_cand += ta[k].st.n_cand;
        tot.n_out += ta[k].st.n_out;
        tot.n_complete += ta[k].st.n_complete;
    }
    double t2 = now_sec();
    fprintf(logfp, "# total: coarse candidates=%llu", (unsigned long long)tot.n_cand);
    if (g_factor_output)
        fprintf(logfp, "  output=%llu  complete=%llu  with cofactor=%llu\n",
                (unsigned long long)tot.n_out, (unsigned long long)tot.n_complete,
                (unsigned long long)(tot.n_out - tot.n_complete));
    else
        fprintf(logfp, "  output=%llu (x:., not factored)\n", (unsigned long long)tot.n_out);
    double sieve_sec = t2 - t1;
    fprintf(logfp, "# speed: %.3e x/s\n",
            sieve_sec > 0 ? (double)(e - s + 1) / sieve_sec : 0.0);
    time_str(tbuf, sizeof(tbuf));
    fprintf(logfp, "# end: %s\n", tbuf);
    fprintf(logfp, "# time: init=%.3fs sieve=%.3fs total=%.3fs\n", t1 - t0, t2 - t1, t2 - t0);
    if (!io_error)
        fprintf(logfp, "%s\n", EXIT_STATUS_LINE);
    if (ferror(logfp) | (fclose(logfp) != 0)) {
        fprintf(stderr, "%s: %s: write error\n", PROGRAM_NAME, LOG_FILE);
        return EXIT_FAILURE;
    }
    if (io_error)
        return EXIT_FAILURE;

    free(tab.sm_m);
    free(tab.sm_t);
    free(tab.sm_r);                       /* [ClaudeCode加筆] */
    free(tab.sm_add);
    free(tab.lg_m);
    free(tab.lg_t);
    free(tab.lg_add);
    free(tab.pat4);
    free(tab.pat2_4);
    free(tab.tk);                         /* [ClaudeCode加筆] */
    free(g_nmax);
    free(primes);
    free(ta);
    return EXIT_SUCCESS;
}
