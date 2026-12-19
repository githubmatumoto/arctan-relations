/*
 * driver.c -- pell4n1-gmp / pell4n1-pari のマルチスレッド駆動部
 *   (引数解析後の出力ファイルの準備, 子スレッドの生成, 作業の分配,
 *    進捗ログ, 統計の集計)
 *
 *   親スレッド: out000.txt にログを出す (計算はしない)。
 *   子スレッド i (1..T): out00i.dat に結果とログを出す。
 *   作業の単位は「4n+1 型素数の組合せ S (r 個) 1 つ」で, 子スレッドは
 *   共有キューから次の S を取り出して 2^{r+1} 通りの D を処理する。
 *
 *   [ClaudeCode加筆] シグナル (0.5.0):
 *   SIGTERM / SIGINT / SIGUSR2 は全スレッドで止め, 専用のスレッドが sigwait で受け取る。
 *   SIGUSR2: 親が「完了している最後の組合せ」と再スタート地点を out000.txt に書く。
 *   SIGTERM / SIGINT: 中断要求。中断の確認は子が次の組合せを取り出す前の 1 か所だけで,
 *   子は計算中の組合せを最後まで終えてから自分のファイルをフラッシュして終わる。
 *   親は再スタート地点 (まだ配っていない次の組合せ) と
 *   "# exit status : interrupted the program" を書く。配った組合せはすべて完了して
 *   いるので, 再開しても重複は出ない。
 *   -DENABLE_RESTART 版は -r でその組合せから再開し, 既存の出力ファイルに追記する。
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
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* [ClaudeCode加筆] 親スレッドのログファイル名と進捗ログの間隔 (秒) */
#define LOG_FILE          "out000.txt"
#define PROGRESS_INTERVAL 60
/* [ClaudeCode加筆] 中断時と正常終了時の最終行 */
#define STATUS_INTERRUPTED "# exit status : interrupted the program"

/* [ClaudeCode加筆] 組合せを順に配る共有キュー */
typedef struct {
    pthread_mutex_t    mu;
    int                r;       /* 現在の組合せの個数 */
    int                depth;   /* r の上限 */
    size_t             k;       /* 素数の個数 */
    int                idx[DEPTH_LIMIT + 1];
    int                done;
    unsigned long long dispatched; /* 配った組合せの数 (= 次に配る組合せの通し番号) */
} queue_t;

/* [ClaudeCode加筆] 子スレッドごとの情報 */
typedef struct {
    int             id;      /* 1..T */
    pthread_t       th;
    FILE           *out;     /* out00i.dat */
    void           *h;       /* engine の thread_prepare が返したもの */
    stats_t         st;
    double          elapsed;
    int             io_error;
    const engine_t *e;
    const params_t *prm;
    const unsigned long *primes;
    size_t          k;
    queue_t        *q;
    double          t0;
    /* [ClaudeCode加筆] 計算中の組合せ (busy, cur_* は q->mu で保護) */
    int                busy;
    int                cur_r;
    int                cur_idx[DEPTH_LIMIT + 1];
    unsigned long long cur_seq;
    int                stopped; /* 中断要求で組合せの取り出しをやめた */
} slot_t;

/* [ClaudeCode加筆] 子スレッドの終了とシグナルを親に知らせるための状態 */
static pthread_mutex_t fin_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  fin_cv;
static int             fin_count;

/* [ClaudeCode加筆] シグナルの状態 (シグナル用スレッドが設定し, 親と子が読む) */
static atomic_int g_stop;      /* 中断要求のシグナル番号 (0 = なし) */
static atomic_int g_usr2;      /* SIGUSR2 を受けた */
static atomic_int g_sig_quit;  /* シグナル用スレッドを終わらせる */
static sigset_t   g_sigset;    /* SIGTERM, SIGINT, SIGUSR2 */

/* [ClaudeCode加筆] 中断要求があれば 1 */
static int stop_requested(void)
{
    return atomic_load_explicit(&g_stop, memory_order_relaxed) != 0;
}

