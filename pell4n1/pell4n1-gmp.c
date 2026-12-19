/*
 * pell4n1-gmp.c -- x^2+1 の素因数が 2 と 4n+1 型素数だけになる x を
 *                  Størmer の方法で探索する (GMP 版, マルチスレッド)
 *
 * 手法 (https://tsujimotter.hatenablog.com/entry/Machin-like-formula-and-pell-equations):
 *   x^2+1 = 2^{e_0} Π p_i^{e_i} とし, e_i = m_i + 2 n_i
 *   (e_i 奇数 -> m_i=1, e_i>0 偶数 -> m_i=2, e_i=0 -> m_i=0) と分けると
 *   D = 2^{m_0} Π p_i^{m_i}, y = 2^{n_0} Π p_i^{n_i} で x^2 - D y^2 = -1。
 *   y の素因数はすべて D を割るので Størmer の定理より (x,y) は最小解。
 *   よって D を全部列挙して √D の連分数から最小解を求めればよい。
 *
 * [ClaudeCode加筆] このファイルは全体を ClaudeCode が作成した。
 *
 * last updated : 2026年12月17日 (JST)
 *
 * Copyright (C) 2026 The pell4n1 authors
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
#include <stdio.h> /* gmp.h より前に必要 (mpz_out_str) */
#include <gmp.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"

#if GMP_LIMB_BITS != 64
#error "64bit limb の GMP を前提としている (Ubuntu amd64/arm64)"
#endif

#define PROG "pell4n1-gmp" PROG_SUFFIX /* [ClaudeCode加筆] 再スタート版は pell4n1-gmp_re */

/* [ClaudeCode加筆] 連分数計算の結果 */
enum { RES_EVEN, RES_ODD, RES_CUT };

/* [ClaudeCode加筆] 探索の状態 */
typedef struct {
    const params_t      *prm;
    const unsigned long *primes;
    size_t               k;
    unsigned char       *m_of; /* m_of[j]: 現在の D における primes[j] の指数 (0,1,2) */
    int                  m2;   /* 現在の D における 2 の指数 (0,1) */
    const int           *idx;  /* 現在の組合せ */
    int                  r;    /* 組合せの個数 */
    mpz_t D, a0, P, Q, a, Pn, Qn, t, A, Am, B, Bm, x, y; /* [ClaudeCode加筆] A,Am,B,Bm: 収束分数 A_k, A_{k-1}, B_k, B_{k-1} */
    strbuf_t sb;
    stats_t  st;
    FILE    *out; /* [ClaudeCode加筆] 結果の出力先 (子スレッドの out00N.dat) */
} ctx_t;

/* [ClaudeCode加筆] mpz (D < 2^128) を u128 に変換 */
static u128 mpz_to_u128(const mpz_t z)
{
    u128 v = (u128)mpz_getlimbn(z, 0);
    if (mpz_size(z) > 1)
        v |= (u128)mpz_getlimbn(z, 1) << 64;
    return v;
}

/* [ClaudeCode加筆] 収束分数 A_k/B_k の初期化: A_{-1}=1, A_0=a0, B_{-1}=0, B_0=1
 * (素数の p と区別するため, 収束分数は A_k/B_k と書く) */
static void conv_init(ctx_t *c)
{
    mpz_set_ui(c->Am, 1);
    mpz_set(c->A, c->a0);
    mpz_set_ui(c->Bm, 0);
    mpz_set_ui(c->B, 1);
}

/* [ClaudeCode加筆] 奇周期 L=2h+1 のとき半周期の収束分数から最小解
 *   x = A_h B_h + A_{h-1} B_{h-1},  y = B_h^2 + B_{h-1}^2               */
static void conv_finish(ctx_t *c)
{
    mpz_mul(c->x, c->A, c->B);
    mpz_addmul(c->x, c->Am, c->Bm);
    mpz_mul(c->y, c->B, c->B);
    mpz_addmul(c->y, c->Bm, c->Bm);
}

