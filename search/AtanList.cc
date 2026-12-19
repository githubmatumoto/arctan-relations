/*
  License: GNU General Public License v2.0 or later
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  last updated : 2026年12月19日 (JST)
*/

#include "AtanList.h"
#include <getopt.h> // [ClaudeCode加筆] 2026/12/04 getopt_long 用
#include <sys/stat.h> // [ClaudeCode加筆] 2026/12/04 入力と同じファイルかの判定 (stat/fstat) 用
/*

  ##define ARRAY_PARIMECOUNT
  #配列を使って全ての素数が２個回以上登場するか確認する。
  # -> 廃止

  BITMAPを使って、全ての素数が２個回以上登場するか確認する。
  B1 と B2 にALL1 を入れておいて、登場したのをどんどん
  引いていく。 ただし引くときに繰り下がりが起きないように
  事前に調整する。

  B1 と B2 が全てゼロになったら2回以上登場
  した事になる。

      BitmapType CB = G_term_bitmap_list[i].bitmap;
      BitmapType t1  = B1 & CB; // 101 & 110 = 100 // 繰り下がりが起きないようにする。
      BitmapType NB1 = B1 - t1; // 101 - 100 = 001 // 実際に引き算する。
      BitmapType t2  = CB - t1; // 110 - 100 = 010 // 繰り下がりが起きないようにした残りを求める
      BitmapType t3  = B2 & t2; // 111 & 010 = 010 // 繰り下がりが起きないようにする。
      BitmapType NB2 = B2 - t3; // 111 - 010 = 101 // 実際に引き算する。

  #define LOOP_UNROLL
  # 再帰をループに展開する。
  # -> 廃止

  #ifdef UINT_BUNKAI_PRIME
  [ClaudeCode加筆] 2026/12/5に廃止した。復元する場合は、subversion rev.2349にもどす。
  PrimeIdxListのオリジナル実装はvector(int)だが uint64_t を使う。
  　　psizeをBASEとして

     plist[0] + plist[1]*BASE + plist[2]*BASE^2

  と生成する。注意点としてplistは必ず昇順であること。素数5を0にマップしているので、
  降順だと
     37*13*5 と 37*13 との区別ができない。

  最大の組み合わせを m とした時 BASE^m <= 2^64 である必要あり。

  #define ATAN_TERM_MEMORY_COMPLEX
  AtanTermの書き換えは基本起きないと想定し、AtanTermでメモリけちり作戦をする。
  classの object をcopyした後、書き換える場合は、この定義は外してください。

  sign[0] に要素数 n を入れる (prime に終端は無い)。[ClaudeCode加筆] 2026/12/08
*/

using namespace std;

/* テーブル関連 説明はheader参照*/
AtanTermList g_atan_terms;
PrimesTermMap g_primes_term_map;

/* 閾値関連 */
//出力の切り捨て値
double g_cost_limit = 10e100;

//入力の切り捨て値
double g_term_cost_limit = 10e100;

// atan係数を求める関数の実装の変更
#ifdef ENABLE_MULTITHREAD
int g_solver_select=1; // [ClaudeCode加筆] 2026/12/08 AtanList_mt では -s2 は無効なので -s1 をデフォルトにする
#else
int g_solver_select=2;
#endif

//atan(u/x)の最大のu。超える場合は捨てる。(2025/6/12仕様変更)
// 0の場合は検査しない。
uint64_t g_max_u=0;

// atan(u/x)の 「g_min_x_over_u > (x/u)」は捨てる。
int g_min_x_over_u = DEFAULT_MIN_X_OVER_U;

// 最小の素数を変更した場合のoffset;
int g_plist_offset = 0;
int g_plist_size = 0; // [ClaudeCode加筆] 2026/12/03 g_plist の使用範囲の終わり (psize)

// 何回呼び出されたか。
MT_TLS uint64_t g_atan_solve_call_count=0; // [ClaudeCode加筆] 2026/12/07 AtanList_mt ではスレッドごと



#if defined(ATAN_TERM_MEMORY_COMPLEX) && !defined(ENABLE_MULTITHREAD) // [ClaudeCode加筆] 2026/12/08 AtanList_mt では prime と sign が無い
/* 説明はclass定義参照*/
int32_t *AtanTerm::prime_buffer=NULL;
unsigned AtanTerm::pb_len=0;
int8_t *AtanTerm::sign_buffer=NULL;
unsigned AtanTerm::sb_len=0;
#endif


PrimesTermTrie *g_primes_term_trie=NULL;
// [ClaudeCode加筆] -t0 の高速化用 (説明は AtanList.h)
SubsetTrie *g_subset_trie=NULL;
int g_search_mode = 0;


//add 2025/6/5, pari/gpのオフロード
// pari/gpを呼び出さずに、coutに吐き出す。
bool g_pari_gp_offload = false;
// [ClaudeCode加筆] 2026/12/06 --exclude235: 素因数分解表の行頭が "2:", "3:", "5:" の行を読み飛ばす
bool g_exclude235 = false;

#ifdef ENABLE_MULTITHREAD
// [ClaudeCode加筆] 2026/12/07 --threads (説明は AtanList.h)
int g_mt_threads = 1;
#endif

// [ClaudeCode加筆] 2026/12/19 出力ファイル名 (説明は AtanList.h)。-o を廃止し、カレントディレクトリの
// out000.txt (ログ) と out001.dat, out002.dat, ... (結果) に固定した。
string out_file_name(int id)
{
  return id == 0 ? string(LOG_FILE_NAME) : format("out{:03}.dat", id);
}
std::ofstream g_log; // [ClaudeCode加筆] 2026/12/19 out000.txt
bool g_output_append = false; // [ClaudeCode加筆] 2026/12/19 -r で再開する: 結果のファイルに追記する
// [ClaudeCode加筆] 2026/12/19 結果を標準出力から out001.dat に書いている (AtanList と AtanList_mt の --threads 1。
// AtanList の --stdout のときは false)。true のときは out001.dat にもヘッダと #EOF 行などを書く。
static bool g_result_file_on_stdout = false;

#ifdef ENABLE_RESTART
// [ClaudeCode加筆] 2026/12/06 --restart (説明は AtanList.h)
vector<int> g_restart_list;
bool g_restart_active = false;

// [ClaudeCode加筆] 2026/12/06 --restart の素数の並び (例: "41,6037,17497,65521,") を素数表の番号に変換して
// g_restart_list に入れる。progress 行をそのままコピーできるよう、空の要素 (末尾の "," など) は無視する。
// 素数は -m, -n で決まる範囲 (g_plist[plist_offset .. psize-1]) にあり、昇順でなければならない。
static void restart_parse(const char *arg, int plist_offset, int psize, int start_depth, int end_depth)
{
  const string s(arg);
  vector<int> list;
  size_t pos = 0;
  while(pos <= s.size())
    {
      size_t e = s.find(',', pos);
      if(e == string::npos)
	e = s.size();
      const string t = s.substr(pos, e - pos);
      pos = e + 1;
      if(t.empty())
	continue;
      char *end;
      errno = 0;
      unsigned long long p = strtoull(t.c_str(), &end, 10);
      if(*end != '\0' || errno != 0 || t[0] == '-' || t[0] == '+')
	ERROR_EXIT(format("ERROR: -r (--restart): bad number: {}\n", t));
      const uint32_t *first = g_plist + plist_offset, *last = g_plist + psize;
      const uint32_t *itr = lower_bound(first, last, p);
      if(p > UINT32_MAX || itr == last || *itr != p)
	ERROR_EXIT(format("ERROR: -r (--restart): {} is not a prime in the search range (-m, -n, -p).\n", t));
      int idx = itr - g_plist;
      if(!list.empty() && idx <= list.back())
	ERROR_EXIT("ERROR: -r (--restart): the primes must be in ascending order.\n");
      list.push_back(idx);
    }
  // -t0, -t10 は素数の個数ごとに探索するので -c 以上。-t1/-t2/-t3 は途中の深さからも再開できる。
  int min_len = (g_search_mode == 0 || g_search_mode == 10) ? start_depth : 1;
  int max_len = end_depth; // [ClaudeCode加筆] 2026/12/07
#ifdef ENABLE_MULTITHREAD
  // [ClaudeCode加筆] 2026/12/07 AtanList_mt_re (--threads 2 以上): progress 行の primes= は
  // JOB の先頭部分なので、素数の個数は r-3 または r-2 (r = -c = -d)
  if(g_mt_threads >= 2)
    {
      min_len = end_depth - 3;
      max_len = end_depth - 2;
    }
#endif
  if((int)list.size() < min_len || (int)list.size() > max_len)
    ERROR_EXIT(format("ERROR: -r (--restart): the number of primes must be from {} to {}.\n", min_len, max_len));
  g_restart_list = list;
  g_restart_active = true;
}
#endif
// [ClaudeCode加筆] 結果のファイルのコメント行の先頭。-g のときは gp のコメント "\\\\" にする (2026/11/30)
// 2026/12/19 out000.txt のコメントは常に "#" (g_comment_prefix は使わない)
const char *g_comment_prefix = "#";


