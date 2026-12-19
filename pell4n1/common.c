/*
 * common.c -- pell4n1-gmp / pell4n1-pari 共通部分
 *   (引数解析, ヘルプ, 4n+1 型素数の篩, 組合せ列挙,
 *    64bit 整数による √D の連分数, 文字列バッファ, ログ)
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
#include "common.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* [ClaudeCode加筆] malloc 失敗時は終了 */
void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    return p;
}

/* [ClaudeCode加筆] 経過時間計測用 */
double now_sec(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* [ClaudeCode加筆] ロケール判定: POSIX の優先順位 LC_ALL > LC_MESSAGES > LANG */
int lang_is_japanese(void)
{
    static const char *vars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    for (size_t i = 0; i < sizeof vars / sizeof vars[0]; i++) {
        const char *v = getenv(vars[i]);
        if (v && *v)
            return strncmp(v, "ja", 2) == 0;
    }
    return 0;
}

/* [ClaudeCode加筆] 再スタート版だけのヘルプの文 */
#ifdef ENABLE_RESTART
#define HELP_RE_USAGE " [-r p1,p2,...]"
/* [ClaudeCode加筆] 「出力」の節: 再スタート版は既存のファイルに追記する */
#define HELP_OUT_LOG_JA \
"すでに存在する場合は追記する\n" \
"               (最終行が中断 \"# exit status : interrupted the program\" で\n" \
"               なければエラー)。\n"
#define HELP_OUT_DAT_JA \
"               既存の .dat には追記する。\n"
#define HELP_OUT_LOG_EN \
"If it exists, it is\n" \
"               appended to (it is an error unless its last line is\n" \
"               \"# exit status : interrupted the program\").\n"
#define HELP_OUT_DAT_EN \
"               Existing .dat files are appended to.\n"
#define HELP_RE_OPT_JA \
"  -r p1,p2,... 中断時に out000.txt に書かれた再スタート地点 (素数の組み合わせ)\n" \
"              から計算を再開する。前回と同じ max_prime, depth, max_len, -q を\n" \
"              指定すること (T は変えてよい)\n"
#define HELP_RE_OPT_EN \
"  -r p1,p2,... resume from the restart point (a combination of primes) written\n" \
"              to out000.txt when the run was interrupted. Give the same\n" \
"              max_prime, depth, max_len and -q as before (T may differ)\n"
#define HELP_RE_SIG_JA \
"\n" \
"再スタート版 (このプログラム):\n" \
"  既存の out000.txt と out*.dat には追記する。out000.txt があるときは, その\n" \
"  最終行が \"# exit status : interrupted the program\" で, 引数が前回と同じで\n" \
"  なければエラーとする\n"
#define HELP_RE_SIG_EN \
"\n" \
"Restartable version (this program):\n" \
"  Existing out000.txt and out*.dat are appended to. If out000.txt exists, its\n" \
"  last line must be \"# exit status : interrupted the program\" and the\n" \
"  arguments must be the same as before\n"
#else
#define HELP_RE_USAGE ""
#define HELP_OUT_LOG_JA "すでに存在する場合はエラー。\n"
#define HELP_OUT_DAT_JA "               既存の .dat は上書きする。\n"
#define HELP_OUT_LOG_EN "It is an error if it exists.\n"
#define HELP_OUT_DAT_EN "               Existing .dat files are overwritten.\n"
#define HELP_RE_OPT_JA ""
#define HELP_RE_OPT_EN ""
#define HELP_RE_SIG_JA \
"  (再スタートは -DENABLE_RESTART 付きでビルドした *_re 版で行う)\n"
#define HELP_RE_SIG_EN \
"  (to resume, use the *_re version built with -DENABLE_RESTART)\n"
#endif

/* [ClaudeCode加筆] ヘルプ */
void print_help(FILE *fp, const char *prog)
{
    if (lang_is_japanese()) {
        fprintf(fp,
"使い方: %s [-q]" HELP_RE_USAGE " T max_prime depth [max_len]\n"
"\n"
"  x^2+1 (x>=2) の素因数が 2 と 4n+1 型素数だけになる x を、Størmer の方法\n"
"  (ペル方程式 x^2 - D y^2 = -1 の最小解と √D の連分数) で探索します。\n"
"  max_prime 以下の 4n+1 型素数から 0〜depth 個を選び、2 と組み合わせた\n"
"  D = 2^{0,1} * Π p^{1,2} (平方数を除く) それぞれについて最小解を求めます。\n"
"\n"
"引数:\n"
"  T          計算を行う子スレッドの数 (1 以上 %d 以下)\n"
"  max_prime  最大の 4n+1 型素数 (5 以上 %lu 以下)\n"
"  depth      組み合わせる 4n+1 型素数の最大個数 (2 は数えない。0 以上 %d 以下)\n"
"  max_len    省略可。√D の連分数の周期がこの長さを超える D は打ち切る\n"
"             (省略時は %lu。0 を指定すると打ち切りなし。理論上の上限は\n"
"             2*floor(√D)^2。R なしの解の周期は通常ごく短い)\n"
"\n"
"出力 (カレントディレクトリ):\n"
"  out000.txt   親スレッドのログ。正常終了時は最終行が\n"
"               \"# exit status : normal end\"。" HELP_OUT_LOG_JA
"  out001.dat   子スレッド 1 の結果 (out002.dat が子スレッド 2, 以下同様)。\n"
HELP_OUT_DAT_JA
"  結果の行は  x:素因数1,素因数2,...,素因数n.  (x^2+1 の素因数を昇順・重複込み)\n"
"  max_prime を超える素因数があれば末尾に R を 1 回だけ付ける。\n"
"  先頭が # の行はログ。\n"
"\n"
"オプション:\n"
"  -h, --help  このヘルプを表示\n"
"  -q          組み合わせに使った素数 (2 と選んだ 4n+1 型素数) 以外の素因数を\n"
"              含む行を出力しない (R 付きの行も出ない)。各 x は 1 回だけ出力され,\n"
"              結果は「素因数が 2 と max_prime 以下の 4n+1 型素数 depth 個以下\n"
"              だけからなる x」となる (max_len で打ち切った D の分を除く)\n"HELP_RE_OPT_JA
"\n"
"シグナル:\n"
"  kill -USR2 PID   計算が完了している最後の素数の組み合わせ (それ以前はすべて\n"
"                   完了) と再スタート地点を out000.txt に書く。計算は続ける\n"
"  kill PID         (SIGTERM, Ctrl-C の SIGINT も同じ) 計算中の組み合わせを終えて\n"
"                   から終了する。結果のファイルは行の途中で切れない。out000.txt に\n"
"                   再スタート地点 (完了していない最初の組み合わせ) を書き,\n"
"                   最終行を \"# exit status : interrupted the program\" とする。\n"
"                   max_len が 0 や大きな値のときは停止まで時間がかかることがある\n"
HELP_RE_SIG_JA
"\n"
"ライセンス: GNU GPL version 2 またはそれ以降\n",
                prog, THREADS_LIMIT, MAX_PRIME_LIMIT, DEPTH_LIMIT, DEFAULT_MAX_LEN);
    } else {
        fprintf(fp,
"Usage: %s [-q]" HELP_RE_USAGE " T max_prime depth [max_len]\n"
"\n"
"  Searches integers x (x>=2) such that every prime factor of x^2+1 is 2 or a\n"
"  prime of the form 4n+1, using Stormer's method (the fundamental solution of\n"
"  the Pell equation x^2 - D y^2 = -1, via the continued fraction of sqrt(D)).\n"
"  From the 4n+1 primes <= max_prime, 0..depth primes are chosen and combined\n"
"  with 2 into D = 2^{0,1} * prod p^{1,2} (squares excluded).\n"
"\n"
"Arguments:\n"
"  T          number of worker threads (1 .. %d)\n"
"  max_prime  largest 4n+1 prime (5 .. %lu)\n"
"  depth      maximum number of 4n+1 primes combined (2 is not counted; 0 .. %d)\n"
"  max_len    optional. D whose continued fraction period of sqrt(D) exceeds\n"
"             this length are skipped (default: %lu; 0 means no limit; the\n"
"             theoretical bound is 2*floor(sqrt(D))^2. Periods of solutions\n"
"             without R are usually very short)\n"
"\n"
"Output (current directory):\n"
"  out000.txt   log of the parent thread. On success the last line is\n"
"               \"# exit status : normal end\". " HELP_OUT_LOG_EN
"  out001.dat   results of worker thread 1 (out002.dat for thread 2, ...).\n"
HELP_OUT_DAT_EN
"  Result lines: x:p1,p2,...,pn.  (prime factors of x^2+1, ascending, with\n"
"  multiplicity). If a prime factor exceeds max_prime, a single R is appended.\n"
"  Lines beginning with # are log lines.\n"
"\n"
"Options:\n"
"  -h, --help  show this help\n"
"  -q          do not print lines that contain a prime factor other than the\n"
"              primes of the combination (2 and the chosen 4n+1 primes); lines\n"
"              with R are not printed either. Each x is printed only once, and\n"
"              the result is exactly the x whose prime factors are 2 and at most\n"
"              depth distinct 4n+1 primes <= max_prime (except for D cut\n"
"              by max_len)\n"HELP_RE_OPT_EN
"\n"
"Signals:\n"
"  kill -USR2 PID   write to out000.txt the last combination of primes up to\n"
"                   which everything is completed, and the restart point;\n"
"                   the computation continues\n"
"  kill PID         (SIGTERM; SIGINT from Ctrl-C is the same) finish the\n"
"                   combinations being computed and stop. Result files are\n"
"                   never cut in the middle of a line. The restart point (the\n"
"                   first combination not completed) is written to out000.txt\n"
"                   and its last line is \"# exit status : interrupted the program\".\n"
"                   With max_len 0 or a large max_len, stopping may take long\n"
HELP_RE_SIG_EN
"\n"
"License: GNU GPL version 2 or later\n",
                prog, THREADS_LIMIT, MAX_PRIME_LIMIT, DEPTH_LIMIT, DEFAULT_MAX_LEN);
    }
}

/* [ClaudeCode加筆] 10 進の非負整数を厳密に解析 (符号・空白・余計な文字は不可) */
static int parse_ulong(const char *s, unsigned long *out)
{
    if (!s || !*s)
        return 0;
    for (const char *t = s; *t; t++)
        if (*t < '0' || *t > '9')
            return 0;
    errno = 0;
    char *end;
    unsigned long v = strtoul(s, &end, 10);
    if (errno || *end)
        return 0;
    *out = v;
    return 1;
}

/* [ClaudeCode加筆] エラーメッセージの出力 (日本語/英語)。ja/en は %s を 1 個含む書式 */
void msg_error(const char *prog, const char *ja, const char *en, const char *val)
{
    if (lang_is_japanese()) {
        fprintf(stderr, "%s: エラー: ", prog);
        fprintf(stderr, ja, val);
    } else {
        fprintf(stderr, "%s: error: ", prog);
        fprintf(stderr, en, val);
    }
    fputc('\n', stderr);
}

/* [ClaudeCode加筆] 引数エラーの出力 (日本語/英語, -h の案内付き) */
static void arg_error(const char *prog, const char *ja, const char *en, const char *val)
{
    msg_error(prog, ja, en, val);
    if (lang_is_japanese())
        fprintf(stderr, "詳しくは '%s -h' を参照してください。\n", prog);
    else
        fprintf(stderr, "Try '%s -h' for more information.\n", prog);
}

/* [ClaudeCode加筆] 引数解析 */
int parse_args(int argc, char **argv, const char *prog, params_t *p)
{
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            print_help(stdout, prog);
            return PARSE_HELP;
        }
    /* [ClaudeCode加筆] オプション (-q) は位置を問わず受け付け, 残りを位置引数とする。
     * 数値の引数はすべて非負なので, '-' で始まる引数はオプションとみなす。 */
    p->quiet = 0;
    p->restart = NULL;
    char *pos[5] = {argv[0], NULL, NULL, NULL, NULL};
    int   npos = 1;
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1] != '\0') {
            if (!strcmp(argv[i], "-q")) {
                p->quiet = 1;
                continue;
            }
#ifdef ENABLE_RESTART
            /* [ClaudeCode加筆] -r p1,p2,... (素数の確認は素数表を作った後に driver.c で行う) */
            if (!strcmp(argv[i], "-r")) {
                const char *v = i + 1 < argc ? argv[i + 1] : NULL;
                int         ok = v && *v && *v != ',';
                for (const char *t = v; ok && *t; t++)
                    if (!((*t >= '0' && *t <= '9') || (*t == ',' && t[1] != ',' && t[1] != '\0')))
                        ok = 0;
                if (!ok) {
                    arg_error(prog,
                              "-r には素数をコンマで区切って指定してください (例: -r 5,13,17): '%s'",
                              "-r requires primes separated by commas (e.g. -r 5,13,17): '%s'",
                              v ? v : "");
                    return PARSE_ERROR;
                }
                p->restart = v;
                i++;
                continue;
            }
#endif
            arg_error(prog, "不明なオプションです: '%s'", "unknown option: '%s'", argv[i]);
            return PARSE_ERROR;
        }
        if (npos >= 5) {
            npos++;
            break;
        }
        pos[npos++] = argv[i];
    }
    argc = npos;
    argv = pos;
    if (argc < 4 || argc > 5) {
        arg_error(prog, "引数の数が正しくありません (3 個または 4 個必要です)%s",
                  "wrong number of arguments (3 or 4 required)%s", "");
        return PARSE_ERROR;
    }
    unsigned long v;

    if (!parse_ulong(argv[1], &v) || v < 1 || v > THREADS_LIMIT) {
        char msg_ja[160], msg_en[160]; /* [ClaudeCode加筆] 上限を THREADS_LIMIT に変更 */
        snprintf(msg_ja, sizeof msg_ja,
                 "T (スレッド数) は 1 以上 %d 以下の整数で指定してください: '%%s'", THREADS_LIMIT);
        snprintf(msg_en, sizeof msg_en,
                 "T (number of threads) must be an integer from 1 to %d: '%%s'", THREADS_LIMIT);
        arg_error(prog, msg_ja, msg_en, argv[1]);
        return PARSE_ERROR;
    }
    p->threads = (long)v;

    if (!parse_ulong(argv[2], &v) || v < 5 || v > MAX_PRIME_LIMIT) {
        char msg_ja[160], msg_en[160];
        snprintf(msg_ja, sizeof msg_ja,
                 "max_prime は 5 以上 %lu 以下の整数で指定してください: '%%s'", MAX_PRIME_LIMIT);
        snprintf(msg_en, sizeof msg_en,
                 "max_prime must be an integer from 5 to %lu: '%%s'", MAX_PRIME_LIMIT);
        arg_error(prog, msg_ja, msg_en, argv[2]);
        return PARSE_ERROR;
    }
    p->max_prime = v;

    if (!parse_ulong(argv[3], &v) || v > DEPTH_LIMIT) {
        char msg_ja[160], msg_en[160];
        snprintf(msg_ja, sizeof msg_ja,
                 "depth は 0 以上 %d 以下の整数で指定してください: '%%s'", DEPTH_LIMIT);
        snprintf(msg_en, sizeof msg_en,
                 "depth must be an integer from 0 to %d: '%%s'", DEPTH_LIMIT);
        arg_error(prog, msg_ja, msg_en, argv[3]);
        return PARSE_ERROR;
    }
    p->depth = (int)v;

    p->max_len = DEFAULT_MAX_LEN; /* [ClaudeCode加筆] 省略時の既定値 */
    if (argc == 5) {
        /* [ClaudeCode加筆] 0 は打ち切りなし */
        if (!parse_ulong(argv[4], &v)) {
            arg_error(prog, "max_len は 0 以上の整数で指定してください (0 は打ち切りなし): '%s'",
                      "max_len must be an integer >= 0 (0 means no limit): '%s'", argv[4]);
            return PARSE_ERROR;
        }
        p->max_len = v;
    }
    return PARSE_OK;
}