/* [ClaudeCode加筆] D < 2^126 用: P,Q,a は 64bit, 収束分数のみ多倍長。
 *   want_conv=0: 周期の偶奇と長さだけ調べる (max_len で打ち切り)
 *   want_conv=1: 収束分数を計算し, 奇周期なら x,y を求める              */
static int cf_fast(ctx_t *c, int want_conv, uint64_t *L)
{
    cfu_t cf;
    cfu_init(&cf, mpz_to_u128(c->D), mpz_get_ui(c->a0));
    if (want_conv)
        conv_init(c);
    unsigned long max_len = c->prm->max_len;
    int s;
    for (;;) {
        s = cfu_step(&cf);
        if (s == CF_EVEN) {
            *L = 2 * cf.k;
            break;
        }
        if (s == CF_ODD) {
            *L = 2 * cf.k + 1;
            break;
        }
        if (want_conv) {
            /* [ClaudeCode加筆] A_k = a_k A_{k-1} + A_{k-2}, B_k も同様 */
            mpz_addmul_ui(c->Am, c->A, cf.a);
            mpz_swap(c->A, c->Am);
            mpz_addmul_ui(c->Bm, c->B, cf.a);
            mpz_swap(c->B, c->Bm);
        } else if (max_len && 2 * cf.k > max_len) {
            *L = 2 * cf.k; /* 周期はこれ以上 */
            return RES_CUT;
        }
    }
    if (!want_conv && max_len && *L > max_len)
        return RES_CUT;
    if (want_conv && s == CF_ODD)
        conv_finish(c);
    return s == CF_EVEN ? RES_EVEN : RES_ODD;
}

/* [ClaudeCode加筆] D >= 2^126 用: すべて多倍長で計算 (処理内容は cf_fast と同じ) */
static int cf_big(ctx_t *c, int want_conv, uint64_t *L)
{
    unsigned long max_len = c->prm->max_len;
    uint64_t      k = 0;
    int           s;
    mpz_set_ui(c->P, 0);
    mpz_set_ui(c->Q, 1);
    mpz_set(c->a, c->a0);
    if (want_conv)
        conv_init(c);
    for (;;) {
        mpz_mul(c->Pn, c->a, c->Q);
        mpz_sub(c->Pn, c->Pn, c->P);
        mpz_mul(c->Qn, c->Pn, c->Pn);
        mpz_sub(c->Qn, c->D, c->Qn);
        mpz_divexact(c->Qn, c->Qn, c->Q);
        if (mpz_cmp(c->Pn, c->P) == 0) {
            s = CF_EVEN;
            *L = 2 * k;
            break;
        }
        if (mpz_cmp(c->Qn, c->Q) == 0) {
            s = CF_ODD;
            *L = 2 * k + 1;
            break;
        }
        mpz_swap(c->P, c->Pn);
        mpz_swap(c->Q, c->Qn);
        mpz_add(c->t, c->a0, c->P);
        mpz_fdiv_q(c->a, c->t, c->Q);
        k++;
        if (want_conv) {
            mpz_addmul(c->Am, c->A, c->a);
            mpz_swap(c->A, c->Am);
            mpz_addmul(c->Bm, c->B, c->a);
            mpz_swap(c->B, c->Bm);
        } else if (max_len && 2 * k > max_len) {
            *L = 2 * k;
            return RES_CUT;
        }
    }
    if (!want_conv && max_len && *L > max_len)
        return RES_CUT;
    if (want_conv && s == CF_ODD)
        conv_finish(c);
    return s == CF_EVEN ? RES_EVEN : RES_ODD;
}

/* [ClaudeCode加筆] 素因数を 1 個出力 (コンマ区切り) */
static void emit(strbuf_t *b, int *first, unsigned long p, unsigned long times)
{
    for (unsigned long i = 0; i < times; i++) {
        if (!*first)
            sb_putc(b, ',');
        *first = 0;
        sb_putul(b, p);
    }
}