/* [ClaudeCode加筆] シグナル用スレッド: sigwait で受けてフラグを立て, 親を起こす */
static void *signal_main(void *arg)
{
    (void)arg;
    for (;;) {
        int sig;
        if (sigwait(&g_sigset, &sig) != 0)
            continue;
        if (atomic_load(&g_sig_quit))
            return NULL;
        if (sig == SIGUSR2) {
            atomic_store(&g_usr2, 1);
        } else {
            int zero = 0; /* 最初のシグナルだけ記録する */
            atomic_compare_exchange_strong(&g_stop, &zero, sig);
        }
        pthread_mutex_lock(&fin_mu);
        pthread_cond_broadcast(&fin_cv);
        pthread_mutex_unlock(&fin_mu);
    }
}

/* [ClaudeCode加筆] キューの初期化 (start_idx が NULL なら r=0 の空の組合せから始める) */
static void queue_init(queue_t *q, int depth, size_t k, const int *start_idx, int start_r)
{
    pthread_mutex_init(&q->mu, NULL);
    q->depth = depth;
    q->k = k;
    q->done = 0;
    q->dispatched = 0;
    if (start_idx) {
        q->r = start_r;
        memcpy(q->idx, start_idx, sizeof(int) * (size_t)start_r);
    } else {
        q->r = 0;
        comb_first(q->idx, 0, k);
    }
}

/* [ClaudeCode加筆] 前の組合せを完了扱いにして, 次の組合せを s->cur_* に取り出す。
 *   なければ, または中断要求があれば 0 (中断の確認はここだけで行う) */
static int queue_next(queue_t *q, slot_t *s)
{
    pthread_mutex_lock(&q->mu);
    s->busy = 0;
    if (q->done || stop_requested()) {
        if (!q->done)
            s->stopped = 1;
        pthread_mutex_unlock(&q->mu);
        return 0;
    }
    s->cur_r = q->r;
    memcpy(s->cur_idx, q->idx, sizeof(int) * (size_t)q->r);
    s->cur_seq = q->dispatched++;
    s->busy = 1;
    if (!comb_next(q->idx, q->r, q->k)) {
        /* depth <= k なので r <= depth の範囲では comb_first は必ず成功する */
        q->r++;
        if (q->r > q->depth || !comb_first(q->idx, q->r, q->k))
            q->done = 1;
    }
    pthread_mutex_unlock(&q->mu);
    return 1;
}

/* [ClaudeCode加筆] 二項係数 C(n,r) を double で */
static double binom_d(size_t n, int r)
{
    if (r < 0 || (size_t)r > n)
        return 0.0;
    double b = 1.0;
    for (int i = 1; i <= r; i++)
        b = b * (double)(n - (size_t)r + (size_t)i) / (double)i;
    return b;
}

/* [ClaudeCode加筆] 組合せの総数 Σ_{r=0}^{depth} C(k,r) */
static double count_combinations(size_t k, int depth)
{
    double total = 0.0, binom = 1.0;
    for (int r = 0; r <= depth && (size_t)r <= k; r++) {
        if (r > 0)
            binom = binom * (double)(k - (size_t)r + 1) / (double)r;
        total += binom;
    }
    return total;
}

/* [ClaudeCode加筆] 組合せの通し番号 (配る順で, 空の組合せが 0)。進捗の表示に使う */
static double comb_rank(const int *idx, int r, size_t k)
{
    double rank = count_combinations(k, r - 1);
    int    prev = -1;
    for (int i = 0; i < r; i++) {
        for (int v = prev + 1; v < idx[i]; v++)
            rank += binom_d(k - 1 - (size_t)v, r - 1 - i);
        prev = idx[i];
    }
    return rank;
}

/* [ClaudeCode加筆] 完了していない最初の組合せ (再スタート地点)。q->mu を持って呼ぶ。
 *   計算中の組合せのうち通し番号が最小のもの (SIGUSR2 の表示時), なければ
 *   まだ配っていない次の組合せ。すべて完了していれば 0 を返す */
static int first_incomplete(const queue_t *q, const slot_t *slots, long n, int *idx, int *r)
{
    const slot_t *best = NULL;
    for (long i = 0; i < n; i++)
        if (slots[i].busy && (!best || slots[i].cur_seq < best->cur_seq))
            best = &slots[i];
    if (best) {
        *r = best->cur_r;
        memcpy(idx, best->cur_idx, sizeof(int) * (size_t)best->cur_r);
        return 1;
    }
    if (!q->done) {
        *r = q->r;
        memcpy(idx, q->idx, sizeof(int) * (size_t)q->r);
        return 1;
    }
    return 0;
}

