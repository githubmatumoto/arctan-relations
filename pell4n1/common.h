/*
 * common.h -- pell4n1-gmp / pell4n1-pari 共通部分のヘッダ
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
#ifndef PELL4N1_COMMON_H
#define PELL4N1_COMMON_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* [ClaudeCode加筆] バージョンと上限値 */
#define PELL4N1_VERSION "0.5.0"
#define MAX_PRIME_LIMIT 100000000UL /* 篩のメモリを 50MB 程度に抑える */
#define THREADS_LIMIT   999         /* [ClaudeCode加筆] 子スレッド数の上限 (ファイル名 out001.dat〜out999.dat の 3 桁に収めるため) */
#define DEPTH_LIMIT     62          /* 指数パターンを unsigned long のビットで表すため */
/* [ClaudeCode加筆] max_len 省略時の既定値。R なしの解の周期は実測で最大 15 程度,
 * 取りこぼしが出たのは max_len=20 (max_prime=1000) なので余裕をみて 100 とした */
#define DEFAULT_MAX_LEN 100UL

/* [ClaudeCode加筆] -DENABLE_RESTART のときは再スタート機能付き (プログラム名に _re を付ける) */
#ifdef ENABLE_RESTART
#define PROG_SUFFIX "_re"
#else
#define PROG_SUFFIX ""
#endif

/* [ClaudeCode加筆] max_len が 0 (打ち切りなし) またはこれより大きいと, 1 つの組合せの計算に
 * 時間がかかることがあり, 中断要求 (kill PID) から停止までが長くなる (ログに注意を書く) */
#define SLOW_STOP_MAX_LEN 1000000UL

/* [ClaudeCode加筆] D < 2^126 なら連分数の P,Q,a は 64bit に収まる */
#ifndef FAST_D_BITS
#define FAST_D_BITS 126
#endif

typedef unsigned __int128 u128;

/* [ClaudeCode加筆] コマンドライン引数 */
typedef struct {
    long          threads;   /* 第1引数 T (子スレッド数) */
    unsigned long max_prime; /* 第2引数 max_prime */
    int           depth;     /* 第3引数 depth */
    unsigned long max_len;   /* 第4引数 max_len (省略時 DEFAULT_MAX_LEN, 0 = 打ち切りなし) [ClaudeCode加筆] */
    int           quiet;     /* [ClaudeCode加筆] -q: 組合せ以外の素因数を含む行を出さない */
    const char   *restart;   /* [ClaudeCode加筆] -r の値 (再スタート版のみ, なければ NULL) */
} params_t;

enum { PARSE_OK = 0, PARSE_HELP = 1, PARSE_ERROR = 2 };

/* [ClaudeCode加筆] 環境変数 LC_ALL / LC_MESSAGES / LANG が日本語なら 1 */
int lang_is_japanese(void);

/* [ClaudeCode加筆] ヘルプ表示 (日本語/英語は環境変数で切替) */
void print_help(FILE *fp, const char *prog);

/* [ClaudeCode加筆] エラーメッセージ (日本語/英語)。ja/en は %s を 1 個含む書式 */
void msg_error(const char *prog, const char *ja, const char *en, const char *val);

/* [ClaudeCode加筆] 引数解析。エラー時はメッセージを stderr に出して PARSE_ERROR */
int parse_args(int argc, char **argv, const char *prog, params_t *p);

/* [ClaudeCode加筆] max 以下の 4n+1 型素数を昇順に列挙 (malloc した配列を返す) */
unsigned long *sieve_4n1_primes(unsigned long max, size_t *count);

/* [ClaudeCode加筆] k 個から r 個選ぶ組合せ (辞書順)。idx[0..r-1] に添字 */
int comb_first(int *idx, int r, size_t k);
int comb_next(int *idx, int r, size_t k);
/* [ClaudeCode加筆] 1 つ前の組合せ (r 個の中で辞書順, r 個の先頭なら r-1 個の最後)。
 *   *r を書き換えることがある。空の組合せ (r=0) より前はないので 0 を返す。 */
int comb_prev(int *idx, int *r, size_t k);
/* [ClaudeCode加筆] 組合せを "p1,p2,..." の形にする (r=0 は "(empty)") */
void comb_format(char *buf, size_t n, const unsigned long *primes, const int *idx, int r);

