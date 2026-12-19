/*
 * factor_pari.c : PARI/GP ライブラリによる素因数分解バックエンド
 *                 [ClaudeCode加筆]
 *
 * スレッド対応には TLS 版 libpari (libpari-gmp-tls) が必要。
 * 子スレッドは pari_thread_alloc / pari_thread_start で
 * 独自の PARI スタックを持つ。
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
#include <stdlib.h>
#include <string.h>
#include <pari/pari.h>
#include "factor.h"

/* 親スレッドの PARI スタックサイズ [ClaudeCode加筆] */
#define PARI_MAIN_STACK   (64UL * 1024 * 1024)
/* 子スレッドの PARI スタックサイズ [ClaudeCode加筆] */
#define PARI_THREAD_STACK (32UL * 1024 * 1024)
/*
 * PARI スタックの拡張上限 (大きな数で不足した場合に自動拡張)
 * 2^64 以上の x に対応するため追加 [ClaudeCode加筆]
 */
#define PARI_STACK_MAX    (1024UL * 1024 * 1024)
/*
 * max_prime がこれ以下なら試し割りだけで判定する (gmp版と同じ値)
 * [ClaudeCode加筆]
 */
#define TRIAL_ONLY_MAX    (1UL << 20)
/*
 * 事前計算する素数表の上限。Z_factor_limit(G, max_prime+1) の試し割りが
 * 素数表の範囲に収まるよう TRIAL_ONLY_MAX より少し大きくする [ClaudeCode加筆]
 */
#define PARI_MAXPRIME     (TRIAL_ONLY_MAX + 1024)

/*
 * max_prime が素数表の範囲内なら Z_factor_limit で試し割りだけ行う
 * (fb_global_init で設定) [ClaudeCode加筆]
 */
static int g_trial_only = 0;

/* スレッドごとの状態 [ClaudeCode加筆] */
struct fb_thread {
    struct pari_thread pth;
};

const char *fb_name(void)
{
    return "pari";
}

/* pari版は m の上限なし [ClaudeCode加筆] */
int fb_max_m(mpz_t lim, unsigned long max_prime)
{
    (void)lim;
    (void)max_prime;
    return 0;
}

int fb_global_init(unsigned long max_prime)
{
    /* max_prime 以下の素数がすべて素数表に入る場合は試し割りのみ */
    g_trial_only = (max_prime != 0 && max_prime <= TRIAL_ONLY_MAX);
    pari_init(PARI_MAIN_STACK, PARI_MAXPRIME);
    /* 不足時に PARI_STACK_MAX まで自動拡張させる */
    paristack_setsize(PARI_MAIN_STACK, PARI_STACK_MAX);
    return 0;
}

int fb_trial_only(void)
{
    return g_trial_only;
}

void fb_global_end(void)
{
    pari_close();
}

fb_thread_t *fb_thread_alloc(void)
{
    fb_thread_t *th = malloc(sizeof(*th));
    if (th == NULL)
        return NULL;
    /* 不足時に PARI_STACK_MAX まで自動拡張させる */
    pari_thread_valloc(&th->pth, PARI_THREAD_STACK, PARI_STACK_MAX, NULL);
    return th;
}

void fb_thread_free(fb_thread_t *th)
{
    if (th == NULL)
        return;
    pari_thread_free(&th->pth);
    free(th);
}

void fb_thread_start(fb_thread_t *th)
{
    if (th != NULL)
        (void)pari_thread_start(&th->pth);
}

void fb_thread_close(fb_thread_t *th)
{
    if (th != NULL)
        pari_thread_close();
}

/*
 * N を素因数分解して "p1,p2,...,pk" の文字列を返す。
 * max_prime より大きい素因数があれば NULL。 [ClaudeCode加筆]
 *
 * 試し割りのみのモードでは Z_factor_limit(G, max_prime+1) を使う。
 * これは max_prime 以下の素数で試し割りし、割り切れずに残った部分
 * (素因数はすべて max_prime より大きい) を最後の要素として返すので、
 * 最後の要素が max_prime 以下であることが条件を満たす必要十分条件。
 */
char *fb_factor_str(const mpz_t N, unsigned long max_prime)
{
    pari_sp av = avma;
    GEN G, F, P, E;
    long i, j, e, l;
    size_t len = 1, pos = 0;
    char *s10, *buf;

    /*
     * mpz -> GEN の変換は10進文字列経由で行う。
     * (分解の計算量に比べ変換コストは無視できる) [ClaudeCode加筆]
     */
    s10 = malloc(mpz_sizeinbase(N, 10) + 2);
    if (s10 == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    mpz_get_str(s10, 10, N);
    G = strtoi(s10);
    free(s10);
    if (g_trial_only)
        F = Z_factor_limit(G, max_prime + 1);
    else
        F = Z_factor(G);      /* 素因数は昇順で返る */
    P = gel(F, 1);
    E = gel(F, 2);
    l = lg(P);
    if (max_prime != 0 && l > 1 && cmpiu(gel(P, l - 1), max_prime) > 0) {
        set_avma(av);
        return NULL;
    }
    for (i = 1; i < l; i++)
        len += (strlen(itostr(gel(P, i))) + 1) * (size_t)itos(gel(E, i));
    buf = malloc(len);
    if (buf == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    buf[0] = '\0';
    for (i = 1; i < l; i++) {
        const char *s = itostr(gel(P, i));
        size_t sl = strlen(s);
        e = itos(gel(E, i));
        for (j = 0; j < e; j++) {
            if (pos > 0)
                buf[pos++] = ',';
            memcpy(buf + pos, s, sl);
            pos += sl;
        }
    }
    buf[pos] = '\0';
    set_avma(av);
    return buf;
}