/*  関数定義 */

// [ClaudeCode加筆] 2026/12/01 kill -USR2 PID でprogress行を1回表示する (標準では表示しない)
volatile sig_atomic_t g_flag_progress_signal = 0;
void progress_signal_handler(int)
{
  g_flag_progress_signal = 1;
}

// [ClaudeCode加筆] 2026/12/06 kill PID (SIGTERM) を main_loop* の実行中に受けたら、
// kill -USR2 と同じく progress 行を表示してから終了する。ハンドラでは2つのフラグを立てるだけで、
// 終了は progress 行を表示した後の exit_if_sigterm() で行う。
// [ClaudeCode加筆] 2026/12/19 Ctrl-C (SIGINT) も同じ。main_loop* の前は early_interrupt_handler() で、
// out000.txt に何も書かずにすぐ終了する。
static volatile sig_atomic_t g_flag_sigterm = 0;
static void sigterm_handler(int)
{
  g_flag_sigterm = 1;
  g_flag_progress_signal = 1;
}

// [ClaudeCode加筆] 2026/12/19 探索の開始前 (main_loop* の前) に kill PID / Ctrl-C を受けたとき。
// out000.txt には exit status 行を書かずに、すぐに終了する (out000.txt が残った場合は手で消す)。
static void early_interrupt_handler(int)
{
  _exit(EXIT_INTERRUPTED);
}

// [ClaudeCode加筆] 2026/12/06 progress 行を表示した後に呼ぶ。SIGTERM を受けていれば、出力をフラッシュして終了する。
// 大きな表のデストラクタで終了に時間がかからないよう、exit() ではなく _exit() を使う。
// 2026/12/19 "# terminated by SIGTERM" の次の行に "# exit status : interrupted the program" を書き、
// 終了コードは EXIT_INTERRUPTED にした (以前は 128 + SIGTERM)。結果のファイル (out001.dat) にも terminated 行を書く。
void exit_if_sigterm(void)
{
  if(!g_flag_sigterm)
    return;
  if(g_result_file_on_stdout)
    cout << format("{} terminated by SIGTERM\n", g_comment_prefix);
  cout.flush();
  fflush(stdout); // out001.dat は freopen なので stdio もフラッシュする
  g_log << "# terminated by SIGTERM\n";
  g_log << "# exit status : interrupted the program\n";
  g_log.flush();
  _exit(EXIT_INTERRUPTED);
}

#ifdef ENABLE_MULTITHREAD
// [ClaudeCode加筆] 2026/12/07 AtanList_mt: kill PID (SIGTERM) を受けたか (AtanListOut.cc から使う)
bool sigterm_received(void)
{
  return g_flag_sigterm != 0;
}
#endif