/* [ClaudeCode加筆] √D の連分数 (D < 2^126 用の機械語整数版)
 *   状態 k: (P_k, Q_k, a_k)。P_0=0, Q_0=1, a_0=floor(√D)。
 *   cfu_step() は (P_{k+1}, Q_{k+1}) を計算し
 *     P_{k+1} == P_k なら CF_EVEN (周期 L = 2k)
 *     Q_{k+1} == Q_k なら CF_ODD  (周期 L = 2k+1)
 *   それ以外は状態を k+1 に進めて CF_CONT を返す。                    */
enum { CF_CONT = 0, CF_EVEN = 1, CF_ODD = 2 };
typedef struct {
    u128     D;
    uint64_t a0, P, Q, a, k;
} cfu_t;
void cfu_init(cfu_t *c, u128 D, uint64_t a0);
int  cfu_step(cfu_t *c);

/* [ClaudeCode加筆] 統計 */
typedef struct {
    unsigned long long tested;   /* 調べた D の数 (平方数は除く) */
    unsigned long long even;     /* 偶周期 (x^2-Dy^2=-1 の解なし) */
    unsigned long long odd;      /* 奇周期 */
    unsigned long long cut;      /* max_len による打ち切り */
    unsigned long long small;    /* x < 2 のため除外 (D=2, x=1) */
    unsigned long long lines;    /* 出力行数 */
    unsigned long long lines_r;  /* そのうち R 付き */
    unsigned long long fast;     /* 64bit 高速版で処理した D */
    unsigned long long maxL;     /* 観測した最大周期 */
    unsigned long long maxL_smooth; /* R なしで出力した解の最大周期 [ClaudeCode加筆] */
    unsigned long long hidden;   /* [ClaudeCode加筆] -q で出力しなかった行数 */
} stats_t;

/* [ClaudeCode加筆] 可変長文字列バッファ */
typedef struct {
    char  *s;
    size_t len, cap;
} strbuf_t;
void sb_init(strbuf_t *b);
void sb_free(strbuf_t *b);
void sb_reset(strbuf_t *b);
void sb_puts(strbuf_t *b, const char *s);
void sb_putc(strbuf_t *b, char c);
void sb_putul(strbuf_t *b, unsigned long v);

/* [ClaudeCode加筆] 候補 D の総数 Σ_{r=0}^{depth} C(k,r)(2^{r+1}-1) を double で概算 */
double count_candidates(size_t k, int depth);

/* [ClaudeCode加筆] ログ用の共通出力 */
void log_header(FILE *fp, const char *prog, const char *libinfo, const params_t *p,
                const unsigned long *primes, size_t k, int depth_eff);
void log_summary(FILE *fp, const stats_t *st, const params_t *p, double elapsed);

/* [ClaudeCode加筆] 再スタート時の照合用に, 結果を左右する引数を
 *   "max_prime=... depth=... max_len=... quiet=..." の形にする (T は含めない) */
void format_args(char *buf, size_t n, const params_t *p);

double now_sec(void);
void  *xmalloc(size_t n);

/* [ClaudeCode加筆] マルチスレッド駆動部 (driver.c) とライブラリ別の実装をつなぐ表。
 *   スレッド管理・作業の分配・ファイル出力は driver.c が行い,
 *   1 つの組合せ S についての計算はライブラリ別の worker_comb() が行う。
 *   thread_* は PARI のようにスレッドごとの初期化が必要な場合に使う (不要なら NULL)。 */
typedef struct {
    const char *prog;    /* プログラム名 */
    const char *libinfo; /* ライブラリ名とバージョン */
    void (*global_init)(void);         /* 主スレッドで最初に 1 回 */
    void (*global_close)(void);        /* 主スレッドで最後に 1 回 */
    void *(*thread_prepare)(void);     /* 主スレッドで, 子スレッド生成前に */
    void (*thread_begin)(void *h);     /* 子スレッドの先頭で */
    void (*thread_end)(void *h);       /* 子スレッドの末尾で */
    void (*thread_cleanup)(void *h);   /* 主スレッドで, join 後に */
    void *(*worker_new)(const params_t *prm, const unsigned long *primes, size_t k, FILE *out);
    void (*worker_comb)(void *w, const int *idx, int r);
    void (*worker_stats)(void *w, stats_t *st);
    void (*worker_free)(void *w);
} engine_t;

/* [ClaudeCode加筆] マルチスレッド版の main 本体 (driver.c)。終了コードを返す */
int run_multi(const engine_t *e, int argc, char **argv);

#endif
