/*
  search2 : 素因数分解表から円周率の arctan 関係式 (Machin-like formula) を探索する
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  初版作成: 2026年12月18日 (JST)
  last updated : 2026年12月19日 (JST)

  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。

  使い方: search2 [オプション] T max_prime depth

  親スレッドは素数の組み合わせの先頭部分 (JOB) を作って子スレッドに渡し、
  進行ログを out000.txt に書く。子スレッド n (1..T) は JOB の残りを探索し、
  見つけた関係式を outNNN.dat (NNN = 001..T) に書く。

  [ClaudeCode加筆] 2026/12/19 中断と再スタート
  kill -USR2 PID で、先頭から連続して完了した最後の JOB を進行ログと標準エラーに書く。
  kill PID (SIGTERM) と Ctrl-C (SIGINT) で、開始済みの JOB を処理してから終了し、再スタート地点
  (次に処理する JOB) を書く (Control 構造体のコメントを参照)。
  -DENABLE_RESTART を付けてコンパイルしたもの (search2_re) は、-r/--restart で再スタート地点から
  探索を始め、out000.txt と out*.dat に追記する。
*/
#include "common.h"
#include "logger.h"
#include "prime_table.h"
#include "search.h"
#include "term_table.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <fcntl.h>
#include <getopt.h>
#include <memory>
#include <mutex>
#include <pthread.h>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

