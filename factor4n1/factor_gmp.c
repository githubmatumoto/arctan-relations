/*
 * factor_gmp.c : GMP ライブラリによる素因数分解バックエンド
 *                [ClaudeCode加筆]
 *
 * アルゴリズム:
 *   N = x^2 + u^2 (gcd(x,u)=1) の素因数は 2 と 4 で割って 1 余る素数
 *   だけなので、試し割りにはそれらの素数の表 (g_primes) を使う。
 *   1. 素数表による試し割り
 *      - max_prime が TRIAL_ONLY_MAX 以下: 表は max_prime 以下の素数。
 *        試し割りだけで判定し、割り切れずに残った部分があれば
 *        max_prime より大きい素因数を持つので出力しない。
 *      - それ以外 (制限なし、または大きい max_prime):
 *        表は SMALL_TRIAL 以下の素数。
 *   2. 残りが素数 (mpz_probab_prime_p) ならそのまま採用
 *   3. 合成数なら Pollard rho 法 (Brent の改良版) で分割し再帰
 *   max_prime より大きい素因数が見つかった時点で打ち切る。
 *   最後に素因数を昇順ソートして文字列にする。
 *
 * GMP は関数単位でスレッドセーフなので、スレッドごとの
 * 初期化は不要 (fb_thread_* は何もしない)。
 *
 * Copyright (C) 2026 松元隆二 (MATSUMOTO Ryuji) <matsumoto.ryuji959(AT)mail.kyutech.jp>
 * SPDX-License-Identifier: GPL-2.0-or-later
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
 * with this program; if not, see <https://www.gnu.org/licenses/>.
 *
 * last updated : 2026年12月09日 (JST)
 */
#include <stdio.h>   /* gmp.h の入出力関数のため gmp.h より先に必要 */
#include <stdlib.h>
#include <string.h>
#include <gmp.h>
#include "factor.h"

/* 制限なし (または大きい max_prime) のときの試し割りの上限 [ClaudeCode加筆] */
#define SMALL_TRIAL     10000UL
/* max_prime がこれ以下なら試し割りだけで判定する [ClaudeCode加筆] */
#define TRIAL_ONLY_MAX  (1UL << 20)
/* 素数判定の繰り返し回数 [ClaudeCode加筆] */
#define PRIME_REPS    25
/* Brent 法で gcd をまとめて取る間隔 [ClaudeCode加筆] */
#define RHO_BATCH     128UL

/* 素因数のリスト (可変長) [ClaudeCode加筆] */
typedef struct {
    mpz_t *p;
    size_t n;
    size_t cap;
} plist_t;

/*
 * 試し割り用の素数表 (2 と 4 で割って 1 余る素数、昇順) [ClaudeCode加筆]
 * fb_global_init で作成し、以後は全スレッドから読み取りのみ。
 */
static unsigned long *g_primes = NULL;
static size_t         g_nprimes = 0;
static unsigned long  g_bound = 0;       /* 表に含めた素数の上限 */
static int            g_trial_only = 0;  /* 試し割りだけで判定するか */

/* スレッドごとの状態 (GMP では不要だがIFを揃えるため) [ClaudeCode加筆] */
struct fb_thread {
    int dummy;
};

const char *fb_name(void)
{
    return "gmp";
}

/*
 * gmp版は m の最大値を 2^64-1 とする。
 * (Pollard rho のみのため、これより大きいと実用的な速度で
 *  分解できない) [ClaudeCode加筆]
 * ただし max_prime が 1〜TRIAL_ONLY_MAX なら試し割りだけで判定するので、
 * x が大きくても速度はほぼ変わらず、上限を設けない。 [ClaudeCode加筆]
 */
int fb_max_m(mpz_t lim, unsigned long max_prime)
{
    if (max_prime != 0 && max_prime <= TRIAL_ONLY_MAX)
        return 0;
    mpz_ui_pow_ui(lim, 2, 64);
    mpz_sub_ui(lim, lim, 1);
    return 1;
}

/*
 * 素数表を作る (エラトステネスのふるい) [ClaudeCode加筆]
 * max_prime が TRIAL_ONLY_MAX 以下なら max_prime まで、
 * それ以外は SMALL_TRIAL までの、2 と 4k+1 型の素数を集める。
 */
