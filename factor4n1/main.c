/*
 * main.c : x^2 + u^2 の素因数分解 (スレッド対応) メイン処理
 *          [ClaudeCode加筆]
 *
 * 使い方: prog スレッド数 n m u max_prime
 *   x = n, n+1, ..., m-1 について x^2 + u^2 を素因数分解する。
 *   1 <= u < 512。gcd(x,u) != 1 の x は飛ばす。
 *   max_prime (0 <= max_prime <= 2^32-1) が 0 以外なら、素因数が
 *   すべて max_prime 以下の数だけを出力する。0 は制限なし。
 *   n, m は GMP の多倍長整数で扱うので 2^64 以上も指定可能。
 *   n, m は指数形式 "仮数e指数" (例: 1e20 = 10^20) でも指定できる。[ClaudeCode加筆]
 *   ただし範囲の個数 m-n は unsigned long に収まること。
 *
 * スレッドへの割り当て:
 *   x を u 個ずつのブロック [k*u, (k+1)*u) に区切り、範囲 [n,m) と
 *   重なる最初のブロックから順に 1番, 2番, ..., T番, 1番, ... の
 *   スレッドへ割り当てる (ラウンドロビン)。
 *   gcd(x,u) は x mod u だけで決まるので、どのブロックにも出力対象が
 *   同じ個数 (φ(u) 個) ずつ含まれ、負荷が均等になる。
 *
 * 出力:
 *   親スレッド : out000.txt に簡単なログ (環境によらず英語)
 *                out000.txt が既にあればエラー [ClaudeCode加筆]
 *                (help は stdout、エラーは stderr)
 *   子スレッド : out001.dat, out002.dat, ... に計算結果
 *   各ファイル内は x の昇順。全体を昇順にするには
 *   sort -n -m -t: -k1,1 out*.dat (u=1) または
 *   sort -n -m -t/ -k1,1 out*.dat (u!=1) とする。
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
 * last updated : 2026年12月12日 (JST)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <pthread.h>
#include <gmp.h>
#include "factor.h"

/* スレッド数の上限 (出力ファイル名 out%03d.dat のため) [ClaudeCode加筆] */
#define MAX_THREADS 999
/* u の上限 (u < 512) [ClaudeCode加筆] */
#define MAX_U       511
/* max_prime の上限 (2^32-1) [ClaudeCode加筆] */
#define MAX_PRIME_LIMIT 4294967295UL
/* 親スレッドのログの出力先 (既存ならエラー) [ClaudeCode加筆] */
#define LOG_FILE "out000.txt"

/* 全スレッド共通の計算条件 (読み取り専用) [ClaudeCode加筆] */
typedef struct {
    mpz_t          n;          /* 範囲の先頭 (含む) */
    mpz_t          m;          /* 範囲の末尾 (含まない) */
    unsigned long  u;          /* ブロックの大きさ兼 u */
    mpz_t          u2;         /* u^2 */
    mpz_t          base0;      /* 最初のブロックの先頭 x = floor(n/u)*u */
    unsigned long  nblocks;    /* 範囲と重なるブロック数 */
    unsigned long  nthreads;   /* 実際に使うスレッド数 */
    unsigned long  max_prime;  /* 素因数の上限 (0:制限なし) [ClaudeCode加筆] */
    unsigned char  coprime[MAX_U + 1]; /* coprime[r] = (gcd(r,u)==1) */
} param_t;

/* 子スレッドへの作業指示と結果 [ClaudeCode加筆] */
typedef struct {
    int            id;         /* 1 始まりのスレッド番号 */
    const param_t *prm;        /* 共通の計算条件 */
    char           fname[32];  /* 出力ファイル名 */
    fb_thread_t   *fb;         /* バックエンドのスレッド状態 */
    unsigned long  blocks;     /* 処理したブロック数 */
    unsigned long  done;       /* 出力した行数 */
    unsigned long  skipped;    /* gcd(x,u)!=1 で飛ばした数 */
    unsigned long  filtered;   /* max_prime を超える素因数を持ち出力しなかった数 [ClaudeCode加筆] */
    double         elapsed;    /* 所要時間 [秒] */
    int            err;        /* 0 以外ならエラー */
} work_t;