namespace
{

constexpr int MAX_THREADS = 999;
constexpr uint32_t BUILTIN_MAX_PRIME = 65521;
constexpr int PROGRESS_INTERVAL = 60; // 進行ログの間隔 (秒)
constexpr size_t BATCH_SIZE = 64;     // 1回に子スレッドへ渡す JOB の数の上限
// 小さい素数を含む先頭の JOB は重いので、JOB の数が少ないうちは1個ずつ渡し、
// 作った JOB の数に応じて BATCH_SIZE まで増やす (負荷の偏りを防ぐ)
constexpr uint32_t SPLIT_INDEX = 32;  // JOB を細かく分ける素数の番号の境 (32番目の 4n+1 型素数は 409)
const char *LOG_FILE = "out000.txt";
constexpr int EXIT_INTERRUPTED = 3; // [ClaudeCode加筆] 2026/12/19 kill (SIGTERM) で中断したときの終了コード
#ifdef ENABLE_RESTART
const char *PROG_NAME = "search2_re"; // [ClaudeCode加筆] 2026/12/19
#else
const char *PROG_NAME = "search2";
#endif

const char *g_prog = "search2";

void help_en();

void help()
{
  if(lang_is_japanese())
    printf("使い方: %s [オプション] T max_prime depth\n"
           "\n"
           "素因数分解表をもとに、円周率の arctan 関係式 (Machin-like formula)\n"
           "  k*π/4 = c1*arctan(u1/x1) + c2*arctan(u2/x2) + ...\n"
           "を探索します。4n+1 型素数を depth 個組み合わせ、その素数だけを素因数に持つ\n"
           "x^2+u^2 から関係式を求めます (「共通の素数を目印にして探す方法」)。\n"
           "\n"
           "引数:\n"
           "  T          子スレッドの数 (1〜%d)\n"
           "  max_prime  使う 4n+1 型素数の最大値 (-p が無いときは %u 以下)\n"
           "  depth      組み合わせる 4n+1 型素数の個数 (1〜%d)。関係式に現れる\n"
           "             4n+1 型素数がちょうど depth 種類のものを出力します。\n"
           "\n"
           "オプション:\n"
           "  -i, --input-file FILE   素因数分解表を FILE から読む (省略時と - は標準入力)\n"
           "  -p, --prime-table FILE  4n+1 型素数の表を FILE (CSV) から読む。1行に\n"
           "                          「素数,a,b」(素数 = a^2+b^2, a > b) を書き、素数は\n"
           "                          昇順で最大 2^32-1。two_squares_tb.gp で作れます。\n"
           "                          表に無い素数を含む項は使いません。\n"
           "                          省略時は %u 以下の素数を内部で作ります。\n"
           "  -l, --cost-limit NUM    関係式の評価値 (cost) の上限。cost が NUM 以上の\n"
           "                          関係式は出力しません。評価値が NUM 以上の項は\n"
           "                          入力の読み込み時に捨てます。NUM が 100 未満なら\n"
           "                          100 とします。省略時は制限無し。\n"
           "  -z, --zero              k = 0 の関係式も出力する (省略時は件数だけをログに書く)\n"
           "  -h, --help              この説明を表示する\n"
           "  -v, --version           バージョンを表示する\n"
           "\n"
           "素因数分解表の書式 (1行に1個, 素因数は昇順):\n"
           "  x:素因数1,素因数2,...,素因数n.      (x^2+1 の素因数分解, x >= 2)\n"
           "  x/u:素因数1,素因数2,...,素因数n.    (x^2+u^2 の素因数分解, x > u >= 1)\n"
           "\n"
           "出力ファイル (カレントディレクトリ):\n"
           "  out000.txt  親スレッドの進行ログ (行頭は #)。既にあるとエラーになります。\n"
           "              正常に終わると最後に \"# exit status : normal end\" を書きます。\n"
           "  out001.dat  子スレッド1が見つけた関係式 (out002.dat, ... も同様)\n"
           "\n"
           "関係式の書式:\n"
           "  N, cost, wcost, min_x, k, +c1*a(u1/x1)+c2*a(u2/x2)..., [p1, p2, ...].\n"
           "  a(u/x) は arctan(u/x)。k*π/4 が右辺に等しい (-z が無ければ k >= 1 のものだけ)。\n"
           "\n"
           "例:\n"
           "  ./%s 4 30 2 -i nC3_64k-64bit-sort.dat\n"
           "  cat nC3_64k-64bit-sort.dat nC3-e2-p32-m65536.dat | ./%s 8 65521 3\n",
           g_prog, MAX_THREADS, BUILTIN_MAX_PRIME, MAX_DEPTH, BUILTIN_MAX_PRIME, g_prog, g_prog);
  else
    help_en();
  // [ClaudeCode加筆] 2026/12/19 中断と再スタート
  if(lang_is_japanese())
    {
      printf("\n"
             "シグナル:\n"
             "  kill -USR2 PID  先頭から連続して計算が完了した最後の素数の組み合わせを\n"
             "                  out000.txt と標準エラーに書きます (計算は続けます)。\n"
             "  kill PID        開始済みの組み合わせを処理してから終了します (Ctrl-C も同じ)。\n"
             "                  再スタート地点 (次に処理する組み合わせ) を書き、out000.txt の\n"
             "                  最後に \"# exit status : interrupted the program\" を書きます。\n"
             "                  終了コードは %d です。\n",
             EXIT_INTERRUPTED);
#ifdef ENABLE_RESTART
      printf("\n"
             "再スタート (search2_re):\n"
             "  -r, --restart 素数1,素数2,...\n"
             "                  中断したときに表示された再スタート地点から探索を始めます。\n"
             "                  out000.txt と out*.dat には追記します。out000.txt がある場合は、\n"
             "                  最後の行が \"# exit status : interrupted the program\" で、\n"
             "                  max_prime, depth, -l, -z が前回と同じでなければエラーです。\n"
             "                  例: %s 16 65521 4 -i in.dat -r 5,13,29\n",
             g_prog);
#endif
    }
  else
    {
      printf("\n"
             "Signals:\n"
             "  kill -USR2 PID  write the last combination of primes up to which all the\n"
             "                  computation is completed, to out000.txt and stderr (the\n"
             "                  computation continues).\n"
             "  kill PID        finish the combinations already started, then exit (Ctrl-C\n"
             "                  does the same). The restart point (the next combination\n"
             "                  to process) is written, and the last line of out000.txt is\n"
             "                  \"# exit status : interrupted the program\". Exit code %d.\n",
             EXIT_INTERRUPTED);
#ifdef ENABLE_RESTART
      printf("\n"
             "Restart (search2_re):\n"
             "  -r, --restart PRIME1,PRIME2,...\n"
             "                  start the search from the restart point shown when it was\n"
             "                  interrupted. out000.txt and out*.dat are appended to. If\n"
             "                  out000.txt exists, its last line must be \"# exit status :\n"
             "                  interrupted the program\" and max_prime, depth, -l and -z\n"
             "                  must be the same as in the previous run.\n"
             "                  Example: %s 16 65521 4 -i in.dat -r 5,13,29\n",
             g_prog);
#endif
    }
}

void help_en()
{
  printf("Usage: %s [options] T max_prime depth\n"
           "\n"
           "Searches arctan relations for pi (Machin-like formulas)\n"
           "  k*pi/4 = c1*arctan(u1/x1) + c2*arctan(u2/x2) + ...\n"
           "from a table of factorizations of x^2+u^2. It combines depth primes of the\n"
           "form 4n+1 and solves for relations among the x^2+u^2 whose prime factors are\n"
           "only those primes (\"the method that uses common primes as landmarks\").\n"
           "\n"
           "Arguments:\n"
           "  T          number of worker threads (1-%d)\n"
           "  max_prime  largest prime of the form 4n+1 to use (<= %u without -p)\n"
           "  depth      number of primes of the form 4n+1 to combine (1-%d). Relations\n"
           "             that contain exactly depth such primes are output.\n"
           "\n"
           "Options:\n"
           "  -i, --input-file FILE   read the factor table from FILE (default and -: stdin)\n"
           "  -p, --prime-table FILE  read the table of primes of the form 4n+1 from FILE\n"
           "                          (CSV). Each line is \"prime,a,b\" (prime = a^2+b^2,\n"
           "                          a > b), primes ascending, at most 2^32-1. It can be\n"
           "                          made with two_squares_tb.gp. Terms with a prime that\n"
           "                          is not in the table are not used.\n"
           "                          Default: primes up to %u are generated internally.\n"
           "  -l, --cost-limit NUM    upper limit of the cost of a relation. Relations whose\n"
           "                          cost is NUM or more are not output, and terms whose\n"
           "                          cost is NUM or more are discarded when reading the\n"
           "                          input. A NUM below 100 is taken as 100.\n"
           "                          Default: no limit.\n"
           "  -z, --zero              also output relations with k = 0 (default: only their\n"
           "                          number is written to the log)\n"
           "  -h, --help              show this help\n"
           "  -v, --version           show the version\n"
           "\n"
           "Format of the factor table (one per line, prime factors ascending):\n"
           "  x:p1,p2,...,pn.      (factorization of x^2+1, x >= 2)\n"
           "  x/u:p1,p2,...,pn.    (factorization of x^2+u^2, x > u >= 1)\n"
           "\n"
           "Output files (in the current directory):\n"
           "  out000.txt  progress log of the main thread (lines start with #). It is an\n"
           "              error if the file already exists. On success the last line is\n"
           "              \"# exit status : normal end\".\n"
           "  out001.dat  relations found by worker thread 1 (also out002.dat, ...)\n"
           "\n"
           "Format of a relation:\n"
           "  N, cost, wcost, min_x, k, +c1*a(u1/x1)+c2*a(u2/x2)..., [p1, p2, ...].\n"
           "  a(u/x) is arctan(u/x); k*pi/4 equals the right side (only k >= 1 without -z).\n"
           "\n"
           "Examples:\n"
           "  ./%s 4 30 2 -i nC3_64k-64bit-sort.dat\n"
           "  cat nC3_64k-64bit-sort.dat nC3-e2-p32-m65536.dat | ./%s 8 65521 3\n",
           g_prog, MAX_THREADS, BUILTIN_MAX_PRIME, MAX_DEPTH, BUILTIN_MAX_PRIME, g_prog, g_prog);
}

[[noreturn]] void usage_error(const std::string &msg)
{
  fprintf(stderr, "%s: %s\n", g_prog, msg.c_str());
  fprintf(stderr, "%s", L("詳しくは -h を付けて実行してください。\n", "Run with -h for help.\n"));
  exit(2);
}

// 10進の整数を読む。範囲外や数でなければ false
bool parse_ulong(const char *s, unsigned long long lo, unsigned long long hi, unsigned long long &v)
{
  if(!s || !*s)
    return false;
  for(const char *p = s; *p; p++)
    if(*p < '0' || *p > '9')
      return false;
  errno = 0;
  char *e;
  v = strtoull(s, &e, 10);
  if(errno || *e)
    return false;
  return v >= lo && v <= hi;
}

std::string now_string()
{
  time_t t = time(nullptr);
  struct tm tm;
  localtime_r(&t, &tm);
  char buf[64];
  strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S %Z", &tm);
  return buf;
}

// ---- 親スレッドから子スレッドへ JOB を渡すキュー ----------------------------
// [ClaudeCode加筆] 2026/12/19 中断と再スタートのため、JOB に通し番号を付け、Batch を JobRecord (共有) にした。
struct JobRecord
{
  uint64_t seq0 = 0;         // 先頭の JOB の通し番号 (0 から。JOB を作った順 = 辞書順)
  std::vector<uint32_t> pre; // 組み合わせの先頭部分 (素数の番号) を並べたもの
  std::vector<int> len;      // 各 JOB の長さ
  std::vector<size_t> pos;   // 各 JOB の pre の中の位置
  size_t done = 0;           // 先頭から処理を終えた JOB の数 (1個の子スレッドが順に処理する。g_ctl.m で保護)
  size_t size() const { return len.size(); }
  void add(const uint32_t *p, int n)
  {
    pos.push_back(pre.size());
    pre.insert(pre.end(), p, p + n);
    len.push_back(n);
  }
};
typedef std::shared_ptr<JobRecord> JobPtr;

class JobQueue
{
public:
  explicit JobQueue(size_t cap) : cap(cap) {}
  // 満杯なら待つ。待っている間、1秒ごとに tick を呼ぶ。
  // [ClaudeCode加筆] 2026/12/19 abort() の後は入れずに false を返す
  template <class F> bool push(JobPtr b, F tick)
  {
    std::unique_lock<std::mutex> lk(m);
    while(q.size() >= cap && !closed)
      {
        cv_push.wait_for(lk, std::chrono::seconds(1));
        if(q.size() >= cap && !closed)
          {
            lk.unlock();
            tick();
            lk.lock();
          }
      }
    if(closed)
      return false;
    q.push_back(std::move(b));
    cv_pop.notify_one();
    return true;
  }
  bool pop(JobPtr &b)
  {
    std::unique_lock<std::mutex> lk(m);
    cv_pop.wait(lk, [&] { return !q.empty() || closed; });
    if(q.empty())
      return false;
    b = std::move(q.front());
    q.pop_front();
    cv_push.notify_one();
    return true;
  }
  void close()
  {
    std::lock_guard<std::mutex> lk(m);
    closed = true;
    cv_pop.notify_all();
    cv_push.notify_all();
  }
  // [ClaudeCode加筆] 2026/12/19 中断: キューに残っている JOB を捨てて閉じる
  void abort()
  {
    std::lock_guard<std::mutex> lk(m);
    q.clear();
    closed = true;
    cv_pop.notify_all();
    cv_push.notify_all();
  }

private:
  size_t cap;
  std::mutex m;
  std::condition_variable cv_push, cv_pop;
  std::deque<JobPtr> q;
  bool closed = false;
};

/* [ClaudeCode加筆] 2026/12/19
  中断 (kill PID = SIGTERM, Ctrl-C = SIGINT) と進行状況の問い合わせ (kill -USR2 PID) のための共有状態。
  シグナルは専用のスレッドが sigwait() で受ける (他のスレッドではシグナルを止めておく)。

  中断の手順:
    1. stop を立てた時点で開始済みの JOB の最大の通し番号を M とする (以後 M は変わらない)。
    2. 親スレッドは JOB を作るのをやめ、キューに残った JOB は捨てる。
    3. 子スレッドは、手元の JOB のうち通し番号が M 以下のものを最後まで処理し、M より大きいものは捨てる。
    4. 全ての子スレッドが終わると、通し番号 M 以下の JOB は全て完了、M+1 以降は全て未処理になる。
       JOB は辞書順に作るので、JOB M+1 の先頭部分を再スタート地点として表示する (重複も抜けも無い)。
*/
struct Control
{
  std::mutex m;
  std::atomic<bool> stop{false}; // 中断の指示を受けた
  bool finished = false;         // main が終わりの処理に入った (以後シグナルは無視する)
  int64_t max_started = -1;      // 開始した JOB の通し番号の最大値 (stop の後は変わらない)
  std::deque<JobPtr> recs;       // 完了していない JOB を含む JobRecord (通し番号の順)
  JobPtr last_done;              // 先頭から連続して完了した最後の JobRecord (文字列は必要なときに作る)
  uint64_t done_contig = 0;      // 先頭から連続して完了した JOB の数
  JobQueue *queue = nullptr;
  Logger *log = nullptr;
  const PrimeTable *pt = nullptr;
};
Control g_ctl;

std::string prefix_string(const PrimeTable &pt, const uint32_t *p, int len)
{
  std::string s;
  for(int i = 0; i < len; i++)
    {
      if(i)
        s += ',';
      s += std::to_string(pt.v[p[i]].p);
    }
  return s;
}

std::string job_string(const JobRecord &r, size_t j)
{
  return prefix_string(*g_ctl.pt, &r.pre[r.pos[j]], r.len[j]);
}

// 先頭から連続して完了した JobRecord を取り除く (g_ctl.m を持って呼ぶ)
void retire_records()
{
  while(!g_ctl.recs.empty() && g_ctl.recs.front()->done == g_ctl.recs.front()->size())
    {
      const JobPtr &f = g_ctl.recs.front();
      if(f->size() > 0)
        g_ctl.last_done = f;
      g_ctl.done_contig += f->size();
      g_ctl.recs.pop_front();
    }
}

// 先頭から連続して完了した最後の JOB (g_ctl.m を持って呼ぶ)
std::string completed_up_to()
{
  if(!g_ctl.recs.empty() && g_ctl.recs.front()->done > 0)
    return job_string(*g_ctl.recs.front(), g_ctl.recs.front()->done - 1);
  return g_ctl.last_done ? job_string(*g_ctl.last_done, g_ctl.last_done->size() - 1) : std::string("none");
}

// シグナルを受けるスレッド
void signal_thread(sigset_t ss)
{
  for(;;)
    {
      int sig = 0;
      if(sigwait(&ss, &sig) != 0)
        continue;
      std::lock_guard<std::mutex> lk(g_ctl.m);
      if(g_ctl.finished || !g_ctl.log)
        continue;
      if(sig == SIGUSR2)
        {
          std::string s = completed_up_to();
          g_ctl.log->log("SIGUSR2: completed up to: %s (jobs completed in order=%llu), time: %s", s.c_str(),
                         (unsigned long long)(g_ctl.done_contig + (g_ctl.recs.empty() ? 0 : g_ctl.recs.front()->done)),
                         now_string().c_str());
          fprintf(stderr, "%s: %s%s\n", g_prog, L("完了した最後の組み合わせ: ", "completed up to: "), s.c_str());
          continue;
        }
      if(g_ctl.stop)
        continue;
      g_ctl.stop = true;
      g_ctl.log->log("%s received: stopping (jobs already started are finished first), time: %s",
                     sig == SIGTERM ? "SIGTERM" : "SIGINT", now_string().c_str());
      fprintf(stderr, "%s: %s\n", g_prog,
              L("中断します (開始済みの組み合わせを処理してから終了します)",
                "stopping (jobs already started are finished first)"));
      if(g_ctl.queue)
        g_ctl.queue->abort();
    }
}

struct Totals
{
  uint64_t prefixes = 0, states = 0, leaves = 0, circuits = 0, formulas = 0, zero = 0, warnings = 0;
};

Totals sum_stats(const std::vector<std::unique_ptr<SearchStats>> &v)
{
  Totals t;
  for(auto &s : v)
    {
      t.prefixes += s->prefixes.load(std::memory_order_relaxed);
      t.states += s->states.load(std::memory_order_relaxed);
      t.leaves += s->leaves.load(std::memory_order_relaxed);
      t.circuits += s->circuits.load(std::memory_order_relaxed);
      t.formulas += s->formulas.load(std::memory_order_relaxed);
      t.zero += s->zero.load(std::memory_order_relaxed);
      t.warnings += s->warnings.load(std::memory_order_relaxed);
    }
  return t;
}

} // namespace