int fb_global_init(unsigned long max_prime)
{
    unsigned char *comp;
    unsigned long i, j;

    g_trial_only = (max_prime != 0 && max_prime <= TRIAL_ONLY_MAX);
    g_bound = g_trial_only ? max_prime : SMALL_TRIAL;

    comp = calloc(g_bound + 1, 1);
    g_primes = malloc((g_bound / 2 + 2) * sizeof(unsigned long));
    if (comp == NULL || g_primes == NULL) {
        free(comp);
        return -1;
    }
    g_nprimes = 0;
    for (i = 2; i <= g_bound; i++) {
        if (comp[i])
            continue;
        if (i == 2 || i % 4 == 1)
            g_primes[g_nprimes++] = i;
        for (j = i * i; j <= g_bound; j += i)
            comp[j] = 1;
    }
    free(comp);
    return 0;
}

int fb_trial_only(void)
{
    return g_trial_only;
}

void fb_global_end(void)
{
    free(g_primes);
    g_primes = NULL;
    g_nprimes = 0;
}

fb_thread_t *fb_thread_alloc(void)
{
    return calloc(1, sizeof(fb_thread_t));
}

void fb_thread_free(fb_thread_t *th)
{
    free(th);
}

void fb_thread_start(fb_thread_t *th)
{
    (void)th;
}

void fb_thread_close(fb_thread_t *th)
{
    (void)th;
}

/* リストに素因数を追加 [ClaudeCode加筆] */
static void plist_push(plist_t *l, const mpz_t v)
{
    if (l->n == l->cap) {
        size_t nc = l->cap ? l->cap * 2 : 16;
        mpz_t *np = realloc(l->p, nc * sizeof(mpz_t));
        if (np == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(EXIT_FAILURE);
        }
        l->p = np;
        l->cap = nc;
    }
    mpz_init_set(l->p[l->n], v);
    l->n++;
}

static void plist_push_ui(plist_t *l, unsigned long v)
{
    mpz_t t;
    mpz_init_set_ui(t, v);
    plist_push(l, t);
    mpz_clear(t);
}

static void plist_clear(plist_t *l)
{
    size_t i;
    for (i = 0; i < l->n; i++)
        mpz_clear(l->p[i]);
    free(l->p);
    l->p = NULL;
    l->n = l->cap = 0;
}

static int cmp_mpz(const void *a, const void *b)
{
    return mpz_cmp(*(const mpz_t *)a, *(const mpz_t *)b);
}

/*
 * Pollard rho (Brent 版): n の非自明な約数を d に入れる。
 * f(y) = y^2 + c mod n。失敗時 (d == n) は 0 を返す。
 * [ClaudeCode加筆]
 */
static int rho_brent(mpz_t d, const mpz_t n, unsigned long c)
{
    mpz_t x, y, ys, q, t;
    unsigned long r = 1, k, i, lim;
    int ok;

    mpz_inits(x, y, ys, q, t, NULL);
    mpz_set_ui(y, 2);
    mpz_set_ui(q, 1);
    mpz_set_ui(d, 1);

    do {
        mpz_set(x, y);
        for (i = 0; i < r; i++) {
            mpz_mul(y, y, y);
            mpz_add_ui(y, y, c);
            mpz_mod(y, y, n);
        }
        k = 0;
        do {
            mpz_set(ys, y);
            lim = (RHO_BATCH < r - k) ? RHO_BATCH : r - k;
            for (i = 0; i < lim; i++) {
                mpz_mul(y, y, y);
                mpz_add_ui(y, y, c);
                mpz_mod(y, y, n);
                mpz_sub(t, x, y);
                mpz_abs(t, t);
                mpz_mul(q, q, t);
                mpz_mod(q, q, n);
            }
            mpz_gcd(d, q, n);
            k += RHO_BATCH;
        } while (k < r && mpz_cmp_ui(d, 1) == 0);
        r *= 2;
    } while (mpz_cmp_ui(d, 1) == 0);

    /* まとめて gcd を取ったせいで n になった場合は1歩ずつ戻る */
    if (mpz_cmp(d, n) == 0) {
        do {
            mpz_mul(ys, ys, ys);
            mpz_add_ui(ys, ys, c);
            mpz_mod(ys, ys, n);
            mpz_sub(t, x, ys);
            mpz_abs(t, t);
            mpz_gcd(d, t, n);
        } while (mpz_cmp_ui(d, 1) == 0);
    }
    ok = (mpz_cmp(d, n) != 0);
    mpz_clears(x, y, ys, q, t, NULL);
    return ok;
}

