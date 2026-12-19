/*
 * complete_data.c -- sieve4n1* を -f なしで実行した出力 ("x:." / "x/u:.") の素数一覧を復元する
 *
 * last updated : 2026年12月12日 (JST)
 * 記入者 : [ClaudeCode加筆] (新規作成)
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
 *  使い方: complete_data スレッド数 max_prime   (本プログラムはシングルスレッド)
 *  - カレントディレクトリの out001.dat .. outNNN.dat (NNN = スレッド数) を読む。
 *    受け付ける行は "x:." と "x/u:." のみ。"x:p1,p2,..." (-f 付きで生成したデータ) があればエラー。
 *  - out000.txt があれば、最終行が EXIT_STATUS_LINE ("# exit status: normal end") であることを検査する
 *    (無ければエラー)。ログの max_prime が引数と異なる場合は警告して続ける。
 *  - normal.dat または broken.dat が既にあればエラー。
 *  - 全ての行を x (同じ x なら u) の昇順に並べ替え、x^2+u^2 (u が無ければ u=1) を
 *    2 と max_prime 以下の 4n+1 型素数で割る。
 *      割り切れた     → normal.dat: "x:p1,...,pn." / "x/u:p1,...,pn." (sieve4n1 -f と同じ形式)
 *      残りがある     → broken.dat: "外れ率:ファイル名:行数:x:p1,...,残りの値."
 *      外れ率 = log(残りの値)/log(x^2+u^2) * 100 (小数点以下2桁)
 *  - 最後に全データ数、正常データの数と割合、壊れたデータの数と割合を、'#' を付けて
 *    broken.dat の末尾と標準出力に出力する。
 *  - 各素数 p は (x mod p)^2 + (u mod p)^2 ≡ 0 (mod p) のときだけ 128bit の割り算を行う。
 * ---------------------------------------------------------------------
 */

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef __SIZEOF_INT128__
#error "This program requires __uint128_t (GCC/Clang on a 64-bit target)."
#endif
typedef __uint128_t u128;

#include "sieve4n1_common.h"

#define PROGRAM_NAME "complete_data"
#define NORMAL_FILE "normal.dat"
#define BROKEN_FILE "broken.dat"
#define MAX_FACTORS 160          /* x^2+u^2 < 2^128 の素因数の個数 (重複込み) は 128 以下 */

/* 入力の1行 [ClaudeCode加筆] */
struct record {
    uint64_t x;
    uint64_t u;              /* "x:." の行は 1 */
    uint64_t line;           /* ファイル内の行番号 (1 から) */
    uint16_t file;           /* ファイル番号 (out001.dat なら 1) */
    uint8_t has_u;           /* "x/u:." の形式なら 1 */
};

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
            "使い方: %s スレッド数 max_prime\n"
            "       %s -h\n"
            "\n"
            "sieve4n1 / sieve4n1u / sieve4n1lim を -f なしで実行した出力 ('x:.' / 'x/u:.') を読み、\n"
            "x^2+u^2 (u が無い行は u=1) を max_prime 以下の素数で割って素数一覧を復元します。\n"
            "本プログラムはシングルスレッドです。\n"
            "\n"
            "引数:\n"
            "  スレッド数  sieve4n1* を実行したときのスレッド数 (1 以上 999 以下)。\n"
            "              out001.dat .. outNNN.dat を読みます\n"
            "  max_prime   使用する最大の素数 (101 以上 65536 以下)\n"
            "\n"
            "入力 (カレントディレクトリ):\n"
            "  out001.dat ..  'x:.' または 'x/u:.' の行のみ。'x:p1,p2,...' (-f 付きのデータ) はエラー\n"
            "  out000.txt     存在する場合、最終行が '%s' でなければエラー\n"
            "\n"
            "出力 (既に存在する場合はエラー。どちらも x の昇順):\n"
            "  normal.dat  割り切れたもの   'x:p1,...,pn.' / 'x/u:p1,...,pn.'\n"
            "  broken.dat  割り切れないもの '外れ率:ファイル名:行数:x:p1,...,残りの値.'\n"
            "              外れ率 = log(残りの値)/log(x^2+u^2) * 100\n"
            "              最後に '#' で始まる行で件数と割合 (標準出力にも出力)\n"
            "\n"
            "ライセンス: GPL v2 またはそれ以降\n",
            PROGRAM_NAME, PROGRAM_NAME, EXIT_STATUS_LINE);
    } else {
        fprintf(fp,
            "Usage: %s threads max_prime\n"
            "       %s -h\n"
            "\n"
            "Reads the output of sieve4n1 / sieve4n1u / sieve4n1lim run without -f ('x:.' / 'x/u:.')\n"
            "and restores the list of prime factors by dividing x^2+u^2 (u=1 if the line has no u)\n"
            "by the primes up to max_prime. This program is single-threaded.\n"
            "\n"
            "Arguments:\n"
            "  threads     number of threads used when sieve4n1* was run (1 .. 999);\n"
            "              out001.dat .. outNNN.dat are read\n"
            "  max_prime   largest prime used (101 .. 65536)\n"
            "\n"
            "Input (current directory):\n"
            "  out001.dat ..  only 'x:.' or 'x/u:.' lines; 'x:p1,p2,...' (data made with -f) is an error\n"
            "  out000.txt     if it exists, its last line must be '%s'\n"
            "\n"
            "Output (error if a file already exists; both in ascending order of x):\n"
            "  normal.dat  factored      'x:p1,...,pn.' / 'x/u:p1,...,pn.'\n"
            "  broken.dat  not factored  'rate:file:line:x:p1,...,remaining value.'\n"
            "              rate = log(remaining value)/log(x^2+u^2) * 100\n"
            "              followed by '#' lines with the counts and percentages (also on stdout)\n"
            "\n"
            "License: GPL v2 or later\n",
            PROGRAM_NAME, PROGRAM_NAME, EXIT_STATUS_LINE);
    }
}