/* [ClaudeCode加筆] 奇数だけのエラトステネスの篩で 4n+1 型素数を列挙 */
unsigned long *sieve_4n1_primes(unsigned long max, size_t *count)
{
    /* comp[i] は奇数 2i+1 が合成数なら 1 */
    size_t n = (size_t)(max / 2) + 1;
    unsigned char *comp = xmalloc(n);
    memset(comp, 0, n);
    for (unsigned long i = 1; (2 * i + 1) * (2 * i + 1) <= max; i++) {
        if (comp[i])
            continue;
        unsigned long q = 2 * i + 1;
        for (unsigned long j = q * q; j <= max; j += 2 * q)
            comp[j / 2] = 1;
    }
    size_t c = 0;
    for (unsigned long m = 5; m <= max; m += 4)
        if (!comp[m / 2])
            c++;
    unsigned long *pr = xmalloc(c * sizeof *pr);
    c = 0;
    for (unsigned long m = 5; m <= max; m += 4)
        if (!comp[m / 2])
            pr[c++] = m;
    free(comp);
    *count = c;
    return pr;
}

/* [ClaudeCode加筆] 組合せの先頭 */
int comb_first(int *idx, int r, size_t k)
{
    if ((size_t)r > k)
        return 0;
    for (int i = 0; i < r; i++)
        idx[i] = i;
    return 1;
}