/* [ClaudeCode加筆] -q 用: y が組合せ S の素数 (と 2) 以外の素因数を持てば 1。
 *   x^2+1 = D y^2 で D の素因数は S と 2 だけなので, y が S と 2 だけで割り切れれば
 *   x^2+1 の素因数はすべて組合せの素数 (このとき D は x の正規な D で, 解は最小解)。
 *   R 付き (max_prime を超える素因数あり) の場合も 1 になる。                  */
static int has_foreign_prime(ctx_t *c)
{
    mpz_set(c->t, c->y);
    if (mpz_sgn(c->t) == 0)
        return 1;
    mpz_tdiv_q_2exp(c->t, c->t, mpz_scan1(c->t, 0));
    for (int i = 0; i < c->r && mpz_cmp_ui(c->t, 1) != 0; i++) {
        unsigned long p = c->primes[c->idx[i]];
        while (mpz_divisible_ui_p(c->t, p))
            mpz_divexact_ui(c->t, c->t, p);
    }
    return mpz_cmp_ui(c->t, 1) != 0;
}

/* [ClaudeCode加筆] x^2+1 = D y^2 の素因数を昇順に出力。
 *   D の分は m_of / m2 から, y^2 の分は y を max_prime 以下の
 *   4n+1 型素数で割って求める。割り切れずに残れば R を付ける。          */
/* [ClaudeCode加筆] 戻り値: R を付けたら 1 (-q で出力しなかった場合も 1) */
static int output_solution(ctx_t *c)
{
    strbuf_t *b = &c->sb;
    int       first = 1;
    if (c->prm->quiet && has_foreign_prime(c)) { /* [ClaudeCode加筆] -q */
        c->st.hidden++;
        return 1;
    }
    sb_reset(b);
    char *xs = mpz_get_str(NULL, 10, c->x);
    sb_puts(b, xs);
    free(xs);
    sb_putc(b, ':');

    /* 2 (x^2+1 は 4 で割れないので y は奇数のはずだが念のため数える) */
    unsigned long v2 = 0;
    if (mpz_sgn(c->y) != 0) {
        v2 = mpz_scan1(c->y, 0);
        if (v2)
            mpz_tdiv_q_2exp(c->y, c->y, v2);
    }
    emit(b, &first, 2, (unsigned long)c->m2 + 2 * v2);

    long last_s = c->r > 0 ? c->idx[c->r - 1] : -1;
    for (size_t j = 0; j < c->k; j++) {
        int y_is_one = mpz_cmp_ui(c->y, 1) == 0;
        if (y_is_one && (long)j > last_s)
            break;
        unsigned long p = c->primes[j], v = 0;
        if (!y_is_one)
            while (mpz_divisible_ui_p(c->y, p)) {
                mpz_divexact_ui(c->y, c->y, p);
                v++;
            }
        emit(b, &first, p, (unsigned long)c->m_of[j] + 2 * v);
    }
    int has_r = mpz_cmp_ui(c->y, 1) > 0;
    if (has_r) {
        if (!first)
            sb_putc(b, ',');
        sb_putc(b, 'R');
        c->st.lines_r++;
    }
    sb_puts(b, ".\n");
    fputs(b->s, c->out); /* [ClaudeCode加筆] 子スレッドの .dat へ */
    c->st.lines++;
    return has_r;
}