/* エラーを出力して終了 (arg があれば付ける)。help=1 ならヘルプの案内も出す [ClaudeCode加筆] */
static void die(const char *msg_ja, const char *msg_en, const char *arg, int help)
{
    if (is_japanese())
        fprintf(stderr, "%s: エラー: %s", PROGRAM_NAME, msg_ja);
    else
        fprintf(stderr, "%s: error: %s", PROGRAM_NAME, msg_en);
    if (arg != NULL)
        fprintf(stderr, " '%s'", arg);
    fputc('\n', stderr);
    if (help) {
        if (is_japanese())
            fprintf(stderr, "'%s -h' でヘルプを表示します。\n", PROGRAM_NAME);
        else
            fprintf(stderr, "Try '%s -h' for help.\n", PROGRAM_NAME);
    }
    exit(EXIT_FAILURE);
}

/* 入力ファイルの行の誤り: ファイル名と行番号を付けて終了 [ClaudeCode加筆] */
static void die_line(const char *file, uint64_t line, const char *msg_ja, const char *msg_en)
{
    if (is_japanese())
        fprintf(stderr, "%s: エラー: %s の %llu 行目: %s\n", PROGRAM_NAME, file,
                (unsigned long long)line, msg_ja);
    else
        fprintf(stderr, "%s: error: %s line %llu: %s\n", PROGRAM_NAME, file,
                (unsigned long long)line, msg_en);
    exit(EXIT_FAILURE);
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

/* 10進の符号なし整数を解析する。失敗時は0を返す [ClaudeCode加筆] */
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

/* 文字列の先頭から10進数を読む (2^64-1 まで)。読んだ桁数を返す。0 なら失敗 [ClaudeCode加筆] */
static int read_digits(const char *p, uint64_t *out)
{
    u128 v = 0;
    int n = 0;
    while (p[n] >= '0' && p[n] <= '9') {
        v = v * 10 + (unsigned)(p[n] - '0');
        if (v > (u128)UINT64_MAX)
            return 0;
        n++;
    }
    *out = (uint64_t)v;
    return n;
}

/* u128 を10進で出力 [ClaudeCode加筆] */
static void print_u128(FILE *fp, u128 v)
{
    char buf[48];
    int n = 0;
    do {
        buf[n++] = (char)('0' + (int)(v % 10));
        v /= 10;
    } while (v != 0);
    while (n > 0)
        fputc(buf[--n], fp);
}

/* ---------------- out000.txt の検査 [ClaudeCode加筆] ---------------- */

/*
 * out000.txt があれば、最終行 (空行を除く) が EXIT_STATUS_LINE であることを検査する。
 * ログの "max_prime=" の値を *log_maxp に返す (無ければ 0)。out000.txt が無ければ 0 を返す。
 */
static int check_log(uint64_t *log_maxp)
{
    *log_maxp = 0;
    FILE *fp = fopen(LOG_FILE, "r");
    if (fp == NULL) {
        if (errno == ENOENT)
            return 0;
        fprintf(stderr, "%s: %s: %s\n", PROGRAM_NAME, LOG_FILE, strerror(errno));
        exit(EXIT_FAILURE);
    }
    char buf[4096], last[4096] = "";
    while (fgets(buf, sizeof(buf), fp) != NULL) {
        size_t n = strlen(buf);
        while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
            buf[--n] = '\0';
        if (n == 0)
            continue;
        memcpy(last, buf, n + 1);
        const char *q = strstr(buf, " max_prime=");
        if (strncmp(buf, "# threads=", 10) == 0 && q != NULL) {
            uint64_t v;
            if (read_digits(q + 11, &v) > 0)
                *log_maxp = v;
        }
    }
    fclose(fp);
    if (strcmp(last, EXIT_STATUS_LINE) != 0)
        die("out000.txt の最終行が '" EXIT_STATUS_LINE "' ではありません (計算が正常に終了していません)。",
            "the last line of out000.txt is not '" EXIT_STATUS_LINE "' (the run did not end normally).",
            NULL, 0);
    return 1;
}

/* ---------------- 入力 [ClaudeCode加筆] ---------------- */

static struct record *g_rec = NULL;
static size_t g_nrec = 0, g_caprec = 0;

static void add_record(struct record r)
{
    if (g_nrec == g_caprec) {
        g_caprec = g_caprec ? g_caprec * 2 : 65536;
        g_rec = realloc(g_rec, g_caprec * sizeof(*g_rec));
        if (g_rec == NULL) {
            fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
            exit(EXIT_FAILURE);
        }
    }
    g_rec[g_nrec++] = r;
}

/* outNNN.dat を読み、"x:." / "x/u:." の行を記録する [ClaudeCode加筆] */
static void read_dat(int id)
{
    char name[32];
    snprintf(name, sizeof(name), DAT_FILE_FMT, id);
    FILE *fp = fopen(name, "r");
    if (fp == NULL) {
        if (is_japanese())
            fprintf(stderr, "%s: エラー: %s を開けません: %s\n", PROGRAM_NAME, name, strerror(errno));
        else
            fprintf(stderr, "%s: error: cannot open %s: %s\n", PROGRAM_NAME, name, strerror(errno));
        exit(EXIT_FAILURE);
    }
    char buf[1024];
    uint64_t line = 0;
    while (fgets(buf, sizeof(buf), fp) != NULL) {
        line++;
        size_t n = strlen(buf);
        if (n == sizeof(buf) - 1 && buf[n - 1] != '\n')
            die_line(name, line, "行が長すぎます。", "line too long.");
        while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
            buf[--n] = '\0';
        if (n == 0)
            continue;                       /* 空行は無視 */
        struct record r = { 0, 1, line, (uint16_t)id, 0 };
        const char *p = buf;
        int k = read_digits(p, &r.x);
        if (k == 0)
            die_line(name, line, "x が正しくありません。", "invalid x.");
        p += k;
        if (*p == '/') {
            k = read_digits(p + 1, &r.u);
            if (k == 0 || r.u == 0)
                die_line(name, line, "u が正しくありません。", "invalid u.");
            p += 1 + k;
            r.has_u = 1;
        }
        if (*p != ':')
            die_line(name, line, "':' がありません。", "':' is missing.");
        p++;
        if (strcmp(p, ".") != 0) {
            if (*p >= '0' && *p <= '9')
                die_line(name, line,
                         "-f 付きで生成したデータ (素因数の一覧) が含まれています。",
                         "the data contains factor lists (made with -f).");
            die_line(name, line, "'x:.' または 'x/u:.' の形式ではありません。",
                     "not in the form 'x:.' or 'x/u:.'.");
        }
        add_record(r);
    }
    if (ferror(fp)) {
        fprintf(stderr, "%s: %s: read error\n", PROGRAM_NAME, name);
        exit(EXIT_FAILURE);
    }
    fclose(fp);
}

/* x、u の昇順 [ClaudeCode加筆] */
static int cmp_record(const void *a, const void *b)
{
    const struct record *ra = a, *rb = b;
    if (ra->x != rb->x)
        return ra->x < rb->x ? -1 : 1;
    if (ra->u != rb->u)
        return ra->u < rb->u ? -1 : 1;
    if (ra->file != rb->file)
        return ra->file < rb->file ? -1 : 1;
    return ra->line < rb->line ? -1 : (ra->line > rb->line);
}

/* ---------------- 素因数分解 [ClaudeCode加筆] ---------------- */

/* 2..max_prime の p≡1 (mod 4) の素数 */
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

/*
 * x^2+u^2 を 2 と primes[] で割る。割れた素数を fac[] (昇順、重複込み) に入れ、残りを返す [ClaudeCode加筆]
 * p | x^2+u^2 の判定は (x mod p)^2 + (u mod p)^2 ≡ 0 (mod p) で行い (p < 2^16 なので 64bit で十分)、
 * 割り切れる場合のみ 128bit の割り算をする。
 */
static u128 factor(uint64_t x, uint64_t u, const uint32_t *primes, size_t np,
                   uint32_t *fac, int *nf)
{
    u128 rem = (u128)x * x + (u128)u * u;
    *nf = 0;
    while ((rem & 1) == 0 && *nf < MAX_FACTORS) {
        rem >>= 1;
        fac[(*nf)++] = 2;
    }
    for (size_t i = 0; i < np && rem > 1; i++) {
        uint64_t p = primes[i];
        uint64_t xm = x % p, um = u % p;
        if ((xm * xm + um * um) % p != 0)
            continue;
        while (rem % p == 0 && *nf < MAX_FACTORS) {
            rem /= p;
            fac[(*nf)++] = (uint32_t)p;
        }
    }
    return rem;
}

/* 行頭の "x:" / "x/u:" [ClaudeCode加筆] */
static void print_x(FILE *fp, const struct record *r)
{
    if (r->has_u)
        fprintf(fp, "%llu/%llu:", (unsigned long long)r->x, (unsigned long long)r->u);
    else
        fprintf(fp, "%llu:", (unsigned long long)r->x);
}

/* 新しいファイルを作る (既に存在すればエラー) [ClaudeCode加筆] */
static FILE *create_new(const char *name)
{
    int fd = open(name, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        if (errno == EEXIST)
            die("出力ファイルが既に存在します。削除するか別のディレクトリで実行してください:",
                "the output file already exists. Remove it or run in another directory:", name, 0);
        fprintf(stderr, "%s: %s: %s\n", PROGRAM_NAME, name, strerror(errno));
        exit(EXIT_FAILURE);
    }
    FILE *fp = fdopen(fd, "w");
    if (fp == NULL) {
        fprintf(stderr, "%s: %s: %s\n", PROGRAM_NAME, name, strerror(errno));
        exit(EXIT_FAILURE);
    }
    setvbuf(fp, NULL, _IOFBF, 1 << 20);
    return fp;
}

/* 件数と割合の出力 (broken.dat と標準出力) [ClaudeCode加筆] */
static void print_summary(FILE *fp, uint64_t total, uint64_t nnormal, uint64_t nbroken)
{
    double pn = total ? 100.0 * (double)nnormal / (double)total : 0.0;
    double pb = total ? 100.0 * (double)nbroken / (double)total : 0.0;
    fprintf(fp, "# total: %llu\n", (unsigned long long)total);
    fprintf(fp, "# normal: %llu (%.2f%%)\n", (unsigned long long)nnormal, pn);
    fprintf(fp, "# broken: %llu (%.2f%%)\n", (unsigned long long)nbroken, pb);
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_help(stdout);
            return EXIT_SUCCESS;
        }
    }
    if (argc != 3)
        die("引数の個数が正しくありません。", "wrong number of arguments.", NULL, 1);
    uint64_t threads, max_prime;
    if (!parse_u64(argv[1], &threads) || threads < 1 || threads > MAX_THREADS)
        die("スレッド数は 1 以上 999 以下の整数で指定してください:",
            "threads must be an integer in [1, 999]:", argv[1], 1);
    if (!parse_u64(argv[2], &max_prime) || max_prime < MAX_PRIME_MIN || max_prime > MAX_PRIME_LIMIT)
        die("max_prime は 101 以上 65536 以下の整数で指定してください:",
            "max_prime must be an integer in [101, 65536]:", argv[2], 1);

    /* 出力ファイルが既にあればエラー (入力を読む前に検査。作成は O_EXCL で行う) */
    struct stat sb;
    if (stat(NORMAL_FILE, &sb) == 0)
        die("出力ファイルが既に存在します。削除するか別のディレクトリで実行してください:",
            "the output file already exists. Remove it or run in another directory:", NORMAL_FILE, 0);
    if (stat(BROKEN_FILE, &sb) == 0)
        die("出力ファイルが既に存在します。削除するか別のディレクトリで実行してください:",
            "the output file already exists. Remove it or run in another directory:", BROKEN_FILE, 0);

    /* out000.txt の検査 */
    uint64_t log_maxp;
    int have_log = check_log(&log_maxp);
    if (have_log && log_maxp != 0 && log_maxp != max_prime) {
        /* 警告して続ける (小さい max_prime では本来正常なデータが壊れたデータになる) */
        if (is_japanese())
            fprintf(stderr, "%s: 警告: out000.txt の max_prime (%llu) と引数の max_prime (%llu) が異なります。\n",
                    PROGRAM_NAME, (unsigned long long)log_maxp, (unsigned long long)max_prime);
        else
            fprintf(stderr, "%s: warning: max_prime in out000.txt (%llu) differs from the argument (%llu).\n",
                    PROGRAM_NAME, (unsigned long long)log_maxp, (unsigned long long)max_prime);
    }

    printf("# %s: threads=%llu max_prime=%llu  %s\n", PROGRAM_NAME, (unsigned long long)threads,
           (unsigned long long)max_prime, have_log ? "(out000.txt: normal end)" : "(no out000.txt)");
    fflush(stdout);

    /* 入力を全て読み、x の昇順に並べ替える */
    for (uint64_t k = 1; k <= threads; k++)
        read_dat((int)k);
    qsort(g_rec, g_nrec, sizeof(*g_rec), cmp_record);

    size_t np;
    uint32_t *primes = make_primes_1mod4((uint32_t)max_prime, &np);

    FILE *fn = create_new(NORMAL_FILE);
    FILE *fb = create_new(BROKEN_FILE);
    uint64_t nnormal = 0, nbroken = 0;
    uint32_t fac[MAX_FACTORS];
    for (size_t i = 0; i < g_nrec; i++) {
        const struct record *r = &g_rec[i];
        int nf;
        u128 rem = factor(r->x, r->u, primes, np, fac, &nf);
        if (rem == 1) {
            print_x(fn, r);
            for (int k = 0; k < nf; k++)
                fprintf(fn, k ? ",%u" : "%u", fac[k]);
            fputs(".\n", fn);
            nnormal++;
        } else {
            /* 外れ率 = log(残り)/log(x^2+u^2) * 100 (依頼者の訂正により 1- を削除) [ClaudeCode加筆] */
            long double n = (long double)r->x * (long double)r->x + (long double)r->u * (long double)r->u;
            double rate = (double)(logl((long double)rem) / logl(n) * 100.0L);
            char name[32];
            snprintf(name, sizeof(name), DAT_FILE_FMT, (int)r->file);
            fprintf(fb, "%.2f:%s:%llu:", rate, name, (unsigned long long)r->line);
            print_x(fb, r);
            for (int k = 0; k < nf; k++)
                fprintf(fb, "%u,", fac[k]);
            print_u128(fb, rem);
            fputs(".\n", fb);
            nbroken++;
        }
    }
    print_summary(fb, (uint64_t)g_nrec, nnormal, nbroken);
    print_summary(stdout, (uint64_t)g_nrec, nnormal, nbroken);

    int err = 0;
    if (ferror(fn) | (fclose(fn) != 0)) {
        fprintf(stderr, "%s: %s: write error\n", PROGRAM_NAME, NORMAL_FILE);
        err = 1;
    }
    if (ferror(fb) | (fclose(fb) != 0)) {
        fprintf(stderr, "%s: %s: write error\n", PROGRAM_NAME, BROKEN_FILE);
        err = 1;
    }
    free(primes);
    free(g_rec);
    return err ? EXIT_FAILURE : EXIT_SUCCESS;
}