/* [ClaudeCode加筆] 完了している最後の組合せと再スタート地点を文字列にする。
 *   戻り値: 未完了の組合せがあれば 1 */
static int describe_position(queue_t *q, const slot_t *slots, long n, const unsigned long *primes,
                             char *last, size_t nlast, char *next, size_t nnext, int *next_r)
{
    int idx[DEPTH_LIMIT + 1], r;
    pthread_mutex_lock(&q->mu);
    int incomplete = first_incomplete(q, slots, n, idx, &r);
    pthread_mutex_unlock(&q->mu);
    if (incomplete) {
        comb_format(next, nnext, primes, idx, r);
        *next_r = r;
        if (comb_prev(idx, &r, q->k))
            comb_format(last, nlast, primes, idx, r);
        else
            snprintf(last, nlast, "none");
    } else {
        snprintf(next, nnext, "none (all completed)");
        *next_r = -1;
        r = q->depth;
        for (int j = 0; j < r; j++)
            idx[j] = (int)(q->k - (size_t)r + (size_t)j);
        comb_format(last, nlast, primes, idx, r);
    }
    return incomplete;
}

/* [ClaudeCode加筆] シグナル名 */
static const char *signame(int sig)
{
    switch (sig) {
    case SIGTERM: return "SIGTERM";
    case SIGINT:  return "SIGINT";
    case SIGUSR2: return "SIGUSR2";
    default:      return "signal";
    }
}

/* [ClaudeCode加筆] 子スレッドの本体 */
static void *worker_main(void *arg)
{
    slot_t         *s = arg;
    const engine_t *e = s->e;

    if (e->thread_begin)
        e->thread_begin(s->h);
    fprintf(s->out, "# %s version %s: thread %d of %ld start\n", e->prog, PELL4N1_VERSION,
            s->id, s->prm->threads);
    fprintf(s->out, "# output format: x:p1,p2,...,pn[,R].\n");

    void *w = e->worker_new(s->prm, s->primes, s->k, s->out);
    while (queue_next(s->q, s))
        e->worker_comb(w, s->cur_idx, s->cur_r);
    e->worker_stats(w, &s->st);
    e->worker_free(w);

    s->elapsed = now_sec() - s->t0;
    log_summary(s->out, &s->st, s->prm, s->elapsed);
    if (s->stopped) /* [ClaudeCode加筆] */
        fprintf(s->out, "# thread %d stopped by request\n", s->id);
    fprintf(s->out, "# thread %d end\n", s->id);
    if (fflush(s->out) != 0 || ferror(s->out))
        s->io_error = 1;
    if (e->thread_end)
        e->thread_end(s->h);

    pthread_mutex_lock(&fin_mu);
    fin_count++;
    pthread_cond_signal(&fin_cv);
    pthread_mutex_unlock(&fin_mu);
    return NULL;
}

/* [ClaudeCode加筆] 統計の合算 */
static void stats_add(stats_t *t, const stats_t *s)
{
    t->tested += s->tested;
    t->even += s->even;
    t->odd += s->odd;
    t->cut += s->cut;
    t->small += s->small;
    t->lines += s->lines;
    t->lines_r += s->lines_r;
    t->hidden += s->hidden; /* [ClaudeCode加筆] */
    t->fast += s->fast;
    if (s->maxL > t->maxL)
        t->maxL = s->maxL;
    if (s->maxL_smooth > t->maxL_smooth)
        t->maxL_smooth = s->maxL_smooth;
}