/* [ClaudeCode加筆] 次の組合せ (辞書順)。なければ 0 */
int comb_next(int *idx, int r, size_t k)
{
    int i = r - 1;
    while (i >= 0 && (size_t)idx[i] == k - (size_t)r + (size_t)i)
        i--;
    if (i < 0)
        return 0;
    idx[i]++;
    for (int j = i + 1; j < r; j++)
        idx[j] = idx[j - 1] + 1;
    return 1;
}

/* [ClaudeCode加筆] 1 つ前の組合せ。comb_next の逆で, r 個の先頭 (0,1,...,r-1) の前は
 *   r-1 個の最後 (k-r+1,...,k-1)。r=0 (空の組合せ) の前はないので 0 を返す */
int comb_prev(int *idx, int *r, size_t k)
{
    int n = *r;
    for (int i = n - 1; i >= 0; i--) {
        int lo = i == 0 ? 0 : idx[i - 1] + 1; /* idx[i] の最小値 */
        if (idx[i] > lo) {
            idx[i]--;
            for (int j = i + 1; j < n; j++)
                idx[j] = (int)(k - (size_t)n + (size_t)j);
            return 1;
        }
    }
    if (n == 0)
        return 0;
    *r = n - 1;
    for (int j = 0; j < n - 1; j++)
        idx[j] = (int)(k - (size_t)(n - 1) + (size_t)j);
    return 1;
}