/* [ClaudeCode加筆] 1 つの D を処理 */
static void process_D(ctx_t *c)
{
    uint64_t L = 0;
    int      fast = mpz_sizeinbase(c->D, 2) <= FAST_D_BITS;
    c->st.tested++;
    if (fast)
        c->st.fast++;
    mpz_sqrt(c->a0, c->D);

    /* 第 1 パス: 周期の偶奇だけを調べる (収束分数は計算しない) */
    int res = fast ? cf_fast(c, 0, &L) : cf_big(c, 0, &L);
    if (res == RES_CUT) {
        c->st.cut++; /* [ClaudeCode加筆] D ごとのログは出さず件数のみ数える */
        return;
    }
    if (L > c->st.maxL)
        c->st.maxL = L;
    if (res == RES_EVEN) {
        c->st.even++;
        return;
    }
    c->st.odd++;

    /* 第 2 パス: 奇周期のときだけ収束分数を計算して最小解を得る */
    if (fast)
        cf_fast(c, 1, &L);
    else
        cf_big(c, 1, &L);
    if (mpz_cmp_ui(c->x, 2) < 0) {
        c->st.small++;
        return;
    }
    /* [ClaudeCode加筆] R なしの解の最大周期を記録 (max_len の妥当性の目安)。
     * -q のときは出力した (正規な) 解だけを数える */
    if (!output_solution(c) && L > c->st.maxL_smooth)
        c->st.maxL_smooth = L;
}

/* [ClaudeCode加筆] 1 つの組合せ S (primes[idx[0..r-1]]) について 2^{r+1} 通りの D を処理。
 *   mask の bit0 が 2 の指数, bit(i+1) が primes[idx[i]] の指数 (0->1, 1->2)。 */
static void worker_comb(void *w, const int *idx, int r)
{
    ctx_t               *c = w;
    const unsigned long *primes = c->primes;
    c->idx = idx;
    c->r = r;
    unsigned long nmask = 1UL << (r + 1);
    for (unsigned long mask = 0; mask < nmask; mask++) {
        int all_sq = !(mask & 1);
        c->m2 = (int)(mask & 1);
        mpz_set_ui(c->D, c->m2 ? 2 : 1);
        for (int i = 0; i < r; i++) {
            int e = 1 + (int)((mask >> (i + 1)) & 1);
            c->m_of[idx[i]] = (unsigned char)e;
            mpz_mul_ui(c->D, c->D, primes[idx[i]]);
            if (e == 2)
                mpz_mul_ui(c->D, c->D, primes[idx[i]]);
            else
                all_sq = 0;
        }
        if (all_sq) /* D が平方数 -> x^2 - D y^2 = -1 は解なし */
            continue;
        process_D(c);
    }
    for (int i = 0; i < r; i++)
        c->m_of[idx[i]] = 0;
}

/* [ClaudeCode加筆] 子スレッド用の作業領域を作る */
static void *worker_new(const params_t *prm, const unsigned long *primes, size_t k, FILE *out)
{
    ctx_t *c = xmalloc(sizeof *c);
    memset(c, 0, sizeof *c);
    c->prm = prm;
    c->primes = primes;
    c->k = k;
    c->out = out;
    c->m_of = xmalloc(k ? k : 1);
    memset(c->m_of, 0, k ? k : 1);
    mpz_inits(c->D, c->a0, c->P, c->Q, c->a, c->Pn, c->Qn, c->t, c->A, c->Am, c->B, c->Bm,
              c->x, c->y, NULL);
    sb_init(&c->sb);
    return c;
}

/* [ClaudeCode加筆] 統計を返す */
static void worker_stats(void *w, stats_t *st)
{
    *st = ((ctx_t *)w)->st;
}

/* [ClaudeCode加筆] 作業領域を解放 */
static void worker_free(void *w)
{
    ctx_t *c = w;
    sb_free(&c->sb);
    mpz_clears(c->D, c->a0, c->P, c->Q, c->a, c->Pn, c->Qn, c->t, c->A, c->Am, c->B, c->Bm,
               c->x, c->y, NULL);
    free(c->m_of);
    free(c);
}

int main(int argc, char **argv)
{
    /* [ClaudeCode加筆] スレッド管理・出力は driver.c の run_multi() が行う */
    static char libinfo[64];
    snprintf(libinfo, sizeof libinfo, "GMP %s", gmp_version);
    engine_t e = {
        .prog = PROG,
        .libinfo = libinfo,
        .worker_new = worker_new,
        .worker_comb = worker_comb,
        .worker_stats = worker_stats,
        .worker_free = worker_free,
    };
    return run_multi(&e, argc, argv);
}