int main(int argc, char **argv)
{
  if(argc > 0 && argv[0])
    {
      const char *b = strrchr(argv[0], '/');
      g_prog = b ? b + 1 : argv[0];
    }

  // [ClaudeCode加筆] 2026/12/19 SIGTERM, SIGINT, SIGUSR2 は全てのスレッドで止めておき、専用のスレッドが sigwait() で受ける
  // (スレッドを作る前に止めると、作ったスレッドにも引き継がれる)
  sigset_t sigs;
  sigemptyset(&sigs);
  sigaddset(&sigs, SIGTERM);
  sigaddset(&sigs, SIGINT);
  sigaddset(&sigs, SIGUSR2);
  pthread_sigmask(SIG_BLOCK, &sigs, nullptr);

  // コマンドライン (getopt_long が argv を並べ替える前に記録する)
  std::string cmdline;
  for(int i = 0; i < argc; i++)
    {
      if(i)
        cmdline += ' ';
      cmdline += argv[i];
    }

  // ---- 引数の解析 ---------------------------------------------------------
  const char *input_file = nullptr;
  const char *prime_file = nullptr;
  double cost_limit = HUGE_VAL; // [ClaudeCode加筆] 2026/12/19 -l
  bool show_zero = false;       // [ClaudeCode加筆] 2026/12/19 -z
  std::vector<unsigned long long> restart_primes; // [ClaudeCode加筆] 2026/12/19 -r (search2_re のみ)
  static const struct option longopts[] = {{"input-file", required_argument, nullptr, 'i'},
                                           {"prime-table", required_argument, nullptr, 'p'},
                                           {"cost-limit", required_argument, nullptr, 'l'}, // [ClaudeCode加筆]
                                           {"zero", no_argument, nullptr, 'z'},              // [ClaudeCode加筆]
#ifdef ENABLE_RESTART
                                           {"restart", required_argument, nullptr, 'r'}, // [ClaudeCode加筆]
#endif
                                           {"help", no_argument, nullptr, 'h'},
                                           {"version", no_argument, nullptr, 'v'},
                                           {nullptr, 0, nullptr, 0}};
  opterr = 0;
  int c;
#ifdef ENABLE_RESTART
  const char *optstring = ":i:p:l:zr:hv";
#else
  const char *optstring = ":i:p:l:zhv";
#endif
  while((c = getopt_long(argc, argv, optstring, longopts, nullptr)) != -1)
    {
      switch(c)
        {
        case 'i':
          input_file = optarg;
          break;
        case 'p':
          prime_file = optarg;
          break;
        case 'l': // [ClaudeCode加筆] 2026/12/19 旧プログラムの -l と同じく 100 未満は 100 にする
          {
            char *end = nullptr;
            errno = 0;
            double v = strtod(optarg, &end);
            if(end == optarg || *end != '\0' || errno != 0 || !std::isfinite(v) || v <= 0)
              usage_error(std::string(L("-l (評価値の上限) は正の数で指定してください: ",
                                        "-l (cost limit) must be a positive number: ")) +
                          optarg);
            cost_limit = std::max(v, 100.0);
          }
          break;
        case 'z': // [ClaudeCode加筆] 2026/12/19
          show_zero = true;
          break;
#ifdef ENABLE_RESTART
        case 'r': // [ClaudeCode加筆] 2026/12/19 再スタート地点 "素数1,素数2,..."
          {
            restart_primes.clear();
            std::string a = optarg, tok;
            bool ok = !a.empty() && a.back() != ',';
            for(size_t i = 0; ok && i <= a.size(); i++)
              {
                if(i == a.size() || a[i] == ',')
                  {
                    unsigned long long v;
                    if(!parse_ulong(tok.c_str(), 5, 0xFFFFFFFFull, v) ||
                       (!restart_primes.empty() && v <= restart_primes.back()))
                      ok = false;
                    else
                      restart_primes.push_back(v);
                    tok.clear();
                  }
                else
                  tok += a[i];
              }
            if(!ok)
              usage_error(std::string(L("-r (再スタート地点) は \"素数1,素数2,...\" (昇順) で指定してください: ",
                                        "-r (restart point) must be \"prime1,prime2,...\" in ascending order: ")) +
                          optarg);
          }
          break;
#endif
        case 'h':
          help();
          return 0;
        case 'v':
          printf("%s %s\n", PROG_NAME, SEARCH2_VERSION);
          return 0;
        case ':':
          usage_error(std::string(L("オプションに引数がありません: ", "option requires an argument: ")) +
                      (optopt ? std::string("-") + (char)optopt : std::string(argv[optind - 1])));
        default:
          usage_error(std::string(L("不明なオプションです: ", "unknown option: ")) +
                      (optopt ? std::string("-") + (char)optopt : std::string(argv[optind - 1])));
        }
    }
  int npos = argc - optind;
  if(npos < 3)
    usage_error(L("引数 T, max_prime, depth が必要です", "arguments T, max_prime and depth are required"));
  if(npos > 3)
    usage_error(std::string(L("余分な引数があります: ", "too many arguments: ")) + argv[optind + 3]);

  unsigned long long T, max_prime, depth;
  if(!parse_ulong(argv[optind], 1, MAX_THREADS, T))
    usage_error(std::string(L("T (スレッド数) は 1〜999 の整数で指定してください: ",
                              "T (number of threads) must be an integer from 1 to 999: ")) +
                argv[optind]);
  if(!parse_ulong(argv[optind + 1], 5, 0xFFFFFFFFull, max_prime))
    usage_error(std::string(L("max_prime は 5〜4294967295 の整数で指定してください: ",
                              "max_prime must be an integer from 5 to 4294967295: ")) +
                argv[optind + 1]);
  if(!prime_file && max_prime > BUILTIN_MAX_PRIME)
    usage_error(std::string(L("-p (素数表) を指定しない場合、max_prime は 65521 以下です: ",
                              "max_prime must be at most 65521 unless -p (prime table) is given: ")) +
                argv[optind + 1]);
  if(!parse_ulong(argv[optind + 2], 1, MAX_DEPTH, depth))
    usage_error(std::string(L("depth は 1〜32 の整数で指定してください: ",
                              "depth must be an integer from 1 to 32: ")) +
                argv[optind + 2]);
  if(input_file && strcmp(input_file, "-") == 0)
    input_file = nullptr;
  if(restart_primes.size() > depth) // [ClaudeCode加筆] 2026/12/19
    usage_error(std::string(L("-r (再スタート地点) の素数の個数が depth より多いです: ",
                              "-r (restart point) has more primes than depth: ")) +
                std::to_string(restart_primes.size()));
  for(unsigned long long q : restart_primes)
    if(q > max_prime)
      usage_error(std::string(L("-r (再スタート地点) に max_prime より大きい素数があります: ",
                                "-r (restart point) has a prime larger than max_prime: ")) +
                  std::to_string(q));

  // [ClaudeCode加筆] 2026/12/19 進行ログに書く設定 (再スタート時に前回の値と比べる)
  char setting_buf[128];
  snprintf(setting_buf, sizeof setting_buf, "max_prime=%llu, depth=%llu", max_prime, depth);
  const std::string setting_md = setting_buf;
  std::string setting_cost = "cost limit=none";
  if(cost_limit < HUGE_VAL)
    {
      snprintf(setting_buf, sizeof setting_buf, "cost limit=%g (relations and terms with cost >= limit are discarded)",
               cost_limit);
      setting_cost = setting_buf;
    }
  const std::string setting_zero = std::string("zero relations (k=0): ") + (show_zero ? "output" : "counted only");

  FILE *in = stdin;
  if(input_file)
    {
      in = fopen(input_file, "r");
      if(!in)
        usage_error(std::string(L("入力ファイルを開けません: ", "cannot open the input file: ")) + input_file + ": " +
                    strerror(errno));
    }
  if(prime_file && access(prime_file, R_OK) != 0)
    usage_error(std::string(L("素数表のファイルを開けません: ", "cannot open the prime table file: ")) + prime_file +
                ": " + strerror(errno));

  // ---- 進行ログ ----------------------------------------------------------
  Logger log;
  bool appending = false;     // [ClaudeCode加筆] 2026/12/19 search2_re で前回の out000.txt に追記している
  std::string prev_rp;        // [ClaudeCode加筆] 2026/12/19 前回の再スタート地点
  bool search_started = false; // [ClaudeCode加筆] 2026/12/19 子スレッドを始めた
#ifdef ENABLE_RESTART
  // [ClaudeCode加筆] 2026/12/19 search2_re: out000.txt があれば、最後の行が中断の記録であること、
  // max_prime, depth, -l, -z が前回と同じであることを確かめて、追記する。
  {
    FILE *f = fopen(LOG_FILE, "r");
    if(f)
      {
        appending = true;
        std::string last, last_md, last_cost, last_zero, last_rp, line;
        char buf[4096];
        while(fgets(buf, sizeof buf, f))
          {
            line += buf;
            if(line.empty() || line.back() != '\n')
              continue; // 長い行の続き
            line.pop_back();
            if(!line.empty() && line.back() == '\r')
              line.pop_back();
            if(!line.empty())
              last = line;
            auto starts = [&](const char *h) { return line.compare(0, strlen(h), h) == 0; };
            if(starts("# threads="))
              {
                size_t k = line.find("max_prime=");
                last_md = (k == std::string::npos) ? "" : line.substr(k);
              }
            else if(starts("# cost limit="))
              last_cost = line.substr(2);
            else if(starts("# zero relations (k=0): "))
              last_zero = line.substr(2);
            else if(starts("# restart point: "))
              last_rp = line.substr(17, line.find(" (") == std::string::npos ? std::string::npos : line.find(" (") - 17);
            line.clear();
          }
        if(!line.empty())
          last = line;
        fclose(f);
        if(last != "# exit status : interrupted the program")
          usage_error(std::string(L("out000.txt の最後の行が \"# exit status : interrupted the program\" ではありません "
                                    "(中断した探索の記録ではないので再スタートできません)",
                                    "the last line of out000.txt is not \"# exit status : interrupted the program\" "
                                    "(it is not a record of an interrupted search, so it cannot be restarted)")));
        if(last_md != setting_md)
          usage_error(std::string(L("max_prime, depth が前回と違います。前回: ", "max_prime or depth differs from the "
                                                                              "previous run. previous: ")) +
                      last_md + L(", 今回: ", ", now: ") + setting_md);
        if(last_cost != setting_cost || last_zero != setting_zero)
          usage_error(std::string(L("-l, -z の指定が前回と違います。前回: ", "-l or -z differs from the previous run. "
                                                                          "previous: ")) +
                      last_cost + "; " + last_zero);
        prev_rp = last_rp;
        if(restart_primes.empty())
          usage_error(std::string(L("out000.txt があるときは -r で再スタート地点を指定してください。"
                                    "前回の再スタート地点: ",
                                    "give the restart point with -r when out000.txt exists. "
                                    "previous restart point: ")) +
                      (last_rp.empty() ? std::string("?") : last_rp));
      }
  }
  if(appending)
    {
      int fd = open(LOG_FILE, O_WRONLY | O_APPEND);
      if(fd < 0)
        usage_error(std::string(L("出力ファイルを開けません: ", "cannot open the output file: ")) + LOG_FILE + ": " +
                    strerror(errno));
      log.fp = fdopen(fd, "a");
    }
  else
#endif
  {
    int fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if(fd < 0)
      {
        if(errno == EEXIST)
          usage_error(std::string(L("出力ファイルが既にあります: ", "the output file already exists: ")) + LOG_FILE);
        usage_error(std::string(L("出力ファイルを作れません: ", "cannot create the output file: ")) + LOG_FILE + ": " +
                    strerror(errno));
      }
    log.fp = fdopen(fd, "w");
  }
  // [ClaudeCode加筆] 2026/12/19 シグナルを受けるスレッドを始める
  {
    std::lock_guard<std::mutex> lk(g_ctl.m);
    g_ctl.log = &log;
  }
  std::thread(signal_thread, sigs).detach();
  auto fail = [&](const Message &msg) {
    {
      std::lock_guard<std::mutex> lk(g_ctl.m); // [ClaudeCode加筆] 2026/12/19 以後シグナルでログを書かない
      g_ctl.finished = true;
    }
    fprintf(stderr, "%s: %s\n", g_prog, msg.local().c_str());
    log.log("ERROR: %s", msg.en.c_str());
    if(appending && !search_started)
      {
        // [ClaudeCode加筆] 2026/12/19 search2_re: 探索を始める前のエラーなら何も変わっていないので、
        // 前回の再スタート地点と中断の記録を書き直し、もう一度再スタートできるようにする
        log.log("restart point: %s (unchanged: nothing was searched in this run)", prev_rp.c_str());
        log.log("exit status : interrupted the program");
        exit(1);
      }
    log.log("exit status : error");
    exit(1);
  };
  auto t0 = std::chrono::steady_clock::now();
  auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };

  {
    log.log("%s version %s", PROG_NAME, SEARCH2_VERSION);
    log.log("command line: %s", cmdline.c_str());
    log.log("start time: %s", now_string().c_str());
    log.log("threads=%llu, %s", T, setting_md.c_str());
    // [ClaudeCode加筆] 2026/12/19 -l, -z と x/u < 2 の扱い
    log.log("%s", setting_cost.c_str());
    log.log("%s", setting_zero.c_str());
    log.log("terms with x/u < 2 are discarded");
    log.log("input: %s", input_file ? input_file : "(stdin)");
  }

  // ---- 素数表 -----------------------------------------------------------
  PrimeTable pt;
  {
    Message err;
    bool ok = prime_file ? pt.load_csv(prime_file, (uint32_t)max_prime, err)
                         : pt.build_builtin((uint32_t)max_prime, err);
    if(!ok)
      fail(err);
    log.log("prime table: %s, %zu primes of the form 4n+1, largest=%u", pt.source.c_str(), pt.size(),
            pt.v.empty() ? 0u : pt.v.back().p);
    if(pt.v.empty())
      fail(Message().add("max_prime 以下に 4n+1 型素数がありません", "no prime of the form 4n+1 is <= max_prime"));
  }
  {
    std::lock_guard<std::mutex> lk(g_ctl.m); // [ClaudeCode加筆] 2026/12/19
    g_ctl.pt = &pt;
  }

  // [ClaudeCode加筆] 2026/12/19 再スタート地点 (-r) を素数の番号に直す
  std::vector<uint32_t> restart_idx;
  for(unsigned long long q : restart_primes)
    {
      int64_t k = pt.index_of(q);
      if(k < 0)
        fail(Message()
               .add("-r (再スタート地点) の素数が素数表にありません: ", "a prime of -r (restart point) is not in the prime table: ")
               .add(std::to_string(q)));
      restart_idx.push_back((uint32_t)k);
    }
  if(!restart_idx.empty())
    {
      const std::string r = prefix_string(pt, restart_idx.data(), (int)restart_idx.size());
      log.log("restart from: %s", r.c_str());
      if(appending && r != prev_rp)
        {
          log.log("WARNING: the restart point differs from the previous one (%s)", prev_rp.c_str());
          fprintf(stderr, "%s: %s%s\n", g_prog,
                  L("警告: 再スタート地点が前回の記録と違います。前回: ",
                    "warning: the restart point differs from the previous one: "),
                  prev_rp.c_str());
        }
    }
  // 何も処理しないうちに中断したときの再スタート地点 (-r の値。無ければ最初の素数 = 全体)
  auto start_point = [&]() {
    if(!restart_idx.empty())
      return prefix_string(pt, restart_idx.data(), (int)restart_idx.size());
    const uint32_t first = 0;
    return prefix_string(pt, &first, 1);
  };
  // [ClaudeCode加筆] 2026/12/19 中断して終了する (子スレッドが無い、または全て終わった後に呼ぶ)
  auto interrupted_exit = [&](const std::string &rp) {
    {
      std::lock_guard<std::mutex> lk(g_ctl.m);
      g_ctl.finished = true;
    }
    log.log("restart point: %s", rp.c_str());
    log.log("end time: %s, elapsed=%.1f s", now_string().c_str(), elapsed());
    log.log("exit status : interrupted the program");
    fclose(log.fp);
    fprintf(stderr, "%s: %s%s\n", g_prog, L("中断しました。再スタート地点: ", "interrupted. restart point: "),
            rp.c_str());
    exit(EXIT_INTERRUPTED);
  };
  if(g_ctl.stop)
    interrupted_exit(start_point());

  // ---- 素因数分解表 ---------------------------------------------------------
  TermTable tt;
  InputStats ist;
  {
    Message err;
    bool ok = read_terms(in, input_file ? input_file : "(stdin)", pt, (int)depth, cost_limit, tt, ist, log, err,
                         &g_ctl.stop);
    if(g_ctl.stop) // [ClaudeCode加筆] 2026/12/19 読み込み中に中断の指示を受けた
      interrupted_exit(start_point());
    if(!ok)
      fail(err);
    if(in != stdin)
      fclose(in);
    log.log("input: lines=%llu, blank_or_comment=%llu", (unsigned long long)ist.lines, (unsigned long long)ist.blank);
    log.log("input: skipped: x/u<2=%llu, cost>=limit=%llu, prime_factor_above_max_prime=%llu, "
            "prime_not_in_table=%llu, more_than_depth_primes=%llu, gcd(x,u)>1=%llu",
            (unsigned long long)ist.skip_small, (unsigned long long)ist.skip_cost, (unsigned long long)ist.skip_big, (unsigned long long)ist.skip_missing,
            (unsigned long long)ist.skip_many, (unsigned long long)ist.skip_not_coprime);
    log.log("input: terms=%zu (duplicates removed=%llu), elapsed=%.1f s", tt.n, (unsigned long long)ist.duplicates,
            elapsed());
  }

  // ---- 探索 -------------------------------------------------------------
  const int S = (int)depth;
  // JOB の長さ: 子スレッドが最後の1〜2個の素数を選ぶ
  // JOB の長さ: 通常は depth-2 個 (子スレッドが最後の2個の素数を選ぶ)。
  // ただし小さい素数で始まる組み合わせは関係式が多く重いので、最後の素数の番号が
  // SPLIT_INDEX より小さいときは depth-1 個にして細かく分ける。
  const int emit_max = std::max(1, S - 1);
  const int emit_min = std::max(1, S - 2);
  log.log("search: job prefix length=%d-%d, start time: %s", emit_min, emit_max, now_string().c_str());

  SearchShared sh;
  sh.init(tt, pt, S);
  sh.cost_limit = cost_limit; // [ClaudeCode加筆] 2026/12/19
  sh.show_zero = show_zero;   // [ClaudeCode加筆] 2026/12/19

  std::vector<FILE *> outs((size_t)T);
  for(unsigned i = 0; i < T; i++)
    {
      char name[32];
      snprintf(name, sizeof name, "out%03u.dat", i + 1);
#ifdef ENABLE_RESTART
      outs[i] = fopen(name, "a"); // [ClaudeCode加筆] 2026/12/19 search2_re は追記
#else
      outs[i] = fopen(name, "w");
#endif
      if(!outs[i])
        fail(Message()
               .add("出力ファイルを作れません: ", "cannot create the output file: ")
               .add(std::string(name) + ": " + strerror(errno)));
      setvbuf(outs[i], nullptr, _IOFBF, 1 << 16);
    }

  std::vector<std::unique_ptr<SearchStats>> stats;
  for(unsigned i = 0; i < T; i++)
    stats.push_back(std::make_unique<SearchStats>());

  JobQueue queue((size_t)T * 4);
  search_started = true; // [ClaudeCode加筆] 2026/12/19
  {
    std::lock_guard<std::mutex> lk(g_ctl.m); // [ClaudeCode加筆] 2026/12/19
    g_ctl.queue = &queue;
    if(g_ctl.stop) // 探索の準備中に中断の指示を受けた
      queue.abort();
  }
  std::vector<std::thread> workers;
  for(unsigned i = 0; i < T; i++)
    workers.emplace_back([&, i] {
      Searcher s(sh, *stats[i], outs[i], log);
      JobPtr r;
      while(queue.pop(r))
        {
          for(size_t j = 0; j < r->size(); j++)
            {
              // [ClaudeCode加筆] 2026/12/19 中断後は通し番号が M (max_started) より大きい JOB を始めない
              const int64_t seq = (int64_t)(r->seq0 + j);
              {
                std::lock_guard<std::mutex> lk(g_ctl.m);
                if(g_ctl.stop && seq > g_ctl.max_started)
                  break;
                if(seq > g_ctl.max_started)
                  g_ctl.max_started = seq;
              }
              s.run_prefix(&r->pre[r->pos[j]], r->len[j]);
              {
                std::lock_guard<std::mutex> lk(g_ctl.m);
                r->done++;
                retire_records();
              }
            }
          fflush(outs[i]);
        }
    });

  // 親スレッド: JOB を作る
  SearchStats gen_stats;
  uint64_t jobs = 0;
  std::string cur_prefix;
  auto last_log = std::chrono::steady_clock::now();
  auto progress = [&](const char *phase) {
    Totals t = sum_stats(stats);
    log.log("progress: elapsed=%.0f s, phase=%s, last_job=%s, jobs_created=%llu, jobs_done=%llu, "
            "combinations=%llu, formulas=%llu",
            elapsed(), phase, cur_prefix.empty() ? "-" : cur_prefix.c_str(), (unsigned long long)jobs,
            (unsigned long long)t.prefixes, (unsigned long long)t.leaves, (unsigned long long)t.formulas);
  };
  auto tick = [&] {
    auto now = std::chrono::steady_clock::now();
    if(now - last_log >= std::chrono::seconds(PROGRESS_INTERVAL))
      {
        last_log = now;
        progress(g_ctl.stop ? "stopping" : "generating");
      }
  };
  // [ClaudeCode加筆] 2026/12/19 中断で JOB の生成をやめたとき、次に作るはずだった JOB
  struct GenStop
  {
  };
  bool gen_stopped = false;
  std::vector<uint32_t> next_job;
  JobPtr b = std::make_shared<JobRecord>();
  // JobRecord を g_ctl.recs に登録してからキューに入れる (中断されていれば入らない)
  auto push_record = [&](JobPtr r) {
    {
      std::lock_guard<std::mutex> lk(g_ctl.m);
      g_ctl.recs.push_back(r);
    }
    queue.push(std::move(r), tick);
  };
  {
    Searcher gen(sh, gen_stats, nullptr, log);
    Searcher::EmitFunc emit = [&](const uint32_t *p, int len) {
      if(g_ctl.stop.load())
        {
          next_job.assign(p, p + len);
          throw GenStop();
        }
      b->add(p, len);
      jobs++;
      size_t bs = std::min<size_t>(BATCH_SIZE, 1 + jobs / 4096);
      if(b->size() >= bs)
        {
          cur_prefix = prefix_string(pt, p, len);
          push_record(b);
          b = std::make_shared<JobRecord>();
          b->seq0 = jobs;
          tick();
        }
    };
    try
      {
        if(!g_ctl.stop)
          gen.generate(emit_min, emit_max, SPLIT_INDEX, emit, restart_idx);
        else
          gen_stopped = true; // 1個も JOB を作らずに中断 (再スタート地点は開始地点のまま)
        if(!gen_stopped && b->size() > 0)
          {
            cur_prefix = job_string(*b, b->size() - 1);
            push_record(b);
          }
      }
    catch(GenStop &)
      {
        gen_stopped = true;
      }
    queue.close();
  }
  if(gen_stopped)
    log.log("job creation stopped: jobs=%llu, elapsed=%.0f s", (unsigned long long)jobs, elapsed());
  else
    log.log("all jobs created: jobs=%llu, elapsed=%.0f s", (unsigned long long)jobs, elapsed());

  // 子スレッドの終了を待つ
  {
    std::mutex m;
    std::condition_variable cv;
    bool done = false;
    std::thread waiter([&] {
      for(auto &w : workers)
        w.join();
      std::lock_guard<std::mutex> lk(m);
      done = true;
      cv.notify_all();
    });
    std::unique_lock<std::mutex> lk(m);
    while(!done)
      {
        cv.wait_for(lk, std::chrono::seconds(1));
        if(!done)
          {
            lk.unlock();
            auto now = std::chrono::steady_clock::now();
            if(now - last_log >= std::chrono::seconds(PROGRESS_INTERVAL))
              {
                last_log = now;
                progress(g_ctl.stop ? "stopping" : "finishing");
              }
            lk.lock();
          }
      }
    lk.unlock();
    waiter.join();
  }

  // [ClaudeCode加筆] 2026/12/19 中断したかどうかと再スタート地点 (JOB M+1, M = 開始済みの最大の通し番号)
  std::string restart_point;
  {
    std::lock_guard<std::mutex> lk(g_ctl.m);
    g_ctl.finished = true;
    if(g_ctl.stop)
      {
        const uint64_t next = (uint64_t)(g_ctl.max_started + 1);
        if(next < jobs)
          {
            for(auto &r : g_ctl.recs)
              if(next >= r->seq0 && next < r->seq0 + r->size())
                {
                  restart_point = job_string(*r, next - r->seq0);
                  break;
                }
            if(restart_point.empty() && next >= b->seq0 && next < b->seq0 + b->size())
              restart_point = job_string(*b, next - b->seq0);
            if(restart_point.empty())
              restart_point = "unknown (internal error)"; // 起こらない
          }
        else if(gen_stopped)
          restart_point = next_job.empty() ? start_point() : prefix_string(pt, next_job.data(), (int)next_job.size());
        // それ以外は全ての JOB が完了している (正常終了とする)
      }
  }

  bool write_error = false;
  for(unsigned i = 0; i < T; i++)
    {
      if(fclose(outs[i]) != 0)
        write_error = true;
      const SearchStats &s = *stats[i];
      log.log("thread %03u: jobs=%llu, combinations=%llu, formulas=%llu, zero_relations=%llu, warnings=%llu", i + 1,
              (unsigned long long)s.prefixes.load(), (unsigned long long)s.leaves.load(),
              (unsigned long long)s.formulas.load(), (unsigned long long)s.zero.load(),
              (unsigned long long)s.warnings.load());
    }
  Totals t = sum_stats(stats);
  log.log("total: jobs=%llu, states=%llu, combinations=%llu, relations=%llu, formulas=%llu, zero_relations=%llu, "
          "warnings=%llu",
          (unsigned long long)t.prefixes, (unsigned long long)(t.states + gen_stats.states.load()),
          (unsigned long long)t.leaves, (unsigned long long)t.circuits, (unsigned long long)t.formulas,
          (unsigned long long)t.zero, (unsigned long long)t.warnings);
  if(write_error)
    fail(Message().add("出力ファイルの書き込みに失敗しました", "failed to write an output file"));
  if(!restart_point.empty()) // [ClaudeCode加筆] 2026/12/19
    interrupted_exit(restart_point);
  if(g_ctl.stop)
    log.log("a stop was requested, but all jobs had been completed");
  log.log("end time: %s, elapsed=%.1f s", now_string().c_str(), elapsed());
  log.log("exit status : normal end");
  fclose(log.fp);
  return 0;
}