/* [ClaudeCode加筆] 組合せを文字列にする */
void comb_format(char *buf, size_t n, const unsigned long *primes, const int *idx, int r)
{
    size_t len = 0;
    if (n == 0)
        return;
    buf[0] = '\0';
    if (r == 0) {
        snprintf(buf, n, "(empty)");
        return;
    }
    for (int i = 0; i < r && len < n; i++) {
        int w = snprintf(buf + len, n - len, "%s%lu", i ? "," : "", primes[idx[i]]);
        if (w < 0)
            break;
        len += (size_t)w;
    }
}

/* [ClaudeCode加筆] 再スタート時の照合用の引数の文字列 */
void format_args(char *buf, size_t n, const params_t *p)
{
    snprintf(buf, n, "max_prime=%lu depth=%d max_len=%lu quiet=%d", p->max_prime, p->depth,
             p->max_len, p->quiet);
}

/* [ClaudeCode加筆] 連分数 (機械語整数版) の初期化 */
void cfu_init(cfu_t *c, u128 D, uint64_t a0)
{
    c->D = D;
    c->a0 = a0;
    c->P = 0;
    c->Q = 1;
    c->a = a0;
    c->k = 0;
}

/* [ClaudeCode加筆] 連分数を 1 項進める。
 *   0 <= P <= a0, 1 <= Q <= 2*a0, a*Q <= a0+P <= 2*a0 なので
 *   D < 2^126 (a0 < 2^63) なら P,Q,a,a*Q は 64bit に収まり、
 *   D - P^2 だけ 128bit で計算すれば十分。                            */