/*
 * 試し割り済み (小さい素因数を持たない) n を再帰的に分解する。
 * max_prime != 0 で max_prime より大きい素因数が見つかったら
 * その時点で打ち切って 0 を返す。すべて max_prime 以下なら 1。
 * [ClaudeCode加筆]
 */
static int factor_rec(const mpz_t n, plist_t *out, unsigned long max_prime)
{
    mpz_t d, e;
    unsigned long c;
    int ok;

    if (mpz_cmp_ui(n, 1) <= 0)
        return 1;
    if (mpz_probab_prime_p(n, PRIME_REPS) > 0) {
        if (max_prime != 0 && mpz_cmp_ui(n, max_prime) > 0)
            return 0;
        plist_push(out, n);
        return 1;
    }
    mpz_inits(d, e, NULL);
    for (c = 1; ; c++) {
        if (rho_brent(d, n, c))
            break;
    }
    mpz_divexact(e, n, d);
    ok = factor_rec(d, out, max_prime) && factor_rec(e, out, max_prime);
    mpz_clears(d, e, NULL);
    return ok;
}

/*
 * n の素因数を out に入れる (n は破壊される) [ClaudeCode加筆]
 * 戻り値: すべての素因数が max_prime 以下 (または max_prime == 0) なら 1。
 *         max_prime より大きい素因数があれば 0 (out の内容は不完全)。
 */
static int factor_all(mpz_t n, plist_t *out, unsigned long max_prime)
{
    size_t i;
    unsigned long p;

    for (i = 0; i < g_nprimes; i++) {
        p = g_primes[i];
        /*
         * n の素因数はすべて 2 か 4k+1 型で、p 未満のものは割り終えて
         * いるので、n < p^2 なら n は 1 か素数
         */
        if (mpz_cmp_ui(n, p * p) < 0) {
            if (mpz_cmp_ui(n, 1) == 0)
                return 1;
            if (max_prime != 0 && mpz_cmp_ui(n, max_prime) > 0)
                return 0;
            plist_push(out, n);
            return 1;
        }
        while (mpz_divisible_ui_p(n, p)) {
            mpz_divexact_ui(n, n, p);
            plist_push_ui(out, p);
        }
    }
    if (mpz_cmp_ui(n, 1) == 0)
        return 1;
    /* ここに来たら n の素因数はすべて g_bound より大きい */
    if (g_trial_only)
        return 0;   /* g_bound = max_prime なので条件を満たさない */
    /* 残りが g_bound^2 未満なら素数確定 */
    if (mpz_cmp_ui(n, g_bound * g_bound) < 0) {
        if (max_prime != 0 && mpz_cmp_ui(n, max_prime) > 0)
            return 0;
        plist_push(out, n);
        return 1;
    }
    return factor_rec(n, out, max_prime);
}

char *fb_factor_str(const mpz_t N, unsigned long max_prime)
{
    mpz_t n;
    plist_t l = { NULL, 0, 0 };
    size_t i, len = 1, pos = 0;
    char *buf = NULL;

    mpz_init_set(n, N);   /* factor_all が破壊するのでコピー */
    if (factor_all(n, &l, max_prime)) {
        qsort(l.p, l.n, sizeof(mpz_t), cmp_mpz);
        for (i = 0; i < l.n; i++)
            len += mpz_sizeinbase(l.p[i], 10) + 1;
        buf = malloc(len);
        if (buf == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(EXIT_FAILURE);
        }
        buf[0] = '\0';
        for (i = 0; i < l.n; i++) {
            if (i > 0)
                buf[pos++] = ',';
            mpz_get_str(buf + pos, 10, l.p[i]);
            pos += strlen(buf + pos);
        }
    }
    plist_clear(&l);
    mpz_clear(n);
    return buf;
}