// [ClaudeCode加筆] 2026/12/01 usage を日本語で表示するか。
// LC_ALL, LC_MESSAGES, LANG の順で最初に空でないものが "ja" で始まれば日本語、それ以外は英語。
static bool usage_in_japanese(void)
{
  const char *names[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
  for (const char *name : names) {
    const char *v = getenv(name);
    if (v != NULL && v[0] != '\0')
      return strncmp(v, "ja", 2) == 0;
  }
  return false;
}

// [ClaudeCode加筆] 2026/12/04 usage の表示を main() から分けた。
// uout: 出力先 (-h: cout, 不正なオプション: cerr)。prog: argv[0]。
// psize: 素数表 g_plist の大きさ (-m/-n の最大値の表示に使う)。
static void help(ostream &uout, const char *prog, int psize)
{
  // [ClaudeCode加筆] 2026/12/01 usage の英語版を追加。U(日本語, 英語) でロケールに応じて選ぶ
  const bool flag_ja = usage_in_japanese(); // [ClaudeCode加筆]
  auto U = [flag_ja](const char *ja, const char *en) { return flag_ja ? ja : en; }; // [ClaudeCode加筆]
#ifdef ENABLE_MULTITHREAD
  // [ClaudeCode加筆] 2026/12/08 help に表示するプログラム名 (prog からディレクトリを除いたもの。
  // 例: AtanList_mt, AtanList_mt_re)。名前を直書きせず、実行したプログラムの名前を表示する。
  const char *slash = strrchr(prog, '/');
  const char *pname = (slash != NULL) ? slash + 1 : prog;
#endif
  // [ClaudeCode加筆] 2026/12/02 追加された文言を英訳
  // [ClaudeCode加筆] 2026/12/02 1行の表示幅を80桁以下 (タブ8桁・全角2桁で計算。日本語は40文字以下、英語は80文字以下) に折り返し
  uout << U("円周率のarctan関係式(Machin-like formula)を探索するプログラム。\n",
	    "A program that searches for arctan formulas for pi (Machin-like formulas).\n");
  uout << U("素因数分解表をもとに、円周率のarctan関係式を探します。\n\n",
	    "It searches for arctan formulas for pi based on a factorization table.\n\n");
  uout << "usage " << prog << U(" [OPTIONS] < 素因数分解表\n",
				   " [OPTIONS] < factorization-table\n");
  // [ClaudeCode加筆] 2026/12/03 -i の使い方を追加
  uout << "      " << prog << U(" [OPTIONS] -i 素因数分解表\n",
				   " [OPTIONS] -i factorization-table\n");
  // [ClaudeCode加筆] 2026/12/04 --input-file の使い方を追加
  uout << "      " << prog << U(" [OPTIONS] --input-file 素因数分解表\n\n",
				   " [OPTIONS] --input-file factorization-table\n\n");
  uout << "Options:\n";
  // [ClaudeCode加筆] 2026/12/03 -i を追加
  // [ClaudeCode加筆] 2026/12/04 --input-file を追加
  uout << U("\t-i file, --input-file file\n"
	    "\t\t素因数分解表をファイル file から読み込む。\n"
	    "\t\t- を指定すると標準入力から読み込む。\n"
	    "\t\tデフォルト: 標準入力\n",
	    "\t-i file, --input-file file\n"
	    "\t\tRead the factorization table from file.\n"
	    "\t\t\"-\" means stdin.\n"
	    "\t\tDefault: stdin\n");
  // [ClaudeCode加筆] 2026/12/19 -o を廃止し、出力ファイルの説明に変えた
  uout << U("\t出力ファイル (カレントディレクトリに作る)\n"
	    "\t\tout000.txt: ログ。ヘッダ、progress 行、\n"
	    "\t\t  最後に exit status 行を書く。\n"
	    "\t\t  既にあればエラー (-r で再開するときを除く)。\n"
	    "\t\tout001.dat: 計算結果。既にあれば上書きする。\n",
	    "\tOutput files (made in the current directory)\n"
	    "\t\tout000.txt: log. Header, progress lines and, at the end,\n"
	    "\t\t  an exit status line. It is an error if it already exists\n"
	    "\t\t  (except when restarting with -r).\n"
	    "\t\tout001.dat: results. Overwritten if it exists.\n");
#ifndef ENABLE_MULTITHREAD
  // [ClaudeCode加筆] 2026/12/19 --stdout を追加 (AtanList, AtanList_re のみ)
  uout << U("\t--stdout\n"
	    "\t\t計算結果を out001.dat ではなく標準出力に\n"
	    "\t\t書く (結果の行だけ。コメント行は書かない)。\n",
	    "\t--stdout\n"
	    "\t\tWrite the results to stdout instead of out001.dat\n"
	    "\t\t(result lines only, no comment lines).\n");
#endif
  // [ClaudeCode加筆] 2026/12/04 -p, --prime-table を追加
  uout << U("\t-p file, --prime-table file\n"
	    "\t\t4n+1型の素数の表をファイル file から読む。\n"
	    "\t\t1行に「素数,a,b」を書く(CSV)。\n"
	    "\t\t素数=a^2+b^2, a>b。素数は昇順で\n"
	    "\t\t最大2^32-1。\n",
	    "\t-p file, --prime-table file\n"
	    "\t\tRead the table of primes of the form 4n+1 from file.\n"
	    "\t\tEach line is \"prime,a,b\" (CSV), where prime = a^2+b^2, a > b.\n"
	    "\t\tPrimes are in ascending order, up to 2^32-1.\n");
  uout << U("\t\tデフォルト:組み込みの表(最大の素数 ", "\t\tDefault: the built-in table (largest prime ")
       << g_plist[psize - 1] << ")\n";
  // [ClaudeCode加筆] 2026/12/06 --exclude235 を追加 (ロング形式のみ)
  uout << U("\t--exclude235\n"
	    "\t\t素因数分解表の行頭が 2:, 3:, 5: の行\n"
	    "\t\t(arctan(1/2), arctan(1/3), arctan(1/5))を\n"
	    "\t\t読み飛ばす。-z3 とは同時に指定できない。\n",
	    "\t--exclude235\n"
	    "\t\tSkip the lines of the factorization table starting with\n"
	    "\t\t2:, 3: or 5: (arctan(1/2), arctan(1/3), arctan(1/5)).\n"
	    "\t\tCannot be used with -z3.\n");
#ifdef ENABLE_RESTART
  // [ClaudeCode加筆] 2026/12/06 --restart を追加 (AtanList_re のみ)
  // [ClaudeCode加筆] 2026/12/19 -r を追加。out000.txt の検査と追記を説明
  uout << U("\t-r primes, --restart primes\n"
	    "\t\tprogress 行の primes= の素数の並びから\n"
	    "\t\t探索を再開する。例: -r 41,6037,\n"
	    "\t\tその組み合わせ自身から探索する。\n"
	    "\t\tout000.txt と結果のファイルに追記する。\n"
	    "\t\tout000.txt の最後の行が中断の記録でない\n"
	    "\t\tとき、またはオプションが前回と違うときは\n"
	    "\t\tエラー (--threads, --stdout, -i は\n"
	    "\t\t違ってもよい)。\n",
	    "\t-r primes, --restart primes\n"
	    "\t\tRestart the search from the primes after \"primes=\"\n"
	    "\t\tin a progress line. Example: -r 41,6037,\n"
	    "\t\tThe search starts with that combination itself.\n"
	    "\t\tout000.txt and the result files are appended to.\n"
	    "\t\tIt is an error if the last line of out000.txt is not the record\n"
	    "\t\tof an interrupted run, or if the options differ from the\n"
	    "\t\tprevious run (--threads, --stdout and -i may differ).\n");
#endif
#ifdef ENABLE_MULTITHREAD
  // [ClaudeCode加筆] 2026/12/07 --threads を追加 (AtanList_mt のみ)
  uout << U("\t--threads num\n"
	    "\t\t組み合わせの生成を num 個の子スレッドで行う。\n"
	    "\t\tデフォルト: 1 (子スレッドを使わない)\n",
	    "\t--threads num\n"
	    "\t\tMake the prime combinations with num child threads.\n"
	    "\t\tDefault: 1 (no child threads)\n");
  // [ClaudeCode加筆] 2026/12/08 プログラム名は pname (AtanList_mt または AtanList_mt_re)
  // [ClaudeCode加筆] 2026/12/19 -o を廃止。結果のファイル名 (outNNN.dat) の説明に変えた
  uout << "\t\t" << pname << U(" では -t は0か3。\n",
				 ": -t must be 0 or 3. -g is always on.\n");
  uout << U("\t\t-s のデフォルトは2から1に変更。\n" // [ClaudeCode加筆] 2026/12/08 (-s2 は使えない)
	    "\t\t-g は指定しなくても常に有効。\n"
	    "\t\t-c と -d は同じ値 (4以上) にすること。\n"
	    "\t\t-c を省略すると -d と同じ値になる。\n"
	    "\t\t子スレッド n の結果は outNNN.dat に書く。\n"
	    "\t\t(NNN は3桁の n。out001.dat, out002.dat, ...)\n"
	    "\t\t--threads 1 では結果は out001.dat。\n"
	    "\t\t子スレッドが前回より少ないと、\n"
	    "\t\t前回の outNNN.dat が残る。\n",
	    "\t\tThe default of -s is changed from 2 to 1.\n"
	    "\t\t-c and -d must be the same value (4 or more).\n"
	    "\t\tWithout -c, -c is the same value as -d.\n"
	    "\t\tThe results of child thread n go to outNNN.dat\n"
	    "\t\t(NNN: 3-digit n. out001.dat, out002.dat, ...).\n"
	    "\t\tWith --threads 1, the results go to out001.dat.\n"
	    "\t\tWith fewer child threads than the previous run, the old\n"
	    "\t\toutNNN.dat files are left as they are.\n");
#endif
  uout << U("\t-c num\t組み合わせる素数の個数の最小値。\n",
	    "\t-c num\tMinimum number of primes in a combination.\n");
  uout << U("\t\tデフォルト:1, 最大:", "\t\tDefault: 1, max: ") << MAX_DEPTH << "\n";

  uout << U("\t-d num\t組み合わせる素数の個数の最大値。\n",
	    "\t-d num\tMaximum number of primes in a combination.\n");
  uout << U("\t\tデフォルト:", "\t\tDefault: ") << DEFAULT_MAX_DEPTH << U(", 最大:", ", max: ") << MAX_DEPTH << "\n";

  uout << U("\t-m num\t最大の素数\n",
	    "\t-m num\tMaximum prime.\n");
  uout << U("\t\tデフォルト:", "\t\tDefault: ") << DEFAULT_MAX_PRIME_NUMBER << U(", 最大:", ", max: ") << g_plist[psize - 1] << "\n";
  // [ClaudeCode加筆] 2026/12/04 上の値は組み込みの表のもの。-p で素数表を指定した場合は変わる
  uout << U("\t\t素数表を-pで指定した場合は、素数表に依存する。\n",
	    "\t\tIf a prime table is given with -p, these depend on the table.\n");

  uout << U("\t-n num\t最小の素数\n",
	    "\t-n num\tMinimum prime.\n");
  uout << U("\t\tデフォルト:", "\t\tDefault: ") << g_plist[0] << U(", 最大:", ", max: ") << g_plist[psize - 1] << "\n";
  // [ClaudeCode加筆] 2026/12/04 上の値は組み込みの表のもの。-p で素数表を指定した場合は変わる
  uout << U("\t\t素数表を-pで指定した場合は、素数表に依存する。\n",
	    "\t\tIf a prime table is given with -p, these depend on the table.\n");

  uout << U("\t-l num\t公式の評価値の最大値。評価値は、テイラー級数で\n"
	    "\t\t1万桁計算するのに必要な項数の総和。\n",
	    "\t-l num\tCost limit of a formula: the total number of Taylor series\n"
	    "\t\tterms needed to compute 10,000 digits. Formulas exceeding it\n"
	    "\t\tare not output.\n");
  uout << U("\t\tデフォルトは制限無し。\n"
	    "\t\t設定するなら10000ぐらいがお薦め。\n",
	    "\t\tDefault: no limit. About 10000 is recommended if you set it.\n");

  uout << U("\t-L num\t1項だけの評価値の上限。評価値が num 以上の項は\n"
	    "\t\t入力の読み込み時に捨てる。\n",
	    "\t-L num\tCost limit of a single term. Terms whose cost is num or more\n"
	    "\t\tare discarded when reading the input.\n");
  uout << U("\t\tデフォルトは上記の-lと同じ値が設定される。\n",
	    "\t\tDefault: the same value as -l.\n");

  uout << U("\t-e num\tarctan(u/x) で分子 u が num より大きい項は\n"
	    "\t\t入力の読み込み時に捨てる(num は最大2^64-1)。\n"
	    "\t\t値に0を指定すると検査しない。\n",
	    "\t-e num\tTerms arctan(u/x) whose numerator u is greater than num\n"
	    "\t\tare discarded when reading the input (num up to 2^64-1).\n"
	    "\t\t0 disables the check.\n");
  uout << U("\t\tデフォルト: 検査しない。\n",
	    "\t\tDefault: no check.\n");
  uout << U("\t-f num\tarctan(u/x) で u が2以上の項は、x/u >= num のものだけ残す。\n",
	    "\t-f num\tFor terms arctan(u/x) with u >= 2, keep only those\n"
	    "\t\twith x/u >= num.\n");
  uout << U("\t\tデフォルト:", "\t\tDefault: ") << DEFAULT_MIN_X_OVER_U << "\n";

  uout << U("\t-s num\tarctan係数を求める関数の実装の変更。\n",
	    "\t-s num\tImplementation used to determine the arctan coefficients.\n");
  uout << U("\t\t0: Stormerのオリジナル。整数の逆数のみ可能\n",
	    "\t\t0: Stormer's original method. Reciprocals of integers only.\n");
#ifdef ENABLE_MULTITHREAD
  // [ClaudeCode加筆] 2026/12/08 AtanList_mt では -s2 は使えない (表示はする)。デフォルトは -s1
  uout << U("\t\t1: x+i uの素因数分解をpariに行わせる。(デフォルト)\n",
	    "\t\t1: Factorize x+iu with PARI. (default)\n");
  // [ClaudeCode加筆] 2026/12/08 プログラム名は pname (AtanList_mt または AtanList_mt_re)
  if(flag_ja)
    uout << "\t\t2: " << pname << "では利用できない。\n";
  else
    uout << "\t\t2: Not available in " << pname << ".\n";
#else
  uout << U("\t\t1: x+i uの素因数分解をpariに行わせる。\n",
	    "\t\t1: Factorize x+iu with PARI.\n");
  uout << U("\t\t2: x+i uの素因数分解を事前に行い、表を使う。(デフォルト)\n",
	    "\t\t2: Use a precomputed factorization table for x+iu. (default)\n");
#endif

  // [ClaudeCode加筆] 2026/12/04 40文字を超えるので、ほかのオプションと同じく次の行に書く
  uout << U("\t-w num\tarctan係数が整数の逆数以外の場合のコストの重み\n"
	    "\t\tデフォルト:1.5\n",
	    "\t-w num\tCost weight for terms that are not reciprocals of integers.\n"
	    "\t\t(default 1.5)\n");


  uout << U("\t-z num\tarctan公式の生成に失敗した組み合わせを表示するか。\n",
	    "\t-z num\tWhether to show combinations that failed to give\n"
	    "\t\tan arctan formula.\n");
  uout << U("\t\t0: 無効な解を含めすべて表示する。\n",
	    "\t\t0: Show everything, including invalid solutions:\n");
  uout << U("\t\t   Z(自明なゼロ解), V(複数基底ベクトルの解),\n"
	    "\t\t   z(0*arctan(x)を含む解)\n",
	    "\t\t   Z (trivial zero solution), V (multiple basis vectors),\n"
	    "\t\t   z (contains 0*arctan(x))\n");
  uout << U("\t\t1: ZとVを表示しない(デフォルト)\n",
	    "\t\t1: Do not show Z and V. (default)\n");
  uout << U("\t\t2: 有効な解だけ表示する。K*PI/4 = ... の K が0の解も含む\n"
	    "\t\t   (ZとVとzを表示しない)\n",
	    "\t\t2: Show valid solutions only, including those with K = 0\n"
	    "\t\t   in K*PI/4 = ... (no Z, V, z)\n");
  uout << U("\t\t3: K*PI/4 = ... の K が1以上の有効な解だけ表示する\n",
	    "\t\t3: Show only valid solutions with K >= 1 in K*PI/4 = ...\n");
  uout << U("\t-t num\t素数の組み合わせルールの変更\n",
	    "\t-t num\tHow prime combinations are processed.\n");
  uout << U("\t\t0: 素数の組み合わせを作ってから、\n"
	    "\t\t   その素数を持つtermを集める(デフォルト)\n"
	    "\t\t   高速化のため、termのtrieと枝刈りを使う。\n",
	    "\t\t0: Make a prime combination, then collect the terms having\n"
	    "\t\t   those primes. (default)\n"
	    "\t\t   Uses a trie of the terms and pruning for speed.\n");
#ifdef ENABLE_MULTITHREAD
  // [ClaudeCode加筆] 2026/12/08 AtanList_mt では -t は0か3だけなので、使えない 1, 2, 10, 12, 13 と -T (-t13 用) は表示しない
  uout << U("\t\t3: termのデータ構造にtrieを使う(その2)\n"
	    "\t\t   0と同じ枝刈りを使う。\n",
	    "\t\t3: Use a trie for the term data structure (version 2).\n"
	    "\t\t   Uses the same pruning as 0.\n");
#else
  uout << U("\t\t1: 素数の組み合わせを作りながら同時に\n"
	    "\t\t   その素数を持つtermを集める。(上記と表示順が異なる)\n",
	    "\t\t1: Collect the terms while making prime combinations.\n"
	    "\t\t   (output order differs from 0)\n");
  uout << U("\t\t2: termのデータ構造にtrieを使う\n",
	    "\t\t2: Use a trie for the term data structure.\n");
  uout << U("\t\t3: termのデータ構造にtrieを使う(その2)\n",
	    "\t\t3: Use a trie for the term data structure (version 2).\n");
  // [ClaudeCode加筆] 2026/12/07 -t2, -t3 を高速化し、元の実装を -t12, -t13 として残した
  uout << U("\t\t   2と3は -t0 と同じ枝刈りを使う。\n"
	    "\t\t   (2026/12/07 高速化。元の処理は12と13)\n",
	    "\t\t   2 and 3 use the same pruning as 0.\n"
	    "\t\t   (sped up on 2026/12/07; the original ones are 12 and 13)\n");
  // [ClaudeCode加筆] 2026/12/03 -t10 を追加
  uout << U("\t\t10: 0と同じ。ただしtermのtrieと枝刈りを使わない。\n"
	    "\t\t    高速化(2026/11/27)の前の0と同じ処理で、\n"
	    "\t\t    以前の出力との比較用。0より遅く、メモリも多く使う。\n",
	    "\t\t10: Same as 0, but without the trie of the terms and pruning.\n"
	    "\t\t    The same processing as 0 before the speedup (2026/11/27),\n"
	    "\t\t    for comparison with old outputs. Slower than 0 and uses\n"
	    "\t\t    more memory.\n");
  // [ClaudeCode加筆] 2026/12/07 -t12, -t13 を追加
  uout << U("\t\t12: 2と同じ。ただし枝刈りを使わない。\n"
	    "\t\t    高速化(2026/12/07)の前の2と同じ処理。\n"
	    "\t\t13: 3と同じ。ただし枝刈りを使わない。\n"
	    "\t\t    高速化(2026/12/07)の前の3と同じ処理。\n",
	    "\t\t12: Same as 2, but without pruning.\n"
	    "\t\t    The same processing as 2 before the speedup (2026/12/07).\n"
	    "\t\t13: Same as 3, but without pruning.\n"
	    "\t\t    The same processing as 3 before the speedup (2026/12/07).\n");
  // [ClaudeCode加筆] 2026/12/04 40文字を超えるので、ほかのオプションと同じく次の行に書く
  uout << U("\t-T num\t-t13 (元の-t3) が使う内部表の大きさ。\n"
	    "\t\tデフォルト:",
	    "\t-T num\tSize of the internal table used by -t13 (the original -t3).\n"
	    "\t\t(default: ") << DEFAULT_TRIE_NEXT_SIZE << U("\n", ")\n");
  // [ClaudeCode加筆] 2026/12/03 r2322 で変えた ERROR の文面に合わせる。
  // コマンドが出力するメッセージなので翻訳せず、1行にそのまま書く (英文なので80文字以内)。
  uout << U("\t\t   次のERRORが出たら増やす。\n"
	    "\t\t   \"ERROR: Please increase the value of the -T argument.\"\n",
	    "\t\tIncrease it if the following error is shown:\n"
	    "\t\t   \"ERROR: Please increase the value of the -T argument.\"\n");
#endif
  uout << U("\t-g\tPARI/GPを呼び出さずに、PARI/GPのコードを\n"
	    "\t\t結果のファイルに出力する。(-zと-wは無効)\n",
	    "\t-g\tWrite PARI/GP code to the result files instead of calling\n"
	    "\t\tPARI/GP. (-z and -w are ignored)\n"); // [ClaudeCode加筆] 2026/12/19 標準出力から結果のファイルに変更
  // [ClaudeCode加筆] -g の説明を追加 (2026/11/30)
  uout << U("\t\t-sで出力する関数が変わる。\n",
	    "\t\tThe function written depends on -s:\n");
  uout << "\t\t-s0: atan_solver0(), -s1: atan_solver1(), -s2: atan_solver2()\n"; // [ClaudeCode加筆] 日英共通
  uout << U("\t\t-zと-wの代わりに atan_solve_legacy.gp の\n"
	    "\t\tflag_zero と flag_non_inv_integer_weight_log が使われる。\n",
	    "\t\tflag_zero and flag_non_inv_integer_weight_log in atan_solve_legacy.gp\n"
	    "\t\tare used instead of -z and -w.\n");
  uout << U("\t\t実行例:\n", "\t\tExample:\n");
  uout << "\t\t(echo 'default(realbitprecision,64);read(\"atan_solve_legacy.gp\");';\n"; // [ClaudeCode加筆] 日英共通
  uout << "\t\t cat out001.dat) | gp -q -f\n"; // [ClaudeCode加筆] 2026/12/19 結果のファイルを gp に渡す (日英共通)
#ifndef ENABLE_MULTITHREAD
  // [ClaudeCode加筆] 2026/12/19 --stdout なら、これまでどおりパイプで gp に渡せる
  uout << U("\t\t--stdout を付けるとパイプで gp に渡せる:\n",
	    "\t\tWith --stdout, the results can be piped to gp:\n");
  uout << "\t\t(echo 'default(realbitprecision,64);read(\"atan_solve_legacy.gp\");';\n"; // [ClaudeCode加筆] 日英共通
  uout << U("\t\t ./AtanList -g --stdout ... < 素因数分解表)\n"
	    "\t\t | gp -q -f\n",
	    "\t\t ./AtanList -g --stdout ... < factorization-table) | gp -q -f\n");
#endif
  uout << U("\t\t結果のファイルのコメント行の先頭は # ではなく\n"
	    "\t\tgp のコメント \\\\ になる (out000.txt は # のまま)。\n",
	    "\t\tIn the result files, comment lines start with \\\\ (gp comment),\n"
	    "\t\tnot # (out000.txt keeps #).\n"); // [ClaudeCode加筆] 2026/12/19 out000.txt は常に #
  uout << U("\t\trealbitprecision を64にしないと、-gなしの結果と\n"
	    "\t\t符号が異なる行が出ることがある。\n",
	    "\t\tWithout realbitprecision 64, some lines may differ in sign\n"
	    "\t\tfrom the results without -g.\n");
  uout << U("\t-h\tこの usage を表示する。\n",
	    "\t-h\tShow this usage.\n"); // [ClaudeCode加筆]
  uout << U("\t-v, --version\tバージョンを表示する。\n",
	    "\t-v, --version\tShow the version.\n"); // [ClaudeCode加筆] 2026/12/09

  // [ClaudeCode加筆] 2026/12/02 追加された文言を英訳
  uout << U("\nシグナルハンドラ:\n",
	    "\nSignal handlers:\n");
  uout << U("円周率のarctan関係式の探索には長時間かかります。\n", // [ClaudeCode加筆] 2026/12/02 「は」の重複を修正
	    "Searching for arctan formulas for pi takes a long time.\n");
  uout << U("シグナルを送ることにより検索の進行状況を表示させることができます。\n",
	    "By sending a signal, you can show the progress of the search.\n");
  uout << U("注意: コマンドkillは使い方を誤るとプログラムを終了させてしまいます。\n"
	    "ご注意ください。\n",
	    "Note: if the kill command is used incorrectly, it terminates the program.\n"
	    "Be careful.\n");

  // [ClaudeCode加筆] 2026/12/19 progress 行は out000.txt に書く
  uout << U("\t% kill -USR2 PID # 進行状況を out000.txt に書く。\n",
	    "\t% kill -USR2 PID # Write the search progress to out000.txt.\n");
  // [ClaudeCode加筆] 2026/12/06 kill PID (SIGTERM) で進行状況を表示して終了
  // [ClaudeCode加筆] 2026/12/19 Ctrl-C も同じ。終了コードと out000.txt の最後の行を説明
  uout << U("\t% kill PID # out000.txt に進行状況を書いて終了します。\n"
	    "\t  Ctrl-C も同じです。終了コードは3です。\n"
	    "\t  (探索の開始前は、すぐに終了します。)\n",
	    "\t% kill PID # Write the search progress to out000.txt, then exit.\n"
	    "\t  Ctrl-C does the same. The exit code is 3.\n"
	    "\t  (Before the search starts, it exits immediately.)\n");
  uout << U("\nout000.txt の最後の行:\n",
	    "\nThe last line of out000.txt:\n");
  uout << U("\t# exit status : normal end\n"
	    "\t\t正常に終了した。\n"
	    "\t# exit status : interrupted the program\n"
	    "\t\t探索中に kill PID / Ctrl-C で中断した。\n"
	    "\t\t再開版 (_re) の -r で再開できる。\n"
	    "\tエラーで終わったとき、または探索の開始前に\n"
	    "\t中断したときは exit status 行が無い。\n"
	    "\tout000.txt を削除してから実行し直すこと。\n",
	    "\t# exit status : normal end\n"
	    "\t\tThe program ended normally.\n"
	    "\t# exit status : interrupted the program\n"
	    "\t\tThe search was interrupted by kill PID / Ctrl-C.\n"
	    "\t\tIt can be restarted with -r of the restart version (_re).\n"
	    "\tAfter an error, or an interruption before the search starts,\n"
	    "\tthere is no exit status line. Delete out000.txt and run again.\n");
}

// [ClaudeCode加筆] 2026/12/19 name が st と同じファイルか
static bool same_file(const struct stat &st, const string &name)
{
  struct stat st2;
  return stat(name.c_str(), &st2) == 0 && st.st_dev == st2.st_dev && st.st_ino == st2.st_ino;
}

// [ClaudeCode加筆] 2026/12/19 再開時に前回と比べるオプションの行 (out000.txt のヘッダに書く) の先頭
#define RESTART_CHECK_HEAD "# options (restart check): "

#ifdef ENABLE_RESTART
/* [ClaudeCode加筆] 2026/12/19 -r で再開するとき、既にある out000.txt を調べる。
  最後の行 (空行を除く) が "# exit status : interrupted the program" でなければエラー。
  最後の RESTART_CHECK_HEAD の行 (前回の実行のオプション) が check_line と違えばエラー。
*/
static void check_restart_log(const string &check_line)
{
  ifstream f(LOG_FILE_NAME);
  if(!f)
    ERROR_EXIT(format("ERROR: cannot read {}: {}\n", LOG_FILE_NAME, strerror(errno)));
  string line, last, last_check;
  while(getline(f, line))
    {
      if(!line.empty() && line.back() == '\r')
	line.pop_back();
      if(line.empty())
	continue;
      last = line;
      if(line.starts_with(RESTART_CHECK_HEAD))
	last_check = line;
    }
  if(last != "# exit status : interrupted the program")
    ERROR_EXIT(format("ERROR: the last line of {} is not \"# exit status : interrupted the program\".\n"
		      "  It is not a record of an interrupted search, so it cannot be restarted.\n", LOG_FILE_NAME));
  if(last_check.empty())
    ERROR_EXIT(format("ERROR: {} has no line \"{}...\" to compare the options with.\n", LOG_FILE_NAME, RESTART_CHECK_HEAD));
  if(last_check != check_line)
    ERROR_EXIT(format("ERROR: the options differ from the previous run.\n  previous: {}\n  now:      {}\n",
		      last_check, check_line));
}
#endif

/* [ClaudeCode加筆] 2026/12/19 出力ファイルを開く (説明は AtanList.h)。
  restart: -r で再開する (out000.txt と結果のファイルに追記する)。
  nres: 結果のファイルの数 (0: --stdout, 1: 標準出力を out001.dat に付け替える, 2 以上: 子スレッドが開く)。
  再開でないときに out000.txt があればエラー。結果のファイルは上書きする。
  入力や素数表と同じファイルに書くと読む前に中身が消えるので、エラーにする (-o を廃止する前と同じ検査)。
*/
static void open_output_files(const string &check_line, bool restart, int nres, const char *prime_table_file)
{
  struct stat st_in, st_pt;
  const bool in_reg = fstat(fileno(stdin), &st_in) == 0 && S_ISREG(st_in.st_mode);
  const bool pt_ok = prime_table_file != NULL && stat(prime_table_file, &st_pt) == 0;
  for(int i = 0; i <= nres; i++)
    {
      const string name = out_file_name(i);
      if(in_reg && same_file(st_in, name))
	ERROR_EXIT(format("ERROR: output file is the same as input file: {}\n", name));
      if(pt_ok && same_file(st_pt, name))
	ERROR_EXIT(format("ERROR: output file is the same as prime table file: {}\n", name));
    }

  struct stat st_log;
  const bool log_exists = stat(LOG_FILE_NAME, &st_log) == 0;
  if(log_exists && !restart)
    ERROR_EXIT(format("ERROR: {} already exists.\n"
		      "  Delete it, or restart the search with -r of the restart version (_re).\n", LOG_FILE_NAME));
#ifdef ENABLE_RESTART
  if(log_exists)
    check_restart_log(check_line);
#else
  (void)check_line;
#endif
  g_log.open(LOG_FILE_NAME, restart ? (ios::out | ios::app) : (ios::out | ios::trunc));
  if(!g_log)
    ERROR_EXIT(format("ERROR: cannot open output file: {}: {}\n", LOG_FILE_NAME, strerror(errno)));
  g_output_append = restart;
  if(nres == 1)
    {
      const string name = out_file_name(1);
      if(freopen(name.c_str(), restart ? "a" : "w", stdout) == NULL)
	ERROR_EXIT(format("ERROR: cannot open output file: {}: {}\n", name, strerror(errno)));
      g_result_file_on_stdout = true;
    }
}

// main
int main(int argc, char **argv)
{
  ios::sync_with_stdio();
  // [ClaudeCode加筆] 2026/12/08 エラーメッセージに表示するプログラム名 (argv[0] からディレクトリを除いたもの。
  // 例: AtanList_mt, AtanList_mt_re)。help() の pname と同じ。
  // 2026/12/09 -v (--version) でも使うので、ENABLE_MULTITHREAD 以外でも定義する。
  const char *pname_slash = strrchr(argv[0], '/');
  const char *pname = (pname_slash != NULL) ? pname_slash + 1 : argv[0];

  // [ClaudeCode加筆] 2026/12/01 シグナルハンドラの登録 (SIGUSR2) をここにまとめた。
  // 入力の読込中に受けてもプロセスが終了しないよう、main()の先頭で登録する。
  // 読込中のread()がシグナルで中断(EINTR)されて入力が途切れないよう、SA_RESTART を指定する。
  // https://en-junior.com/sigaction-signal/

  // [ClaudeCode加筆] 2026/12/01 kill -USR2 PID でprogress行を1回表示する
  struct sigaction sa_sigprogress;
  sigemptyset(&sa_sigprogress.sa_mask);
  sa_sigprogress.sa_handler = progress_signal_handler;
  sa_sigprogress.sa_flags = SA_RESTART;
  if(sigaction(SIGUSR2, &sa_sigprogress, NULL) < 0)
    ERROR_INTERNAL_EXIT("ERROR(internal): Cannot work sigaction\n");

  // [ClaudeCode加筆] 2026/12/19 探索の開始前に kill PID / Ctrl-C を受けたら、終了コード EXIT_INTERRUPTED ですぐに終了する。
  // (探索中は sigterm_handler() に替える)
  struct sigaction sa_early;
  sigemptyset(&sa_early.sa_mask);
  sa_early.sa_handler = early_interrupt_handler;
  sa_early.sa_flags = SA_RESTART;
  if(sigaction(SIGTERM, &sa_early, NULL) < 0 || sigaction(SIGINT, &sa_early, NULL) < 0)
    ERROR_INTERNAL_EXIT("ERROR(internal): Cannot work sigaction\n");

  // [ClaudeCode加筆] 2026/12/04 素数表は -p (--prime-table) のファイルから読めるようにした。
  // help の表示のために先に組み込みの表 (64k) を設定しておき、-p があれば引数の解析の後で読み替える。
  use_builtin_prime_table();
  int psize = g_plist_total;
  // [ClaudeCode加筆] 2026/12/04 素数は最大 2^32-1 なので int64_t にした。
  // -m, -n の値は、素数表を読んだ後で表の範囲に収める (以前は引数の解析中に収めていた)。
  int64_t max_prime = DEFAULT_MAX_PRIME_NUMBER;
  int start_depth=1, end_depth = DEFAULT_MAX_DEPTH;
  int64_t min_prime = 0;
  bool flag_min = false; // [ClaudeCode加筆] 2026/12/04 -n を指定したか (無ければ素数表の最小の素数)
#ifdef ENABLE_MULTITHREAD
  bool flag_c = false; // [ClaudeCode加筆] 2026/12/07 -c を指定したか (AtanList_mt: 無ければ -d と同じ値)
#endif
  const char *prime_table_file = NULL; // [ClaudeCode加筆] 2026/12/04 -p で指定した素数表 (NULL なら組み込みの表)
  const char *input_file = NULL; // [ClaudeCode加筆] 2026/12/03 -i で指定した素因数分解表 (NULL なら標準入力)
  bool flag_stdout = false; // [ClaudeCode加筆] 2026/12/19 --stdout (AtanList のみ。結果を標準出力に書く)
#ifdef ENABLE_RESTART
  const char *restart_arg = NULL; // [ClaudeCode加筆] 2026/12/06 --restart の素数の並び (NULL なら指定なし)
#endif

  g_flag_zero = 1;
  g_non_inv_integer_weight = NON_INV_INTEGER_WEIGHT;

  {
    int c;
    extern char *optarg;
    // [ClaudeCode加筆] -h (ヘルプ) を追加 (2026/12/01)
    // [ClaudeCode加筆] -i (入力ファイル) を追加 (2026/12/03)
    // [ClaudeCode加筆] 2026/12/04 getopt を getopt_long に変更。長いオプションは --input-file (= -i), --output-file (= -o), --prime-table (= -p)。
    // 長いオプションは短いオプションと同じ文字を返すので、下の switch はそのまま使う。
    // [ClaudeCode加筆] 2026/12/06 ロング形式だけのオプションの値。文字と重ならないよう 256 から始める。
    // [ClaudeCode加筆] 2026/12/19 --restart は -r と同じ文字を返すようにしたので OPT_RESTART は廃止。OPT_STDOUT (--stdout) を追加
    enum { OPT_EXCLUDE235 = 256, OPT_THREADS, OPT_STDOUT }; // [ClaudeCode加筆] 2026/12/07 OPT_THREADS (--threads) を追加
    static const struct option long_options[] = { // [ClaudeCode加筆]
      {"input-file", required_argument, NULL, 'i'},
      {"prime-table", required_argument, NULL, 'p'}, // [ClaudeCode加筆] 2026/12/04 -p と同じ
      {"exclude235", no_argument, NULL, OPT_EXCLUDE235}, // [ClaudeCode加筆] 2026/12/06 短い形式は無い
      {"version", no_argument, NULL, 'v'}, // [ClaudeCode加筆] 2026/12/09 -v と同じ
      {"stdout", no_argument, NULL, OPT_STDOUT}, // [ClaudeCode加筆] 2026/12/19 AtanList_mt ではエラーにする
#ifdef ENABLE_RESTART
      {"restart", required_argument, NULL, 'r'}, // [ClaudeCode加筆] 2026/12/06 AtanList_re のみ。2026/12/19 -r と同じ
#endif
#ifdef ENABLE_MULTITHREAD
      {"threads", required_argument, NULL, OPT_THREADS}, // [ClaudeCode加筆] 2026/12/07 AtanList_mt のみ
#endif
      {NULL, 0, NULL, 0}
    };
    // [ClaudeCode加筆] 2026/12/19 -o を廃止。-r (再開版のみ) を追加
#ifdef ENABLE_RESTART
    const char *optstring = "n:m:c:d:e:f:l:L:s:z:w:t:T:ghvi:p:r:";
#else
    const char *optstring = "n:m:c:d:e:f:l:L:s:z:w:t:T:ghvi:p:";
#endif
    while ((c = getopt_long (argc, argv, optstring, long_options, NULL)) != -1)
      {
        switch (c)
          {
	  case 't':
	    g_search_mode = atoi (optarg);
	    if((g_search_mode > 3 && g_search_mode != 10 && g_search_mode != 12 && g_search_mode != 13) || g_search_mode < 0) // [ClaudeCode加筆] 2026/12/03 -t10 を追加 (0〜3 と 10 のみ)、2026/12/07 -t12, -t13 を追加
	      {
		ERROR_EXIT("ERROR: The -t argument is being used incorrectly.\n");
	      }
	    break;
	  case 'T':
	    g_trie_next_size = atoi (optarg);
	    if(g_trie_next_size < DEFAULT_TRIE_NEXT_SIZE)
	      g_trie_next_size = DEFAULT_TRIE_NEXT_SIZE;
	    break;
	  case 'w':
	    g_non_inv_integer_weight = atof(optarg);
	    if(g_non_inv_integer_weight < 1.0)
	      g_non_inv_integer_weight = 1.0;
	    break;

          // [ClaudeCode加筆] 2026/12/04 素数は最大 2^32-1 なので atoi から strtoll に変更。
          // 表の範囲に収める処理は、素数表を読んだ後に移した。
          case 'm':
            max_prime = strtoll (optarg, NULL, 10);
            break;

          case 'n':
            min_prime = strtoll (optarg, NULL, 10);
            flag_min = true; // [ClaudeCode加筆]
            break;

	  // [ClaudeCode加筆] 2026/12/04 -p ファイル名, --prime-table ファイル名: 素数表をファイルから読む
	  case 'p':
	    prime_table_file = optarg;
	    break;

          case 'c':
            start_depth = atoi (optarg);
            if (start_depth < 1)
              start_depth = 1;
#ifdef ENABLE_MULTITHREAD
            flag_c = true; // [ClaudeCode加筆] 2026/12/07
#endif
            break;

          case 'l':
            g_cost_limit = atof (optarg);
            if (g_cost_limit < 100)
              g_cost_limit = 100;
            break;

          case 'L':
            g_term_cost_limit = atof (optarg);
            if (g_term_cost_limit < 100)
              g_term_cost_limit = 100;
            break;

          case 'd':
            end_depth = atoi (optarg);
            if (end_depth < 1)
              end_depth = 1;
            if (end_depth > MAX_DEPTH)
              end_depth = MAX_DEPTH;
            break;

	  case 's':
	    g_solver_select=atoi (optarg);
	    if(0 > g_solver_select || g_solver_select > 2)
	      ERROR_EXIT("ERROR: The -s argument is being used incorrectly.\n");
#ifdef ENABLE_MULTITHREAD
	    if(g_solver_select == 2) // [ClaudeCode加筆] 2026/12/08 AtanList_mt では AtanTerm に prime と sign が無い
	      {
		ERROR_EXIT(format("ERROR: {} does not support -s2.\n", pname)); // [ClaudeCode加筆] 2026/12/08 プログラム名は pname
	      }
#endif
	    break;

          case 'e':
	    g_max_u = strtoull(optarg, NULL, 10);
            break;

          case 'f':
            g_min_x_over_u = atoi (optarg);
            if (g_min_x_over_u < 1)
              g_min_x_over_u = 1;
            break;

	  case 'z':
	    g_flag_zero=atoi (optarg);
	    if(g_flag_zero < 0)
	      g_flag_zero = 1;
	    break;

	  case 'g':
	    g_pari_gp_offload = true;
	    break;

	  // [ClaudeCode加筆] 2026/12/03 -i ファイル名: 素因数分解表をファイルから読み込む
	  // [ClaudeCode加筆] 2026/12/04 --input-file ファイル名 も同じ
	  case 'i':
	    input_file = optarg;
	    break;

	  // [ClaudeCode加筆] 2026/12/19 --stdout: 結果を out001.dat ではなく標準出力に書く
	  case OPT_STDOUT:
	    flag_stdout = true;
	    break;

	  // [ClaudeCode加筆] 2026/12/06 --exclude235: 行頭が 2:, 3:, 5: の行を読み飛ばす
	  case OPT_EXCLUDE235:
	    g_exclude235 = true;
	    break;

#ifdef ENABLE_RESTART
	  // [ClaudeCode加筆] 2026/12/06 --restart 素数の並び: 素数表を読んだ後で restart_parse() で調べる
	  // 2026/12/19 -r も同じ
	  case 'r':
	    restart_arg = optarg;
	    break;
#endif

#ifdef ENABLE_MULTITHREAD
	  // [ClaudeCode加筆] 2026/12/07 --threads 数: 子スレッドの数 (1 なら子スレッドを使わない)
	  case OPT_THREADS:
	    {
	      char *end;
	      long v = strtol(optarg, &end, 10);
	      if(*optarg == '\0' || *end != '\0' || v < 1 || v > MT_MAX_THREADS)
		ERROR_EXIT(format("ERROR: --threads must be from 1 to {}.\n", MT_MAX_THREADS));
	      g_mt_threads = (int)v;
	    }
	    break;
#endif

	  // [ClaudeCode加筆] 2026/12/09 -v, --version: 「プログラム名 バージョン」を stdout に表示して正常終了
	  case 'v':
	    cout << format("{} {}\n", pname, ATAN_LIST_VERSION);
	    exit(EXIT_SUCCESS);

	  // [ClaudeCode加筆] -h は usage を stdout に表示して正常終了 (2026/12/01)
	  case 'h':
          default:
	    {
	    const bool flag_help = (c == 'h'); // [ClaudeCode加筆]
	    ostream &uout = flag_help ? cout : cerr; // [ClaudeCode加筆] usage の出力先 (-h: stdout, 不正なオプション: stderr)
	    if (!flag_help) // [ClaudeCode加筆]
	      cerr << "ERROR: bad option " << (char)c << "\n";
	    help(uout, argv[0], psize); // [ClaudeCode加筆] 2026/12/04 usage の表示を help() に分けた
            exit (flag_help ? EXIT_SUCCESS : EXIT_FAILURE); // [ClaudeCode加筆] -h は正常終了
	    }
            break;
          }
      }
  }

  // [ClaudeCode加筆] 2026/12/06 --exclude235 と -z3 は同時に指定できない。
  // -z4 以上も -z3 と同じ動きなのでエラーにする。オプションの順番によらないよう、解析の後で調べる。
  if(g_exclude235 && g_flag_zero >= 3)
    ERROR_EXIT("ERROR: --exclude235 cannot be used with -z3.\n");

#ifdef ENABLE_MULTITHREAD
  // [ClaudeCode加筆] 2026/12/07 AtanList_mt の制限。結果は子スレッドごとのファイルに -g の形式で書くので
  // -g は指定しなくても常に有効にする。2026/12/19 -o を廃止し、--stdout はエラーにする。組み合わせの生成を分けるのは -t0 の枝刈り版
  // (main_loop_fixdepth_prune) だけで、JOB は最後の2個 (または3個) の素数を除いた先頭部分ごとに作るので、
  // 深さは1つ (-c == -d) で4以上とする。-c を省略したときは -d と同じ値にする。
  g_pari_gp_offload = true;
  if(!flag_c)
    start_depth = end_depth;
  if(flag_stdout)
    ERROR_EXIT(format("ERROR: {} does not support --stdout.\n", pname)); // [ClaudeCode加筆] 2026/12/19
  if(g_search_mode != 0 && g_search_mode != 3) // [ClaudeCode加筆] 2026/12/07 -t3 も対応
    {
      ERROR_EXIT(format("ERROR: {} supports -t0 and -t3 only.\n", pname)); // [ClaudeCode加筆] 2026/12/08 プログラム名は pname
    }
  if(start_depth != end_depth || start_depth < 4)
    ERROR_EXIT(format("ERROR: {} requires -c N -d N with the same N (N >= 4).\n", pname)); // [ClaudeCode加筆] 2026/12/08 プログラム名は pname
#endif

  // [ClaudeCode加筆] 2026/12/04 -p があれば素数表をファイルから読む (無ければ組み込みの表のまま)
  if(prime_table_file != NULL)
    load_prime_table(prime_table_file);
  psize = g_plist_total;

  // [ClaudeCode加筆] 2026/12/04 -m, -n の値を素数表の範囲に収める (以前は引数の解析中に行っていた。結果は同じ)
  if(!flag_min)
    min_prime = g_plist[0];
  if (max_prime < g_plist[0])
    max_prime = g_plist[0];
  if (max_prime > g_plist[psize - 1])
    max_prime = g_plist[psize - 1];
  if (min_prime < g_plist[0])
    min_prime = g_plist[0];
  if (min_prime > g_plist[psize - 1])
    min_prime = g_plist[psize - 1];

  if(max_prime < min_prime)
    ERROR_EXIT(format("ERROR: max_prime < min_prime. (max_prime={}, min_prime={})\n", max_prime, min_prime));


  // [ClaudeCode加筆] 2026/12/03 -i ファイル名: 標準入力をそのファイルに付け替える。
  // read_term_table() は stdin から読むので変更不要。"-" は標準入力のまま。
  if(input_file != NULL && strcmp(input_file, "-") != 0)
    {
      if(freopen(input_file, "r", stdin) == NULL)
	ERROR_EXIT(format("ERROR: cannot open input file: {}: {}\n", input_file, strerror(errno)));
    }

  //通常g_cost_limit >= g_term_cost_limit;
  if(g_cost_limit < g_term_cost_limit)
    g_term_cost_limit = g_cost_limit;

  if(end_depth < start_depth)
    {
      start_depth = end_depth;
    }

  if (max_prime < g_plist[psize - 1])
    {
      int i;
      for (i = 0; i < psize; i++)
        {
          if (max_prime < g_plist[i])
            {
              psize = i;
              break;
            }
        }
    }


  // 最小の素数の実装は手抜き
  int plist_offset =-1;
  for(int i = 0; i < psize; i++)
    {
      if(min_prime <= g_plist[i])
	{
	  plist_offset = i;
	  break;
	}
    }

  if(plist_offset == -1)
    {
      // 指定された範囲に4n+1型素数がない。
      // 例: ./AtanList -n 6 -m 7
      ERROR_EXIT(format("ERROR: There are no prime numbers in the specified range. (max_prime={}, min_prime={})\n", max_prime, min_prime));
    }

  g_plist_offset = plist_offset;
  g_plist_size = psize; // [ClaudeCode加筆] 2026/12/03 素数の番号の二分探索の範囲
#ifdef ENABLE_RESTART
  if(restart_arg != NULL) // [ClaudeCode加筆] 2026/12/06 --restart
    restart_parse(restart_arg, plist_offset, psize, start_depth, end_depth);
#endif

  // インデックスが0だと誤動作するので、とりあえず1をいれておく。
  // enum_term_subsets* の再帰がおかしくなる。
  AtanTerm at; at.set_uint64(1,1);
  g_atan_terms.push_back(at);


  if(g_search_mode == 12 || g_search_mode == 13) // [ClaudeCode加筆] 2026/12/07 -t2, -t3 は g_subset_trie に変更、-t12, -t13 (元の -t2, -t3) を追加
    g_primes_term_trie = new PrimesTermTrie;
  if(g_pari_gp_offload) // [ClaudeCode加筆] -g の出力をそのままgpに読ませられるようにする
    g_comment_prefix = "\\\\";
  if(g_search_mode == 0 || g_search_mode == 2 || g_search_mode == 3) // [ClaudeCode加筆] (2026/12/03 -t10 では作らない)、2026/12/07 -t2, -t3 でも作る
    g_subset_trie = new SubsetTrie; // [ClaudeCode加筆] 2026/11/30 SubsetTrie に変更

  // [ClaudeCode加筆] 2026/12/19 再開時に前回と比べるオプション (結果に影響するもの)。--threads, --stdout, -i, -p は比べない
  // (-p の素数表は -m, -n で決まる範囲の素数 (max_prime, min_prime) を比べる)。-T は結果に影響しないので比べない。
  const string check_line = format(RESTART_CHECK_HEAD "max_prime={} min_prime={} min_depth={} max_depth={} "
				   "cost_limit={} term_cost_limit={} max_u={} min_x_over_u={} weight={} "
				   "solver={} search_mode={} flag_zero={} gp_offload={} exclude235={}",
				   g_plist[psize-1], g_plist[plist_offset], start_depth, end_depth,
				   g_cost_limit, g_term_cost_limit, g_max_u, g_min_x_over_u, g_non_inv_integer_weight,
				   g_solver_select, g_search_mode, g_flag_zero, (int)g_pari_gp_offload, (int)g_exclude235);
  // [ClaudeCode加筆] 2026/12/19 結果のファイルの数 (0: --stdout, 1: out001.dat, 2 以上: 子スレッドごと)
  int nres = flag_stdout ? 0 : 1;
#ifdef ENABLE_MULTITHREAD
  if(g_mt_threads >= 2)
    nres = g_mt_threads;
#endif
#ifdef ENABLE_RESTART
  open_output_files(check_line, restart_arg != NULL, nres, prime_table_file);
#else
  open_output_files(check_line, false, nres, prime_table_file);
#endif
  if(g_result_file_on_stdout) // [ClaudeCode加筆] 2026/12/19 out001.dat の先頭 (再開時は追記した位置) に書く
    cout << format("{} {} results (log file: {})\n", g_comment_prefix, pname, LOG_FILE_NAME);

  g_log << format("# program = {} {}\n", pname, ATAN_LIST_VERSION); // [ClaudeCode加筆] 2026/12/19
  g_log << format("# max prime = {}\n", g_plist[psize-1]);
  g_log << format("# min prime = {}\n", g_plist[plist_offset]);
  g_log << format("# min depth = {}\n", start_depth);
  g_log << format("# max depth = {}\n", end_depth);
  g_log << format("# log limit (inp) = {:g}\n", g_term_cost_limit); // [ClaudeCode加筆] 2026/12/04 double は ostream の既定 (有効数字6桁の %g) と同じ表示にするため {:g}
  g_log << format("# log limit (out) = {:g}\n", g_cost_limit); // [ClaudeCode加筆] 2026/12/04 double は ostream の既定 (有効数字6桁の %g) と同じ表示にするため {:g}
  g_log << format("# non inv weight = {:g}\n", g_non_inv_integer_weight); // [ClaudeCode加筆] 2026/12/04 double は ostream の既定 (有効数字6桁の %g) と同じ表示にするため {:g}
  g_log << format("# solver = {}\n", g_solver_select);
  g_log << format("# trie = {}\n", g_search_mode);
  g_log << format("# flag_zero(change 2014/11/24) = {}\n", g_flag_zero);
  g_log << check_line << "\n"; // [ClaudeCode加筆] 2026/12/19 -r で再開するときに比べる
  if(g_pari_gp_offload) // [ClaudeCode加筆] -g のときは -z と -w が無効であることなどを表示 (2026/11/30 -w を追記)
    {
      g_log << format("# pari/gp offload (-g) = 1\n");
      g_log << format("#   PARI/GP is not called. Lines 'atan_solver{}(...);' are PARI/GP code (-s{}).\n", g_solver_select, g_solver_select);
      g_log << format("#   -z (flag_zero) and -w (non inv weight) are ignored.\n");
      g_log << format("#   flag_zero and flag_non_inv_integer_weight_log in atan_solve_legacy.gp are used instead.\n");
      g_log << format("#   usage: (echo 'default(realbitprecision,64);read(\"atan_solve_legacy.gp\");';\n");
      g_log << format("#           cat out001.dat) | gp -q -f\n"); // [ClaudeCode加筆] 2026/12/19 結果のファイル名
    }
  // [ClaudeCode加筆] 2026/12/06 --exclude235 が有効なことを表示する (-g と同じく、指定したときだけ)
  if(g_exclude235)
    g_log << format("# exclude235 (--exclude235) = 1: skip lines starting with 2:, 3:, 5:\n");
#ifdef ENABLE_RESTART
  if(g_restart_active) // [ClaudeCode加筆] 2026/12/06 --restart の再開位置を表示する (指定したときだけ)
    {
      g_log << "# restart (-r, --restart) = ";
      for(size_t i = 0; i < g_restart_list.size(); i++)
	g_log << g_plist[g_restart_list[i]] << ",";
      g_log << "\n";
    }
#endif
#ifdef ENABLE_MULTITHREAD
  g_log << format("# threads (--threads) = {}\n", g_mt_threads); // [ClaudeCode加筆] 2026/12/07
#endif
  g_log << format("# Reading term list\n");
  g_log.flush();

  read_term_table(g_primes_term_map, g_primes_term_trie, end_depth, psize);
  if(g_subset_trie != NULL) // [ClaudeCode加筆] 読み込んだtermから -t0 用のtrieを作る (2026/11/30)
    g_subset_trie->build();

  pari_solver_init();

  g_atan_solve_call_count=0;

  // [ClaudeCode加筆] 2026/12/06 main_loop* の実行中に kill PID (SIGTERM) を受けたら、progress 行を表示して終了する。
  // 2026/12/19 Ctrl-C (SIGINT) も同じ。
  struct sigaction sa_sigterm;
  sigemptyset(&sa_sigterm.sa_mask);
  sa_sigterm.sa_handler = sigterm_handler;
  sa_sigterm.sa_flags = SA_RESTART;
  if(sigaction(SIGTERM, &sa_sigterm, NULL) < 0 || sigaction(SIGINT, &sa_sigterm, NULL) < 0)
    ERROR_INTERNAL_EXIT("ERROR(internal): Cannot work sigaction\n");

  // [ClaudeCode加筆] 2026/12/03 -t10: -t0 と同じ main_loop。g_subset_trie が無いので、
  // 枝刈りなしの main_loop_fixdepth と g_primes_term_map を引く solve_combination (高速化前の -t0 の処理) になる。
  if(g_search_mode == 0 || g_search_mode == 10)
      main_loop (psize - plist_offset, start_depth, end_depth);
  else if (g_search_mode == 1)
    main_loop_t1 (psize - plist_offset, start_depth, end_depth);
  else if (g_search_mode == 2) // [ClaudeCode加筆] 2026/12/07 -t2 の高速化版
    main_loop_t2 (psize - plist_offset, start_depth, end_depth);
  else if (g_search_mode == 12) // [ClaudeCode加筆] 2026/12/07 元の -t2
    main_loop_t12 (psize - plist_offset, start_depth, end_depth);
  else if(g_search_mode == 3) // [ClaudeCode加筆] 2026/12/07 -t3 の高速化版
    main_loop_t3 (psize - plist_offset, start_depth, end_depth);
  else if(g_search_mode == 13) // [ClaudeCode加筆] 2026/12/07 元の -t3
    /* [ClaudeCode加筆] 2026/12/03: H26.11.16 のメモ「psizeの値が変 (-n オプション)」は再調査で再現せず (AtanListOut.cc 参照) */
    main_loop_t13 (psize - plist_offset, start_depth, end_depth);
  else
    ERROR_INTERNAL_EXIT("ERROR(internal): bad g_search_mode. \n");

  // [ClaudeCode加筆] 2026/12/19 #EOF 行は out000.txt に書く (out001.dat にも書く)。最後の行は exit status 行
  if(g_result_file_on_stdout)
    cout << format("{}EOF atan_solve_call_count={}\n", g_comment_prefix, g_atan_solve_call_count);
  cout.flush();
  g_log << format("#EOF atan_solve_call_count={}\n", g_atan_solve_call_count);
  g_log << "# exit status : normal end\n";
  g_log.flush();

  return 0;
}