/* 経過時間計測用 [ClaudeCode加筆] */
static double now_sec(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* 最大公約数 [ClaudeCode加筆] */
static unsigned long gcd_ul(unsigned long a, unsigned long b)
{
    while (b != 0) {
        unsigned long t = a % b;
        a = b;
        b = t;
    }
    return a;
}

/*
 * 環境変数から日本語環境か判定する [ClaudeCode加筆]
 * POSIX の優先順位 LC_ALL > LC_MESSAGES > LANG に従い、
 * 最初に見つかった空でない値が "ja" で始まれば日本語とする。
 */
static int is_japanese_env(void)
{
    static const char *const vars[] = { "LC_ALL", "LC_MESSAGES", "LANG" };
    size_t i;

    for (i = 0; i < sizeof(vars) / sizeof(vars[0]); i++) {
        const char *v = getenv(vars[i]);
        if (v != NULL && *v != '\0')
            return strncmp(v, "ja", 2) == 0;
    }
    return 0;
}

/*
 * エラーメッセージの言語 (1:日本語, 0:英語)。main の先頭で設定する。
 * MSG(ja, en) で環境に応じた文字列を選ぶ。 [ClaudeCode加筆]
 */
static int g_japanese = 0;
#define MSG(ja, en) (g_japanese ? (ja) : (en))

/* 英語のヘルプ表示 [ClaudeCode加筆] */
static void usage_en(const char *prog)
{
    printf("Usage:\n");
    printf("  %s T n m u max_prime\n", prog);
    printf("Factorize x^2+u^2 for n <= x < m.\n");
    printf("  T : number of threads (1 = single thread)\n");
    printf("  n : start number (>= 2)\n");
    printf("  m : end number (>= 3, n < m), x runs up to m-1\n");
    printf("  n, m may be in exponent form (e.g. 1e20 = 10^20, 25e3 = 25000)\n");  /* [ClaudeCode加筆] */
    printf("  u : 1 <= u < 512\n");
    printf("  max_prime : 0 <= max_prime <= 2^32-1\n");
    printf("      output only values whose prime factors are all <= max_prime\n");
    printf("      0 means no limit (output all results)\n");
    if (strcmp(fb_name(), "gmp") == 0) {
        printf("  maximum value of m is 2^64-1\n");
        printf("  (no limit if max_prime is 1-2^20: trial division only)\n");
    } else {
        printf("  n, m may be 2^64 or larger (but m-n < 2^64)\n");
    }
    printf("x is split into blocks of u numbers, assigned to\n");
    printf("threads 1, 2, ..., T, 1, ... in turn.\n");
    printf("Output: out001.dat, out002.dat, ... (one file per thread)\n");
    printf("Log   : out000.txt (error if it already exists)\n");  /* [ClaudeCode加筆] */
    /* sort の例は1行で表示 [ClaudeCode加筆] */
    printf("  sorted (u=1): sort -n -m -t: -k1,1 out*.dat\n");
    printf("  sorted (u>1): sort -n -m -t/ -k1,1 out*.dat\n");
    printf("Format (u=1) : x:p1,p2,...,pk.\n");
    printf("Format (u>1) : x/u:p1,p2,...,pk.\n");
    printf("  (x with gcd(x,u) != 1 is skipped)\n");
}

/* ヘルプ表示 [ClaudeCode加筆] */
static void usage(const char *prog)
{
    if (!is_japanese_env()) {
        usage_en(prog);
        return;
    }
    printf("使い方:\n");
    printf("  %s T n m u max_prime\n", prog);
    printf("x^2+u^2 (n<=x<m) を素因数分解\n");
    printf("  T : スレッド数 (1=シングル)\n");
    printf("  n : 開始する数 (2以上)\n");
    printf("  m : 終了する数 (3以上, n<m)\n");
    printf("  n,m は指数形式も可 (例: 1e20 = 10^20, 25e3 = 25000)\n");  /* [ClaudeCode加筆] */
    printf("  u : 1<=u<512\n");
    printf("  max_prime : 0<=max_prime<=2^32-1\n");
    printf("      素因数がすべて max_prime 以下の数だけ出力\n");
    printf("      0 は制限なし (すべて出力)\n");
    if (strcmp(fb_name(), "gmp") == 0) {
        /* gmp版は m の上限あり [ClaudeCode加筆] */
        printf("  m の最大値は 2^64-1\n");
        printf("  (max_prime が1〜2^20なら試し割りのみで制限なし)\n");
    } else {
        printf("  n,m は2^64以上も可\n");
        printf("  (ただし m-n < 2^64)\n");
    }
    printf("x を u 個ずつのブロックに分け、\n");
    printf("スレッド 1,2,...,T,1,... の順に割当\n");
    printf("出力: out001.dat, out002.dat...\n");
    printf("ログ: out000.txt (既にあればエラー)\n");  /* [ClaudeCode加筆] */
    /* sort の例は1行で表示 [ClaudeCode加筆] */
    printf("  昇順(u=1): sort -n -m -t: -k1,1 out*.dat\n");
    printf("  昇順(u>1): sort -n -m -t/ -k1,1 out*.dat\n");
    printf("形式(u=1) : x:p1,p2,...,pk.\n");
    printf("形式(u>1) : x/u:p1,p2,...,pk.\n");
    printf("  (gcd(x,u)!=1 の x は飛ばす)\n");
}

/* 10進の非負整数文字列か調べる [ClaudeCode加筆] */
static int is_digits(const char *s)
{
    if (s == NULL || *s == '\0')
        return 0;
    for (; *s != '\0'; s++)
        if (*s < '0' || *s > '9')
            return 0;
    return 1;
}

static int parse_ul(const char *s, unsigned long *out);

/* 指数形式の指数の上限 (巨大な数で大量のメモリを確保しないため) [ClaudeCode加筆] */
#define MAX_EXP 200UL

/*
 * 多倍長整数の引数解析。失敗時 -1 [ClaudeCode加筆]
 *   "整数" または "仮数e指数" / "仮数E指数" (仮数・指数とも符号なしの10進整数) を受け付ける。
 *   例: "123", "1e20" (=10^20), "25e3" (=25000)
 *   値は 仮数 * 10^指数 を GMP (mpz_ui_pow_ui, mpz_mul) で正確に計算する。
 */
static int parse_mpz(const char *s, mpz_t out)
{
    const char *e;
    char *mant;
    size_t len;
    unsigned long ex;
    int rc;
    mpz_t p10;

    if (s == NULL)
        return -1;
    e = strpbrk(s, "eE");
    if (e == NULL) {                       /* 通常の整数 */
        if (!is_digits(s))
            return -1;
        return mpz_set_str(out, s, 10) == 0 ? 0 : -1;
    }
    /* 仮数部 (e の前) と指数部 (e の後) がともに数字のみであること */
    if (parse_ul(e + 1, &ex) != 0 || ex > MAX_EXP)
        return -1;
    len = (size_t)(e - s);
    if (len == 0)
        return -1;
    mant = malloc(len + 1);
    if (mant == NULL)
        return -1;
    memcpy(mant, s, len);
    mant[len] = '\0';
    rc = (is_digits(mant) && mpz_set_str(out, mant, 10) == 0) ? 0 : -1;
    free(mant);
    if (rc != 0)
        return -1;
    mpz_init(p10);
    mpz_ui_pow_ui(p10, 10, ex);
    mpz_mul(out, out, p10);
    mpz_clear(p10);
    return 0;
}

/* unsigned long の引数解析。失敗時 -1 [ClaudeCode加筆] */
static int parse_ul(const char *s, unsigned long *out)
{
    char *end;

    if (!is_digits(s))
        return -1;
    errno = 0;
    *out = strtoul(s, &end, 10);
    return (errno != 0 || *end != '\0') ? -1 : 0;
}

/*
 * 子スレッド (またはシングル時は親) が行う計算本体
 * スレッド id (1始まり) は、ブロック番号 j = id-1, id-1+T, id-1+2T, ...
 * (j は最初のブロックを 0 とした通し番号) を担当する。
 * [ClaudeCode加筆]
 */
static void run_work(work_t *w)
{
    const param_t *p = w->prm;
    unsigned long j, r, rlo, rhi;
    unsigned long step = p->nthreads * p->u;   /* < 999*512 */
    mpz_t base, x, N, t;
    char *fs;
    FILE *fp;
    double t0 = now_sec();

    fp = fopen(w->fname, "w");
    if (fp == NULL) {
        w->err = errno;
        return;
    }
    mpz_inits(base, x, N, t, NULL);
    /* 担当する最初のブロックの先頭 x */
    mpz_add_ui(base, p->base0, (unsigned long)(w->id - 1) * p->u);

    for (j = (unsigned long)(w->id - 1); j < p->nblocks; j += p->nthreads) {
        /* ブロック [base, base+u) と範囲 [n, m) の重なり [base+rlo, base+rhi) */
        rlo = 0;
        if (mpz_cmp(base, p->n) < 0) {
            mpz_sub(t, p->n, base);
            rlo = mpz_get_ui(t);
        }
        mpz_sub(t, p->m, base);
        rhi = (mpz_cmp_ui(t, p->u) < 0) ? mpz_get_ui(t) : p->u;

        for (r = rlo; r < rhi; r++) {
            /* x mod u = r なので gcd(x,u) = gcd(r,u) を表で判定 */
            if (!p->coprime[r]) {
                w->skipped++;
                continue;
            }
            mpz_add_ui(x, base, r);
            /* N = x^2 + u^2 */
            mpz_mul(N, x, x);
            mpz_add(N, N, p->u2);
            /* max_prime を超える素因数を持つ場合は NULL (出力しない) */
            fs = fb_factor_str(N, p->max_prime);
            if (fs == NULL) {
                w->filtered++;
                continue;
            }
            mpz_out_str(fp, 10, x);
            if (p->u != 1)
                fprintf(fp, "/%lu", p->u);
            fprintf(fp, ":%s.\n", fs);
            free(fs);
            w->done++;
        }
        w->blocks++;
        mpz_add_ui(base, base, step);
        if (j > p->nblocks - p->nthreads)   /* j += T の桁あふれ防止 */
            break;
    }
    mpz_clears(base, x, N, t, NULL);
    if (fclose(fp) != 0)
        w->err = errno;
    w->elapsed = now_sec() - t0;
}

/* pthread 用エントリ [ClaudeCode加筆] */
static void *thread_main(void *arg)
{
    work_t *w = arg;

    fb_thread_start(w->fb);
    run_work(w);
    fb_thread_close(w->fb);
    return NULL;
}

int main(int argc, char **argv)
{
    unsigned long nthreads, total, r, phi = 0;
    unsigned long sum_done = 0, sum_skip = 0, sum_filt = 0;
    param_t prm;
    mpz_t tmp, kfirst, klast;
    work_t *works;
    pthread_t *tids;
    double t0;
    int i, ret = EXIT_SUCCESS;
    FILE *logfp;  /* ログの出力先 LOG_FILE [ClaudeCode加筆] */

    g_japanese = is_japanese_env();   /* [ClaudeCode加筆] */
    if (argc >= 2 && (strcmp(argv[1], "-h") == 0
                      || strcmp(argv[1], "--help") == 0)) {
        usage(argv[0]);
        return EXIT_SUCCESS;
    }
    if (argc != 6) {   /* u, max_prime は必須 [ClaudeCode加筆] */
        usage(argv[0]);
        return EXIT_FAILURE;
    }
    mpz_inits(prm.n, prm.m, prm.u2, prm.base0, tmp, kfirst, klast, NULL);

    if (parse_ul(argv[1], &nthreads) != 0 || nthreads < 1
        || nthreads > MAX_THREADS) {
        fprintf(stderr, MSG("エラー: スレッド数は1〜%dです\n",
                            "error: number of threads must be 1-%d\n"),
                MAX_THREADS);
        return EXIT_FAILURE;
    }
    if (parse_mpz(argv[2], prm.n) != 0 || mpz_cmp_ui(prm.n, 2) < 0) {
        fprintf(stderr, MSG("エラー: n は2以上の整数です (指数形式 1e20 なども可、指数は200まで)\n",
                            "error: n must be an integer >= 2 (exponent form such as 1e20 is allowed, exponent up to 200)\n"));
        return EXIT_FAILURE;
    }
    if (parse_mpz(argv[3], prm.m) != 0 || mpz_cmp_ui(prm.m, 3) < 0) {
        fprintf(stderr, MSG("エラー: m は3以上の整数です (指数形式 1e20 なども可、指数は200まで)\n",
                            "error: m must be an integer >= 3 (exponent form such as 1e20 is allowed, exponent up to 200)\n"));
        return EXIT_FAILURE;
    }
    if (mpz_cmp(prm.n, prm.m) >= 0) {
        fprintf(stderr, MSG("エラー: n < m としてください\n",
                            "error: n must be less than m\n"));
        return EXIT_FAILURE;
    }
    if (parse_ul(argv[4], &prm.u) != 0 || prm.u < 1 || prm.u > MAX_U) {
        fprintf(stderr, MSG("エラー: u は1以上%d以下の整数です\n",
                            "error: u must be an integer from 1 to %d\n"),
                MAX_U);
        return EXIT_FAILURE;
    }
    /* max_prime の検査 [ClaudeCode加筆] */
    if (parse_ul(argv[5], &prm.max_prime) != 0
        || prm.max_prime > MAX_PRIME_LIMIT) {
        fprintf(stderr, MSG("エラー: max_prime は0以上%lu以下の整数です\n",
                            "error: max_prime must be an integer "
                            "from 0 to %lu\n"),
                MAX_PRIME_LIMIT);
        return EXIT_FAILURE;
    }
    /*
     * バックエンドごとの m の上限検査。上限は max_prime によって変わるので
     * max_prime の検査の後で行う [ClaudeCode加筆]
     */
    if (fb_max_m(tmp, prm.max_prime) && mpz_cmp(prm.m, tmp) > 0) {
        gmp_fprintf(stderr, MSG("エラー: m の最大値は %Zd です"
                                " (max_prime が1〜1048576なら制限なし)\n",
                                "error: maximum value of m is %Zd"
                                " (no limit if max_prime is 1-1048576)\n"),
                    tmp);
        return EXIT_FAILURE;
    }
    mpz_sub(tmp, prm.m, prm.n);
    if (!mpz_fits_ulong_p(tmp)) {
        fprintf(stderr, MSG("エラー: m-n が大きすぎます\n",
                            "error: m-n is too large\n"));
        return EXIT_FAILURE;
    }
    total = mpz_get_ui(tmp);

    /* 約分判定表: x mod u = r のとき gcd(x,u) = gcd(r,u) */
    for (r = 0; r < prm.u; r++) {
        prm.coprime[r] = (gcd_ul(r, prm.u) == 1);
        phi += prm.coprime[r];
    }
    mpz_set_ui(prm.u2, prm.u * prm.u);

    /* 範囲と重なるブロック: kfirst = floor(n/u) .. klast = floor((m-1)/u) */
    mpz_fdiv_q_ui(kfirst, prm.n, prm.u);
    mpz_sub_ui(tmp, prm.m, 1);
    mpz_fdiv_q_ui(klast, tmp, prm.u);
    mpz_sub(tmp, klast, kfirst);
    mpz_add_ui(tmp, tmp, 1);
    if (!mpz_fits_ulong_p(tmp)) {
        fprintf(stderr, MSG("エラー: m-n が大きすぎます\n",
                            "error: m-n is too large\n"));
        return EXIT_FAILURE;
    }
    prm.nblocks = mpz_get_ui(tmp);
    mpz_mul_ui(prm.base0, kfirst, prm.u);

    /* ブロック数よりスレッドが多い場合はブロック数に合わせる */
    if (nthreads > prm.nblocks)
        nthreads = prm.nblocks;
    prm.nthreads = nthreads;

    /* ログファイルを新規作成する。既に存在すればエラー ("wx" は C11 の排他作成) [ClaudeCode加筆] */
    logfp = fopen(LOG_FILE, "wx");
    if (logfp == NULL) {
        if (errno == EEXIST)
            fprintf(stderr, MSG("エラー: %s が既に存在します (削除してから実行してください)\n",
                                "error: %s already exists (remove it before running)\n"),
                    LOG_FILE);
        else
            fprintf(stderr, MSG("エラー: %s を作成できません: %s\n",
                                "error: cannot create %s: %s\n"),
                    LOG_FILE, strerror(errno));
        return EXIT_FAILURE;
    }

    /* fb_trial_only() をログに出すため、先に初期化する [ClaudeCode加筆] */
    if (fb_global_init(prm.max_prime) != 0) {
        fprintf(stderr, MSG("エラー: バックエンド初期化失敗\n",
                            "error: backend initialization failed\n"));
        return EXIT_FAILURE;
    }

    /* ログは環境によらず英語で LOG_FILE に出力する [ClaudeCode加筆] */
    fprintf(logfp, "[log] backend : %s\n", fb_name());
    mpz_sub_ui(tmp, prm.m, 1);
    gmp_fprintf(logfp, "[log] range   : x = %Zd .. %Zd (count: %lu)\n",
               prm.n, tmp, total);
    fprintf(logfp, "[log] u       : %lu (outputs per block: %lu)\n",
           prm.u, phi);
    if (prm.max_prime == 0)
        fprintf(logfp, "[log] max_prime : 0 (no limit)\n");
    else
        fprintf(logfp, "[log] max_prime : %lu%s\n", prm.max_prime,
               fb_trial_only() ? " (trial division only)" : "");
    fprintf(logfp, "[log] blocks  : %lu (block size = u)\n", prm.nblocks);
    fprintf(logfp, "[log] threads : %lu%s\n", nthreads,
           nthreads == 1 ? " (single)" : "");
    fflush(logfp);

    works = calloc(nthreads, sizeof(work_t));
    tids = calloc(nthreads, sizeof(pthread_t));
    if (works == NULL || tids == NULL) {
        fprintf(stderr, MSG("エラー: メモリ不足\n", "error: out of memory\n"));
        return EXIT_FAILURE;
    }

    /* ブロックをラウンドロビンで割り当て */
    for (i = 0; i < (int)nthreads; i++) {
        work_t *w = &works[i];
        unsigned long nb = (prm.nblocks - (unsigned long)i + nthreads - 1)
                           / nthreads;
        w->id = i + 1;
        w->prm = &prm;
        snprintf(w->fname, sizeof(w->fname), "out%03d.dat", i + 1);
        mpz_add_ui(tmp, prm.base0, (unsigned long)i * prm.u);
        if (mpz_cmp(tmp, prm.n) < 0)
            mpz_set(tmp, prm.n);
        gmp_fprintf(logfp, "[log] thread %3d : %lu blocks, first x = %Zd -> %s\n",
                   w->id, nb, tmp, w->fname);
    }
    fflush(logfp);

    t0 = now_sec();
    if (nthreads == 1) {
        /* シングルスレッド: 親スレッドで直接計算 */
        run_work(&works[0]);
    } else {
        for (i = 0; i < (int)nthreads; i++) {
            int rc;
            works[i].fb = fb_thread_alloc();
            if (works[i].fb == NULL) {
                fprintf(stderr, MSG("エラー: スレッド状態確保失敗\n",
                                    "error: cannot allocate thread state\n"));
                exit(EXIT_FAILURE);
            }
            rc = pthread_create(&tids[i], NULL, thread_main, &works[i]);
            if (rc != 0) {
                fprintf(stderr, MSG("エラー: pthread_create: %s\n",
                                    "error: pthread_create: %s\n"),
                        strerror(rc));
                exit(EXIT_FAILURE);
            }
        }
        fprintf(logfp, "[log] %lu threads started\n", nthreads);
        fflush(logfp);
        for (i = 0; i < (int)nthreads; i++) {
            pthread_join(tids[i], NULL);
            fb_thread_free(works[i].fb);
        }
    }

    for (i = 0; i < (int)nthreads; i++) {
        work_t *w = &works[i];
        if (w->err != 0) {
            fprintf(logfp, "[log] thread %3d : error %s (%s)\n",
                   w->id, w->fname, strerror(w->err));
            ret = EXIT_FAILURE;
            continue;
        }
        fprintf(logfp, "[log] thread %3d : %lu lines, %lu skipped, %lu filtered, "
               "%.3f sec\n",
               w->id, w->done, w->skipped, w->filtered, w->elapsed);
        sum_done += w->done;
        sum_skip += w->skipped;
        sum_filt += w->filtered;
    }
    fprintf(logfp, "[log] total   : %lu lines, %lu skipped, %lu filtered\n",
           sum_done, sum_skip, sum_filt);
    fprintf(logfp, "[log] elapsed : %.3f sec\n", now_sec() - t0);
    fflush(logfp);

    fclose(logfp);  /* [ClaudeCode加筆] */
    fb_global_end();
    free(works);
    free(tids);
    mpz_clears(prm.n, prm.m, prm.u2, prm.base0, tmp, kfirst, klast, NULL);
    return ret;
}