int cfu_step(cfu_t *c)
{
    uint64_t Pn = c->a * c->Q - c->P;
    uint64_t Qn = (uint64_t)((c->D - (u128)Pn * Pn) / c->Q);
    if (Pn == c->P)
        return CF_EVEN;
    if (Qn == c->Q)
        return CF_ODD;
    c->P = Pn;
    c->Q = Qn;
    c->a = (c->a0 + Pn) / Qn;
    c->k++;
    return CF_CONT;
}

/* [ClaudeCode加筆] 文字列バッファ */
void sb_init(strbuf_t *b)
{
    b->cap = 256;
    b->len = 0;
    b->s = xmalloc(b->cap);
    b->s[0] = '\0';
}
void sb_free(strbuf_t *b)
{
    free(b->s);
    b->s = NULL;
    b->len = b->cap = 0;
}
void sb_reset(strbuf_t *b)
{
    b->len = 0;
    b->s[0] = '\0';
}
static void sb_reserve(strbuf_t *b, size_t add)
{
    if (b->len + add + 1 <= b->cap)
        return;
    while (b->len + add + 1 > b->cap)
        b->cap *= 2;
    char *t = realloc(b->s, b->cap);
    if (!t) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    b->s = t;
}
void sb_puts(strbuf_t *b, const char *s)
{
    size_t n = strlen(s);
    sb_reserve(b, n);
    memcpy(b->s + b->len, s, n + 1);
    b->len += n;
}
void sb_putc(strbuf_t *b, char c)
{
    sb_reserve(b, 1);
    b->s[b->len++] = c;
    b->s[b->len] = '\0';
}
void sb_putul(strbuf_t *b, unsigned long v)
{
    char tmp[32];
    snprintf(tmp, sizeof tmp, "%lu", v);
    sb_puts(b, tmp);
}