#ifdef ENABLE_RESTART
/* [ClaudeCode加筆] -r の値を素数表の添字に変換する。誤りならメッセージを出して 0 */
static int parse_restart(const char *prog, const char *spec, const unsigned long *primes, size_t k,
                         int depth, int *idx, int *r)
{
    const char *t = spec;
    int         n = 0;
    while (*t) {
        char         *end;
        unsigned long v = strtoul(t, &end, 10);
        char          num[32];
        snprintf(num, sizeof num, "%.*s", (int)(end - t) < 30 ? (int)(end - t) : 30, t);
        if (n >= depth) {
            char msg_ja[160], msg_en[160];
            snprintf(msg_ja, sizeof msg_ja, "-r の素数の個数が depth (%d) を超えています: '%%s'", depth);
            snprintf(msg_en, sizeof msg_en, "-r has more primes than depth (%d): '%%s'", depth);
            msg_error(prog, msg_ja, msg_en, spec);
            return 0;
        }
        /* 素数表 (昇順) を二分探索 */
        size_t lo = 0, hi = k;
        while (lo < hi) {
            size_t mid = (lo + hi) / 2;
            if (primes[mid] < v)
                lo = mid + 1;
            else
                hi = mid;
        }
        if (lo >= k || primes[lo] != v) {
            msg_error(prog, "-r の %s は max_prime 以下の 4n+1 型素数ではありません",
                      "%s in -r is not a prime of the form 4n+1 <= max_prime", num);
            return 0;
        }
        if (n > 0 && (int)lo <= idx[n - 1]) {
            msg_error(prog, "-r の素数は小さい順に重複なく並べてください: '%s'",
                      "primes in -r must be strictly increasing: '%s'", spec);
            return 0;
        }
        idx[n++] = (int)lo;
        t = *end == ',' ? end + 1 : end;
    }
    *r = n;
    return 1;
}

/* [ClaudeCode加筆] 既存の out000.txt が中断で終わっていて, 引数が同じかを調べる。
 *   よければ 1 (out000.txt がなければ 1) */
static int check_previous_log(const char *prog, const params_t *prm)
{
    FILE *f = fopen(LOG_FILE, "r");
    if (!f)
        return 1;
    char  line[4096], last[4096] = "", key[4096] = "";
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = '\0';
        if (line[0])
            snprintf(last, sizeof last, "%s", line);
        if (!strncmp(line, "# params: ", 10))
            snprintf(key, sizeof key, "%s", line + 10);
    }
    fclose(f);
    if (strcmp(last, STATUS_INTERRUPTED) != 0) {
        msg_error(prog,
                  "%s の最終行が \"" STATUS_INTERRUPTED "\" ではありません。"
                  "中断した計算の続きでなければ, 削除するか別のディレクトリで実行してください",
                  "the last line of %s is not \"" STATUS_INTERRUPTED "\"; "
                  "unless resuming an interrupted run, remove it or run in another directory",
                  LOG_FILE);
        return 0;
    }
    char cur[160];
    format_args(cur, sizeof cur, prm);
    if (strcmp(key, cur) != 0) {
        char msg_ja[512], msg_en[512];
        snprintf(msg_ja, sizeof msg_ja,
                 "引数が前回と異なります (前回: %.200s, 今回: %%s)。T 以外は前回と同じにしてください",
                 key[0] ? key : "unknown");
        snprintf(msg_en, sizeof msg_en,
                 "arguments differ from the previous run (previous: %.200s, now: %%s); "
                 "all but T must be the same",
                 key[0] ? key : "unknown");
        msg_error(prog, msg_ja, msg_en, cur);
        return 0;
    }
    return 1;
}
#endif

/* [ClaudeCode加筆] マルチスレッド版の main 本体 */
int run_multi(const engine_t *e, int argc, char **argv)
{
    /* [ClaudeCode加筆] SIGTERM/SIGINT/SIGUSR2 を全スレッドで止める (以後に作るスレッドに継承される)。
     * 受け取りはシグナル用スレッドの sigwait で行う。それまでに来たものは保留される */
    sigemptyset(&g_sigset);
    sigaddset(&g_sigset, SIGTERM);
    sigaddset(&g_sigset, SIGINT);
    sigaddset(&g_sigset, SIGUSR2);
    pthread_sigmask(SIG_BLOCK, &g_sigset, NULL);

    params_t prm;
    int      pr = parse_args(argc, argv, e->prog, &prm);
    if (pr == PARSE_HELP)
        return EXIT_SUCCESS;
    if (pr == PARSE_ERROR)
        return EXIT_FAILURE;

    /* [ClaudeCode加筆] 素数表を先に作る (再スタート版の -r の確認に使う) */
    double         t0 = now_sec();
    size_t         k;
    unsigned long *primes = sieve_4n1_primes(prm.max_prime, &k);
    int            depth = prm.depth < (int)k ? prm.depth : (int)k;
    long           T = prm.threads;
    int            start_idx[DEPTH_LIMIT + 1], start_r = 0, have_start = 0;

#ifdef ENABLE_RESTART
    /* [ClaudeCode加筆] 再スタート版: -r の確認, 前回のログの確認, 追記で開く */
    if (prm.restart) {
        if (!parse_restart(e->prog, prm.restart, primes, k, depth, start_idx, &start_r)) {
            free(primes);
            return EXIT_FAILURE;
        }
        have_start = 1;
    }
    int log_existed = access(LOG_FILE, F_OK) == 0;
    if (!check_previous_log(e->prog, &prm)) {
        free(primes);
        return EXIT_FAILURE;
    }
    int fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) {
        char msg_ja[256], msg_en[256];
        snprintf(msg_ja, sizeof msg_ja, "%%s を開けません: %s", strerror(errno));
        snprintf(msg_en, sizeof msg_en, "cannot open %%s: %s", strerror(errno));
        msg_error(e->prog, msg_ja, msg_en, LOG_FILE);
        free(primes);
        return EXIT_FAILURE;
    }