/* [ClaudeCode加筆] 候補 D の総数 (平方数を除く) */
double count_candidates(size_t k, int depth)
{
    double total = 0.0, binom = 1.0; /* binom = C(k, r) */
    for (int r = 0; r <= depth && (size_t)r <= k; r++) {
        if (r > 0)
            binom = binom * (double)(k - (size_t)r + 1) / (double)r;
        total += binom * (ldexp(1.0, r + 1) - 1.0);
    }
    return total;
}

/* [ClaudeCode加筆] ログの冒頭部 */
void log_header(FILE *fp, const char *prog, const char *libinfo, const params_t *p,
                const unsigned long *primes, size_t k, int depth_eff)
{
    fprintf(fp, "# %s version %s (multi-thread)\n", prog, PELL4N1_VERSION);
    fprintf(fp, "# library: %s\n", libinfo);
    fprintf(fp, "# args: T=%ld max_prime=%lu depth=%d max_len=", p->threads,
            p->max_prime, p->depth);
    if (p->max_len)
        fprintf(fp, "%lu%s\n", p->max_len,
                p->max_len == DEFAULT_MAX_LEN ? " (default)" : "");
    else
        fprintf(fp, "0 = unlimited (theoretical bound 2*floor(sqrt(D))^2)\n");
    if (p->quiet) /* [ClaudeCode加筆] */
        fprintf(fp, "# option -q: lines with a prime factor outside the combination are hidden\n");
    char key[160]; /* [ClaudeCode加筆] 再スタート版が前回の引数と照合する行 */
    format_args(key, sizeof key, p);
    fprintf(fp, "# params: %s\n", key);
    fprintf(fp, "# 4n+1 primes <= max_prime: %zu (largest %lu)\n", k, k ? primes[k - 1] : 0UL);
    if (depth_eff != p->depth)
        fprintf(fp, "# depth clamped to %d (number of available primes)\n", depth_eff);
    fprintf(fp, "# candidate D (non-square): %.0f\n", count_candidates(k, depth_eff));
    fprintf(fp, "# output format: x:p1,p2,...,pn[,R].\n");
}

/* [ClaudeCode加筆] ログの末尾 (統計) */
void log_summary(FILE *fp, const stats_t *st, const params_t *p, double elapsed)
{
    fprintf(fp, "# summary: D tested=%llu even=%llu odd=%llu cut=%llu skipped(x<2)=%llu\n",
            st->tested, st->even, st->odd, st->cut, st->small);
    fprintf(fp, "# summary: output lines=%llu (with R=%llu, smooth=%llu)\n", st->lines,
            st->lines_r, st->lines - st->lines_r);
    if (p->quiet) /* [ClaudeCode加筆] */
        fprintf(fp, "# summary: lines hidden by -q=%llu\n", st->hidden);
    fprintf(fp, "# summary: D by 64bit path=%llu, longest period seen=%llu\n", st->fast,
            st->maxL);
    /* [ClaudeCode加筆] 打ち切りは件数だけ出す (D ごとの行は出さない) */
    if (p->max_len)
        fprintf(fp, "# summary: D cut by max_len=%lu: %llu\n", p->max_len, st->cut);
    /* [ClaudeCode加筆] R なしの解の最大周期と, max_len を増やす目安の警告 */
    fprintf(fp, "# summary: longest period among lines without R=%llu\n", st->maxL_smooth);
    if (p->max_len && 2 * st->maxL_smooth > p->max_len)
        fprintf(fp, "# warning: longest period without R (%llu) exceeds max_len/2 (%lu); "
                    "solutions may be missed, consider a larger max_len\n",
                st->maxL_smooth, p->max_len / 2);
    fprintf(fp, "# elapsed: %.3f s\n", elapsed);
}