#else
    /* out000.txt は O_EXCL で作成し, 既に存在すればエラー (確認と作成を不可分に行う) */
    int fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        if (errno == EEXIST)
            msg_error(e->prog, "%s がすでに存在します。削除するか別のディレクトリで実行してください",
                      "%s already exists; remove it or run in another directory", LOG_FILE);
        else {
            char msg_ja[256], msg_en[256];
            snprintf(msg_ja, sizeof msg_ja, "%%s を作成できません: %s", strerror(errno));
            snprintf(msg_en, sizeof msg_en, "cannot create %%s: %s", strerror(errno));
            msg_error(e->prog, msg_ja, msg_en, LOG_FILE);
        }
        free(primes);
        return EXIT_FAILURE;
    }
#endif
    FILE *log = fdopen(fd, "w");
    if (!log) {
        close(fd);
        free(primes);
        return EXIT_FAILURE;
    }
    setvbuf(log, NULL, _IOLBF, 0); /* ログは 1 行ごとに書き出す */

    if (e->global_init)
        e->global_init();

#ifdef ENABLE_RESTART
    if (log_existed)
        fprintf(log, "#\n# ---- resumed run (appended) ----\n");
#endif
    log_header(log, e->prog, e->libinfo, &prm, primes, k, depth);
    double ncomb = count_combinations(k, depth);
    double skipped = have_start ? comb_rank(start_idx, start_r, k) : 0.0;
    fprintf(log, "# combinations (work units): %.0f, distributed dynamically to %ld threads\n",
            ncomb, T);
    if (have_start) {
        char buf[1024];
        comb_format(buf, sizeof buf, primes, start_idx, start_r);
        fprintf(log, "# resume from combination %s (skipping the first %.0f combinations)\n", buf,
                skipped);
    }

    /* 子スレッドの出力ファイルを先に全部開く (失敗したら計算を始めない) */
    slot_t *slots = xmalloc(sizeof(slot_t) * (size_t)T);
    memset(slots, 0, sizeof(slot_t) * (size_t)T);
    for (long i = 0; i < T; i++) {
        char name[32];
        snprintf(name, sizeof name, "out%03ld.dat", i + 1); /* [ClaudeCode加筆] T <= 999 なので常に 3 桁 */
        int existed = access(name, F_OK) == 0;
#ifdef ENABLE_RESTART
        slots[i].out = fopen(name, "a"); /* [ClaudeCode加筆] 再スタート版は追記 */
#else
        slots[i].out = fopen(name, "w");
#endif
        if (!slots[i].out) {
            int err = errno;
            fprintf(log, "# error: cannot open %s: %s\n", name, strerror(err));
            char msg_ja[256], msg_en[256];
            snprintf(msg_ja, sizeof msg_ja, "%%s を開けません: %s", strerror(err));
            snprintf(msg_en, sizeof msg_en, "cannot open %%s: %s", strerror(err));
            msg_error(e->prog, msg_ja, msg_en, name);
            for (long j = 0; j < i; j++)
                fclose(slots[j].out);
            fclose(log);
            free(slots);
            free(primes);
            return EXIT_FAILURE;
        }
        if (existed)
#ifdef ENABLE_RESTART
            fprintf(log, "# note: %s existed and is appended to\n", name);
#else
            fprintf(log, "# note: %s existed and was overwritten\n", name);
#endif
    }

    queue_t q;
    queue_init(&q, depth, k, have_start ? start_idx : NULL, start_r);

    pthread_condattr_t ca;
    pthread_condattr_init(&ca);
    pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
    pthread_cond_init(&fin_cv, &ca);
    pthread_condattr_destroy(&ca);
    fin_count = 0;

    /* [ClaudeCode加筆] シグナル用スレッド (fin_cv の初期化後に作る) */
    pthread_t sig_th;
    int       sig_th_ok = pthread_create(&sig_th, NULL, signal_main, NULL) == 0;
    if (!sig_th_ok)
        fprintf(log, "# warning: cannot create the signal thread; signals are kept pending\n");

    long started = 0;
    for (long i = 0; i < T; i++) {
        slot_t *s = &slots[i];
        s->id = (int)(i + 1);
        s->e = e;
        s->prm = &prm;
        s->primes = primes;
        s->k = k;
        s->q = &q;
        s->t0 = t0;
        s->h = e->thread_prepare ? e->thread_prepare() : NULL;
        int rc = pthread_create(&s->th, NULL, worker_main, s);
        if (rc != 0) {
            fprintf(log, "# error: pthread_create failed for thread %d: %s\n", s->id,
                    strerror(rc));
            msg_error(e->prog, "スレッドを作成できません: %s", "cannot create thread: %s",
                      strerror(rc));
            /* 作成済みのスレッドに残りの作業をさせて終える (normal end は出さない) */
            if (e->thread_cleanup && s->h)
                e->thread_cleanup(s->h);
            s->h = NULL;
            break;
        }
        started++;
    }
    fprintf(log, "# %ld threads started (elapsed %.3f s)\n", started, now_sec() - t0);

    /* 親スレッドは子スレッドの終了を待ちながら定期的に進捗を記録する。
     * [ClaudeCode加筆] シグナル用スレッドからも起こされ, SIGUSR2 の表示と中断の記録を行う */
    int             stop_logged = 0;
    struct timespec deadline;
    clock_gettime(CLOCK_MONOTONIC, &deadline);
    deadline.tv_sec += PROGRESS_INTERVAL;
    pthread_mutex_lock(&fin_mu);
    while (fin_count < started) {
        int sig = atomic_load(&g_stop);
        int usr2 = atomic_exchange(&g_usr2, 0);
        if (usr2 || (sig && !stop_logged)) {
            pthread_mutex_unlock(&fin_mu);
            char last[1024], next[1024];
            int  next_r;
            describe_position(&q, slots, started, primes, last, sizeof last, next, sizeof next,
                              &next_r);
            if (usr2)
                fprintf(log,
                        "# status (SIGUSR2): elapsed=%.1f s, last completed combination: %s "
                        "(all combinations up to it are completed), restart point: %s\n",
                        now_sec() - t0, last, next);
            if (sig && !stop_logged) {
                fprintf(log,
                        "# %s received at elapsed=%.1f s: stopping after the combinations "
                        "being computed are finished\n",
                        signame(sig), now_sec() - t0);
                /* [ClaudeCode加筆] 打ち切りなし/大きな max_len では 1 つの組合せが長くかかりうる */
                if (prm.max_len == 0 || prm.max_len > SLOW_STOP_MAX_LEN)
                    fprintf(log, "# note: max_len=%lu%s, so finishing the current combinations "
                                 "(and stopping) may take a long time\n",
                            prm.max_len, prm.max_len ? " is large" : " (unlimited)");
                stop_logged = 1;
            }
            pthread_mutex_lock(&fin_mu);
            continue;
        }
        int rc = pthread_cond_timedwait(&fin_cv, &fin_mu, &deadline);
        if (rc == ETIMEDOUT && fin_count < started) {
            int fc = fin_count;
            pthread_mutex_unlock(&fin_mu);
            pthread_mutex_lock(&q.mu);
            int                rr = q.r;
            unsigned long long dd = q.dispatched;
            int                dn = q.done;
            pthread_mutex_unlock(&q.mu);
            double done_all = skipped + (double)dd; /* [ClaudeCode加筆] 再開時は飛ばした分を含める */
            fprintf(log,
                    "# progress: elapsed=%.0f s, combinations dispatched=%.0f/%.0f (%.1f%%), "
                    "current r=%d%s, threads finished=%d/%ld\n",
                    now_sec() - t0, done_all, ncomb,
                    ncomb > 0 ? 100.0 * done_all / ncomb : 100.0, dn ? depth : rr,
                    dn ? " (all dispatched)" : "", fc, started);
            deadline.tv_sec += PROGRESS_INTERVAL;
            pthread_mutex_lock(&fin_mu);
        }
    }
    pthread_mutex_unlock(&fin_mu);
    if (atomic_load(&g_stop) && !stop_logged) /* [ClaudeCode加筆] 子が先に終わった場合 */
        fprintf(log, "# %s received at elapsed=%.1f s: threads stopped\n",
                signame(atomic_load(&g_stop)), now_sec() - t0);

    stats_t total;
    memset(&total, 0, sizeof total);
    int io_error = 0;
    for (long i = 0; i < started; i++) {
        slot_t *s = &slots[i];
        pthread_join(s->th, NULL);
        if (e->thread_cleanup && s->h)
            e->thread_cleanup(s->h);
        stats_add(&total, &s->st);
        if (fclose(s->out) != 0 || s->io_error) {
            io_error = 1;
            fprintf(log, "# error: write error on out%03d.dat\n", s->id);
        }
        s->out = NULL;
        fprintf(log,
                "# thread %d: D tested=%llu odd=%llu cut=%llu lines=%llu (with R=%llu), "
                "hidden=%llu, finished at %.3f s%s\n", /* [ClaudeCode加筆] hidden (-q), 中断 */
                s->id, s->st.tested, s->st.odd, s->st.cut, s->st.lines, s->st.lines_r,
                s->st.hidden, s->elapsed, s->stopped ? " (stopped by request)" : "");
    }
    for (long i = started; i < T; i++)
        if (slots[i].out)
            fclose(slots[i].out);

    /* [ClaudeCode加筆] シグナル用スレッドを終わらせる (以後のシグナルは保留のまま終了する) */
    if (sig_th_ok) {
        atomic_store(&g_sig_quit, 1);
        pthread_kill(sig_th, SIGUSR2);
        pthread_join(sig_th, NULL);
    }

    log_summary(log, &total, &prm, now_sec() - t0);

    /* [ClaudeCode加筆] 中断: 再スタート地点を書いて interrupted で終える */
    int sig = atomic_load(&g_stop);
    char last[1024], next[1024];
    int  next_r;
    int  incomplete = describe_position(&q, slots, started, primes, last, sizeof last, next,
                                        sizeof next, &next_r);
    int  ok = (started == T) && !io_error;
    int  ret;
    if (sig && incomplete) {
        fprintf(log, "# interrupted by %s\n", signame(sig));
        fprintf(log, "# last completed combination: %s (all combinations up to it are completed)\n",
                last);
        if (next_r == 0) {
            fprintf(log, "# restart point: the first combination (resume without -r)\n");
        } else {
            fprintf(log, "# restart point (first combination not completed): %s\n", next);
        }
        const char *base = e->prog;
        char        resume_prog[64];
        size_t      lb = strlen(base), ls = strlen(PROG_SUFFIX);
        if (ls && lb >= ls && !strcmp(base + lb - ls, PROG_SUFFIX))
            snprintf(resume_prog, sizeof resume_prog, "%s", base);
        else
            snprintf(resume_prog, sizeof resume_prog, "%s_re", base);
        char rarg[1100] = "";
        if (next_r > 0)
            snprintf(rarg, sizeof rarg, " -r %s", next);
        char mlen[32] = "";
        if (prm.max_len != DEFAULT_MAX_LEN)
            snprintf(mlen, sizeof mlen, " %lu", prm.max_len);
        fprintf(log, "# to resume: %s%s%s %ld %lu %d%s  (T may be changed)\n", resume_prog,
                prm.quiet ? " -q" : "", rarg, T, prm.max_prime, prm.depth, mlen);
        if (!ok)
            fprintf(log, "# note: there were errors (see above)\n");
        fprintf(log, STATUS_INTERRUPTED "\n");
        ret = 128 + sig;
    } else {
        if (sig)
            fprintf(log, "# %s received after all combinations were completed\n", signame(sig));
        if (ok)
            fprintf(log, "# exit status : normal end\n");
        else
            fprintf(log, "# exit status : abnormal end\n");
        ret = ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    if (e->global_close)
        e->global_close();
    pthread_cond_destroy(&fin_cv);
    pthread_mutex_destroy(&q.mu);
    free(slots);
    free(primes);
    if (fclose(log) != 0 && ret == EXIT_SUCCESS)
        ret = EXIT_FAILURE;
    return ret;
}
