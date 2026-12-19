/*
  License: GNU General Public License v2.0 or later
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  last updated : 2026年12月19日 (JST)
*/

#include "AtanList.h"
#ifdef ENABLE_MULTITHREAD
// [ClaudeCode加筆] 2026/12/07 AtanList_mt (--threads) 用
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <deque>
#include <set> // [ClaudeCode加筆] 2026/12/08 G_mt_pending (map から変更)
#include <fstream>
#include <pthread.h>
#endif

/* [ClaudeCode加筆] 2026/12/07 AtanList_mt (-DENABLE_MULTITHREAD) では、-t0 の探索で使う作業用の変数を
  スレッドごとに持つ (MT_TLS = thread_local)。AtanList では MT_TLS は空なので従来と同じ。
  RESULT_OUT: -g の結果の出力先。AtanList_mt の子スレッドでは子スレッドのファイル (G_mt_out)。
  PROGRESS_SIGNAL_HERE(): kill -USR2 の progress 行をここで表示するか。AtanList_mt で子スレッドを
  使うときは、JOB が終わった時点で表示する (main_loop_mt() 参照) ので、ここでは表示しない。
*/
#ifdef ENABLE_MULTITHREAD
static bool G_mt_on = false; // [ClaudeCode加筆] 子スレッドを使う (--threads 2 以上)
static thread_local bool G_mt_worker = false; // [ClaudeCode加筆] このスレッドは子スレッド
static thread_local ostream *G_mt_out = &cout; // [ClaudeCode加筆]
static atomic<bool> G_mt_stop(false); // [ClaudeCode加筆] kill PID を受けて探索をやめる
struct MtStop {}; // [ClaudeCode加筆] 探索をやめるときに投げる例外 (prune_rec() の再帰から抜ける)
static inline bool mt_stop_requested(void) // [ClaudeCode加筆]
{
  return G_mt_stop.load(memory_order_relaxed);
}
#define RESULT_OUT (*G_mt_out)
#define PROGRESS_SIGNAL_HERE() (!G_mt_on && g_flag_progress_signal)
#else
#define RESULT_OUT cout
#define PROGRESS_SIGNAL_HERE() (g_flag_progress_signal)
#endif

// see AtanList.ccの先頭のコメント
// 2026/12/4: マクロ内で「_」で始まる変数を使ってたので「cb_」に修正
#define CAL_BITMAP(BB, BB1, BB2) {\
    BitmapType cb_t1_, cb_t2_, cb_t3_,cb_CB_; \
    cb_CB_ = BB; \
  cb_t1_ = BB1 & cb_CB_;\
  BB1 = BB1 - cb_t1_;\
  cb_t2_ = cb_CB_ -  cb_t1_;\
  cb_t3_ = BB2 & cb_t2_;\
  BB2 = BB2 - cb_t3_;\
}

#ifndef ENABLE_MULTITHREAD // [ClaudeCode加筆] 2026/12/08 AtanList_mt では AtanTerm に prime と sign が無い (-s2 は無効)
static void
gen_sign_list(int8_t *sign_list, const uint32_t prime_list[], int pl_size,
	      const IndexType term_list[], int tl_size)
{
  for(int i = 0; i < tl_size; i++)
    {
      AtanTerm at = g_atan_terms.at(term_list[i]);

      /* 以下の二つのループを統合してはいけない。[ClaudeCode加筆] 2026/12/08 理由を修正:
	 2つ目のループは k == n で抜けるので、先に全ての要素を0にしておく必要がある */
      for(int j = 0; j < pl_size; j++)
	{
	  sign_list[i*pl_size+j] = 0;
	}
      const int n = at.get_size(); // [ClaudeCode加筆]
      for(int j = 0, k=0; j < pl_size && k < n; j++)
	{
	  if(g_plist[at.get_prime(k)]== prime_list[j])
	    {
	      sign_list[i*pl_size + j] = at.get_sign(k);
	      k++;
	    }
	}
    }
}
#endif // ENABLE_MULTITHREAD

/*
  -g オプション (2026/11/30 追加) [ClaudeCode加筆]

  PARI/GPを呼び出さずに、atan_solve_legacy.gp の関数呼び出しを1行ずつcoutに出力する。
  -s の値で呼び出す関数を変える。
    -s0: atan_solver0([X...], [P...]);
    -s1: atan_solver1([X...], [P...]);
    -s2: atan_solver2([X...], [P...], [S...]);
  X は atan(1/X) の X (分数可), P は素数の組み合わせ, S は符号の表
  (S[(j-1)*plen + i] が term j の素数 i の符号。C版のatan_solver2_str()と同じ並び)。
  flag_zero と flag_non_inv_integer_weight_log は atan_solve_legacy.gp 側の値が使われるので
  -z と -w は無効 (仕様, 2026/11/30)。
*/
static void
pari_gp_offload_print(const uint32_t prime_list[], int pl_size,
		      const IndexType term_list[], int tl_size)
{
  static MT_TLS string line; // [ClaudeCode加筆] 出力1行分 (使い回す)
  static MT_TLS char str_buf[LINE_BUFFER_SIZE+1]; // [ClaudeCode加筆]
  char num[32];

  line.clear();
  line += "atan_solver";
  line += (char)('0' + g_solver_select);
  line += "([";
  for(int i = 0; i < tl_size; i++)
    {
      const AtanTerm &at = g_atan_terms.at(term_list[i]);
      if(g_solver_select == 0 && !at.is_inverse_integer())
	ERROR_INTERNAL_EXIT("ERROR(internal): bad solver. \n");
      at.to_str(str_buf, LINE_BUFFER_SIZE);
      if(i > 0)
	line += ',';
      line += str_buf;
    }
  line += "], [";
  for(int j = 0; j < pl_size; j++)
    {
      snprintf(num, sizeof(num), j ? ",%u" : "%u", prime_list[j]);
      line += num;
    }
  line += ']';
#ifndef ENABLE_MULTITHREAD // [ClaudeCode加筆] 2026/12/08 AtanList_mt では -s2 は無効
  if(g_solver_select == 2)
    {
      int8_t sign_list[(tl_size+1)*pl_size];
      gen_sign_list(sign_list, prime_list, pl_size, term_list, tl_size);
      line += ", [";
      for(int k = 0; k < tl_size*pl_size; k++)
	{
	  snprintf(num, sizeof(num), k ? ",%d" : "%d", (int)sign_list[k]);
	  line += num;
	}
      line += ']';
    }
#endif
  line += ");\n";
  RESULT_OUT.write(line.data(), line.size());
}

/*
   返り値:
   自明な解(all ゼロ)が出たら0が返る
   自明でない解を持つ場合は出たら1が返る
   (呼び出し側では使っていない)
 */
static __attribute__((noinline))
int atan_solve_wrap(const uint32_t prime_list[], int pl_size,
		    const IndexType term_list[], int tl_size)
{
  g_atan_solve_call_count++;

  if(g_pari_gp_offload) { // [ClaudeCode加筆] -g: PARI/GPのコードを出力するだけ
    pari_gp_offload_print(prime_list, pl_size, term_list, tl_size);
    return 0;
  }

#ifndef ENABLE_MULTITHREAD // [ClaudeCode加筆] 2026/12/08 AtanList_mt では -s2 は無効
  if(g_solver_select == 2) {
    // 高速版(2026/11/27): 項ごとの atan/log 等をPARI側でキャッシュする。 [ClaudeCode加筆]
    // 文字列化とPARIへの登録は各項につき初回のみ。
    static char str_buf[LINE_BUFFER_SIZE+1]; // [ClaudeCode加筆]
    for(int i = 0; i < tl_size; i++)
      {
	if(!atan_term_is_registered(term_list[i]))
	  {
	    g_atan_terms[term_list[i]].to_str(str_buf, LINE_BUFFER_SIZE);
	    atan_term_register(term_list[i], str_buf);
	  }
      }
    int8_t sign_list[(tl_size+1)*pl_size];
    gen_sign_list(sign_list, prime_list, pl_size, term_list, tl_size);
    return atan_solver2_idx(prime_list, pl_size, term_list, sign_list, tl_size);
  }
#endif

  static bool init=false;
  static char* str_term_list[MAX_DEPTH];
  if(init==false){
    for(int i =0; i <MAX_DEPTH; i++)
      str_term_list[i] = new char[LINE_BUFFER_SIZE+1];
    init = true;
  }

  for(int i = 0; i < tl_size; i++)
    {
      AtanTerm at = g_atan_terms.at(term_list[i]);
      at.to_str(str_term_list[i], LINE_BUFFER_SIZE);
      if(g_solver_select == 0 && !at.is_inverse_integer())
	ERROR_INTERNAL_EXIT("ERROR(internal): bad solver. \n");
    }

  if(g_solver_select == 0) {
    return atan_solver0_str(prime_list, pl_size, str_term_list, tl_size);
  } else if(g_solver_select == 1){
    return atan_solver1_str(prime_list, pl_size, str_term_list, tl_size);
#ifndef ENABLE_MULTITHREAD // [ClaudeCode加筆] 2026/12/08 AtanList_mt では -s2 は無効
  } else if (g_solver_select == 2) {
    int8_t sign_list[(tl_size+1)*pl_size];
    gen_sign_list(sign_list, prime_list, pl_size, term_list, tl_size);
    return atan_solver2_str(prime_list, pl_size, str_term_list, sign_list, tl_size);
#endif
  } else
    {
      ERROR_INTERNAL_EXIT("ERROR(internal): bad solver. \n");
    }

  return 0;
}

#if MAX_DEPTH < 32
typedef uint32_t BitmapType;
#elif MAX_DEPTH < 64
typedef uint64_t BitmapType;
#else
#error "Too large MAX_DEPTH"
#endif

struct TermBitmap
{
  double cost;
  IndexType term;
  BitmapType bitmap;
  void set(IndexType a_term, BitmapType a_bit, double a_cost)
  {
    term= a_term;
    bitmap = a_bit;
    cost = a_cost;
  }
};

static MT_TLS TermBitmap G_term_bitmap_list[MAX_TERM_SIZE+1];
static MT_TLS double G_cost_sum;
static MT_TLS const uint32_t *G_solve_prime_list;
static MT_TLS int G_solve_prime_list_size;
static void  __attribute__((noinline))
enum_term_subsets(
	      const BitmapType a_B1, const BitmapType a_B2,
	      IndexType *curr_term_list, int last, int depth)
{
  const int pl_size = G_solve_prime_list_size;

  //あまり低いの捨てる
  if(G_cost_sum >= g_cost_limit)
    return;

  if((a_B1| a_B2) == 0)
    {
      /* 極端な例 : 3, 10381, +4a(5)-1a(237)+1a(28322), [5, 13, 41, 137]
	 depth = 3,
	 plist_size = 4;
      */

      atan_solve_wrap(G_solve_prime_list, pl_size,
		     curr_term_list, depth);
    }

  if(depth > pl_size)
    return;

  for(int i=last; G_term_bitmap_list[i].term !=0; i++)
    {
      curr_term_list[depth] = G_term_bitmap_list[i].term;

      BitmapType B1 = a_B1, B2 = a_B2, CB = G_term_bitmap_list[i].bitmap;
      CAL_BITMAP(CB, B1, B2);
      double save_cost = G_cost_sum;
      G_cost_sum += G_term_bitmap_list[i].cost;

      enum_term_subsets(B1, B2, curr_term_list, i+1, depth+1);

      G_cost_sum = save_cost;
      curr_term_list[depth] = 0;
    }
}

static int cmp_term_bitmap(const void *p1, const void *p2)
{
  const TermBitmap *A = (const TermBitmap*)p1;
  const TermBitmap *B = (const TermBitmap*)p2;

  if(A->term < B->term)
    return -1;
  if(A->term == B->term)
    return 0;
  else
    return 1;
}

static void solve_collected_terms (int prime_list_size, const int list[], int term_count);

/* [ClaudeCode加筆]
  2026/11/27 追加: solve_combination()の項の収集をtrieの深さ優先探索で行う。
  list[]の部分集合のうちtrieに存在する接頭辞のみを辿るので、
  2^r 個の部分集合を全てmapで検索するより速い。
  集めた項はsolve_collected_terms()でterm番号順にqsortされ、またCAL_BITMAPの結果は
  順序に依存しないため、結果は従来の実装と同じ。
*/
// [ClaudeCode加筆] 2026/11/30 SubsetTrie (ノード番号) に変更
static void
collect_terms_trie(SubsetTrie::NodeId n, const int list[], int r, int pos,
		     BitmapType b, int &term_count, BitmapType &B1, BitmapType &B2)
{
  const SubsetTrie &T = *g_subset_trie; // [ClaudeCode加筆]
  if(!T.has_child(n))
    return;
  for(int i = pos; i < r; i++)
    {
      SubsetTrie::NodeId c = T.find_child(n, list[i]); // [ClaudeCode加筆]
      if(c == SubsetTrie::NONE)
	continue;
      BitmapType nb = b | (((BitmapType)1) << i);
      int s = T.term_begin[c+1] - T.term_begin[c]; // [ClaudeCode加筆] ノードcのterm数
      if(s > 0)
	{
	  const IndexType *v = T.term_list.data() + T.term_begin[c]; // [ClaudeCode加筆]
	  if((term_count + s) >= MAX_TERM_SIZE)
	    ERROR_INTERNAL_EXIT("ERROR(internal): Overflow : term_count\n");
	  for(int k = 0; k < s; k++)
	    {
	      IndexType t = v[k];
	      double l = g_atan_terms[t].get_cost();

	      if(l > g_cost_limit)
		continue;

	      G_term_bitmap_list[term_count++].set(t, nb, l);
	      CAL_BITMAP(nb, B1, B2);
	    }
	}
      collect_terms_trie(c, list, r, i+1, nb, term_count, B1, B2);
    }
}

/* solve_combination()の progress 行用カウンタ。枝刈り(main_loop_fixdepth_prune)と共有するため [ClaudeCode加筆]
   2026/11/27 に関数内staticからファイルスコープに移動。 */
static MT_TLS uint64_t G_comb_total_counter = 0;
static MT_TLS uint64_t G_comb_bitmap_skip_counter = 0;

// 進捗(progress)行の出力 (solve_combination()から分離) [ClaudeCode加筆]
static void
print_combination_progress(int prime_list_size, const int list[])
{
  // 2026/11/27: 1行をバッファで組み立ててから出力(内容は従来と同じ) [ClaudeCode加筆]
  char buf[64 + 16 * (MAX_DEPTH + 1)];
  int pos = snprintf(buf, sizeof(buf), "# progress, primes=");
  for(int i = 0; i < prime_list_size; i++)
    pos += snprintf(buf + pos, sizeof(buf) - pos, "%u,", g_plist[list[i]]);
  pos += snprintf(buf + pos, sizeof(buf) - pos,
		  " total=%" PRIu64 ", bitmap_skip=%" PRIu64 ", pass=%" PRIu64 "\n", // [ClaudeCode加筆] 2026/12/08 primes= の最後のコンマが2個並ばないよう ", total" から変更
		  G_comb_total_counter, G_comb_bitmap_skip_counter,
		  G_comb_total_counter - G_comb_bitmap_skip_counter);
  g_log.write(buf, pos); // [ClaudeCode加筆] 2026/12/19 progress 行は out000.txt に書く
  g_log.flush(); // 従来の endl 相当 [ClaudeCode加筆]
}

static void
solve_combination (int prime_list_size, const int list[])
{
  int term_count = 0;
  BitmapType NUM1 = 1;
  BitmapType ALL1 = (NUM1 << prime_list_size); ALL1--;
  BitmapType B1 = ALL1;
  BitmapType B2 = ALL1;

  // [ClaudeCode加筆] trieがあれば2^r回のmap検索の代わりにtrieを辿る
  if(g_subset_trie != NULL)
    collect_terms_trie(0 /* 根 [ClaudeCode加筆] */, list, prime_list_size, 0, 0, term_count, B1, B2);
  else
  for(BitmapType b = 1; b <= ALL1; b++)
    {
      PrimeIdxList prime_list_small;
      for(int i=0; i < prime_list_size;i++)
	{
	  if(b & (NUM1 << i))
	    {
	      prime_list_small.push_back(list[i]);
	    }
	}
      PrimesTermMap::iterator itr = g_primes_term_map.find(prime_list_small);
      if(itr != g_primes_term_map.end())
	{
	  int s = itr->second.size();
	  if((term_count + s) >= MAX_TERM_SIZE)
	    ERROR_INTERNAL_EXIT("ERROR(internal): Overflow : term_count\n");
	  for(int i=0; i < s; i++)
	    {
	      IndexType t = itr->second[i];
	      double l = g_atan_terms.at(t).get_cost();

	      if(l > g_cost_limit)
		continue;

	      G_term_bitmap_list[term_count++].set(t, b, l);
	      CAL_BITMAP(b, B1, B2);
	    }
	}
    }

  int flag_ret = 0;

  G_comb_total_counter++; // [ClaudeCode加筆] ファイルスコープのカウンタに変更

  if((B1 | B2) != 0)
    {
      G_comb_bitmap_skip_counter++;
      flag_ret = 1;
    }

#ifdef ENABLE_MULTITHREAD
  // [ClaudeCode加筆] 2026/12/07 AtanList_mt: kill PID を受けたら、子スレッドは実行中の JOB をやめる
  if(mt_stop_requested())
    throw MtStop();
#endif

  // [ClaudeCode加筆] 2026/12/01 progress行は kill -USR2 PID を受けたときだけ表示する
  if(PROGRESS_SIGNAL_HERE())
    {
      g_flag_progress_signal = 0;
      print_combination_progress(prime_list_size, list);
      exit_if_sigterm(); // [ClaudeCode加筆] 2026/12/06 kill PID のときは表示後に終了
    }

  if(flag_ret)
    return;

  solve_collected_terms(prime_list_size, list, term_count);
}


static void
solve_collected_terms (int prime_list_size, const int list[], int term_count)
{
  uint32_t conv_list[prime_list_size+1];

  for(int i = 0; i < prime_list_size; i++)
      {
	conv_list[i] = g_plist[list[i]];
      }
  conv_list[prime_list_size]=0;

  G_solve_prime_list = conv_list;
  G_solve_prime_list_size = prime_list_size;

  G_term_bitmap_list[term_count].term=0;

  qsort(G_term_bitmap_list, term_count, sizeof(TermBitmap), cmp_term_bitmap);

  G_cost_sum=0;

  BitmapType NUM1 = 1;
  BitmapType ALL1 = (NUM1 << prime_list_size); ALL1--;

  IndexType tmp2[prime_list_size+2];
  enum_term_subsets(ALL1, ALL1, tmp2, 0, 0);
}

/* 普通の組合せ生成

  nC1, nC2, nCr

  要素が1つのをまず生成し、次ぎに要素が2個のを生成する。

  nC1, nC2, nCr という感じ

0,
1,
2,
3,
0,1,
0,2,
0,3,
1,2,
1,3,
2,3,
0,1,2,
0,1,3,
0,2,3,
1,2,3,

*/

/* nCrの全ての組み合わせを生成している。アルゴリズムは gen_nCr.c 参照 */
static void
main_loop_fixdepth (int n, int r)
{
  if (n < r)
    return;

  int list[r + 1];
  int offset = g_plist_offset; // 最小の素数を5より大きくした場合
  int nn = n + offset;

  for (int i = 0; i < r; i++)
    list[i] = i + offset;
  list[r] = 0;
#ifdef ENABLE_RESTART
  // [ClaudeCode加筆] 2026/12/06 --restart: 再開位置の組み合わせから始める (main_loop() で深さは r にそろえてある)
  if(g_restart_active)
    {
      for (int i = 0; i < r; i++)
	list[i] = g_restart_list[i];
      g_restart_active = false;
    }
#endif

  while(1) {
    solve_combination(r, list);

    if(list[r-1] < (nn-1)) {
      list[r-1] ++;
      continue;
    }

    int depth = r-1;
    int flag = 0;
    do {
      for(; depth >=0; depth--) { //再帰を戻る
	list[depth]+=1;
	int last = list[depth];
	if(last < nn) {
	  flag = 1;
	  if((nn-last) >= (r-depth)) {//再帰をあがっても無駄な場合を判断。
	    flag = 0;
	    last++;
	    for(depth =depth+1; depth < r; depth++, last++) { // 再帰をあがる。
	      list[depth] = last;
	    }
	  }
	  break;
	}
      }
    } while(flag==1 && depth>=0);

    if(depth  < 0)
      return;
  }
}

/* [ClaudeCode加筆]
  2026/11/27 追加: main_loop_fixdepth() の枝刈り版

  組み合わせを辞書順に生成する点はmain_loop_fixdepth()と同じ。
  先頭d個の素数(prefix, 最後の素数をlastとする)を決めた時点で、
  prefixの各素数pについて
     「pを含み、他の素数が全て prefix内 か last より大きい」term
  が2個未満なら、その先のどの組み合わせもsolve_combination()のbitmap判定
  (全ての素数が2回以上登場)を通らないので、まとめて飛ばす。

  飛ばした組み合わせもsolve_combination()のカウンタ(total, bitmap_skip)に加算し、
  progress 行を表示する組み合わせは順位から復元(unrank)して表示する。
  よって出力(#progress行を含む)は従来と同一。
*/
static int G_pr_depth, G_pr_prime_end;             // r, 素数インデックスの上限 [ClaudeCode加筆]
static MT_TLS int *G_pr_list;                  // 作業中の組み合わせ [ClaudeCode加筆]
static MT_TLS vector<char> G_pr_in_prefix;     // 素数インデックス -> prefixに含まれるか [ClaudeCode加筆]

// 二項係数 C(n,k)。uint64_tに収まらない場合は UINT64_MAX で飽和させる。 [ClaudeCode加筆]
static uint64_t binom_u64(long n, long k)
{
  if(k < 0 || n < k)
    return 0;
  if(k > n - k)
    k = n - k;
  {
    // まず uint64_t で計算 (c*(n-k+i) は常に i で割り切れる)。溢れたら __int128 で計算し直す。 [ClaudeCode加筆]
    uint64_t c = 1;
    long i;
    for(i = 1; i <= k; i++)
      {
	uint64_t t;
	if(__builtin_mul_overflow(c, (uint64_t)(n - k + i), &t))
	  break;
	c = t / (uint64_t)i;
      }
    if(i > k)
      return c;
  }
  unsigned __int128 c = 1;
  for(long i = 1; i <= k; i++)
    {
      c = c * (unsigned __int128)(n - k + i) / i;
      if(c > (unsigned __int128)UINT64_MAX)
	return UINT64_MAX;
    }
  return (uint64_t)c;
}

// G_pr_list[0..d-1]を固定し、残りを last+1..nn-1 から選ぶ組み合わせ(辞書順)のq番目(0始まり) [ClaudeCode加筆]
// 各位置の値は二分探索で求める: 位置posの値が v 未満の組み合わせ数は
//   C(nn-lo, rem+1) - C(nn-v, rem+1)  (lo: その位置の最小値, rem: 残りの個数)
static void prune_unrank(uint64_t q, int d, int last)
{
  int lo = last + 1;
  for(int pos = d; pos < G_pr_depth; pos++)
    {
      int rem = G_pr_depth - pos - 1;
      uint64_t total = binom_u64(G_pr_prime_end - lo, rem + 1);
      // q < total - C(nn-v-1, rem+1) となる最小の v を求める [ClaudeCode加筆]
      int l = lo, h = G_pr_prime_end - 1 - rem;
      while(l < h)
	{
	  int m = l + (h - l) / 2;
	  uint64_t before = total - binom_u64(G_pr_prime_end - m - 1, rem + 1); // 値が m 以下の個数 [ClaudeCode加筆]
	  if(q < before)
	    h = m;
	  else
	    l = m + 1;
	}
      int v = l;
      q -= total - binom_u64(G_pr_prime_end - v, rem + 1); // 値が v 未満の個数を引く [ClaudeCode加筆]
      G_pr_list[pos] = v;
      lo = v + 1;
    }
}

/* [ClaudeCode加筆]
  G_pr_list[0..d-1]を固定し、G_pr_list[d]が a..b-1 である全ての組み合わせを、
  solve_combination()でbitmap_skipされたものとして数える。
  個数は C(nn-a, r-d) - C(nn-b, r-d)。これらは「a..nn-1 から r-d 個選ぶ組み合わせ」の
  辞書順で先頭から連続しているので、progress 行の組み合わせは prune_unrank(q, d, a-1) で復元できる。
*/
static void prune_skip_range(int d, int a, int b)
{
  if(a >= b)
    return;
  uint64_t k = binom_u64(G_pr_prime_end - a, G_pr_depth - d) - binom_u64(G_pr_prime_end - b, G_pr_depth - d);
  G_comb_bitmap_skip_counter += k;
  G_comb_total_counter += k;
  // [ClaudeCode加筆] 2026/12/01 kill -USR2 を受けていれば、飛ばした範囲の最後の組み合わせでprogress行を表示
  // (G_pr_list[d..]を書き換えるが、呼び出し側が G_pr_list[d] を設定し直す)
  if(PROGRESS_SIGNAL_HERE())
    {
      g_flag_progress_signal = 0;
      prune_unrank(k - 1, d, a - 1);
      print_combination_progress(G_pr_depth, G_pr_list);
      exit_if_sigterm(); // [ClaudeCode加筆] 2026/12/06 kill PID のときは表示後に終了
    }
}

/* [ClaudeCode加筆]
  最後の素数(G_pr_list[d], d=r-1)の選択。

  最後の素数iが通るには「(prefixの部分集合)∪{i}」からなるtermが2個以上必要。
  termの素数は昇順でtrieに入っているので、prefixの部分集合Sに対応するtrieの
  ノードの leaf_count(子とそのterm数)のうち i > (prefixの最後) のものを数えれば
  候補が得られる。候補以外のiはsolve_combination()で必ずbitmap_skipになるので
  まとめてカウンタに加算する。

  prefix = B ∪ {q} (qはprefixの最後の素数, B = G_pr_list[0..r-3]) と分けると、
    - 根(S=空)の分       : prefixに依存しない → G_root_cnt (事前計算)
    - S⊆B (S≠空) の分    : qに依存しない → G_base_cnt (Bが決まった時に1回計算)
    - S∪{q} (S⊆B) の分   : qごとに計算 (ノードの子は全て q より大きい)
  合計が2以上のiが候補。
*/
static MT_TLS vector<int> G_leaf_cnt;      // 素数インデックス -> 候補のterm数(作業用) [ClaudeCode加筆]
static MT_TLS vector<int> G_leaf_touched;  // G_leaf_cntを触ったインデックス [ClaudeCode加筆]

// 根(素数1個のterm {i})の分 (2026/11/27) [ClaudeCode加筆]
static vector<int> G_root_cnt;   // 素数インデックス -> term {i} の数 [ClaudeCode加筆]
static vector<int> G_root_self2; // G_root_cnt >= 2 の素数インデックス(昇順) [ClaudeCode加筆]

// S⊆B (S≠空) の分 [ClaudeCode加筆]
static MT_TLS vector<SubsetTrie::NodeId> G_base_nodes; // Bの部分集合に対応するノード(根を含む) [ClaudeCode加筆] (2026/11/30 ノード番号に変更)
static MT_TLS vector<int> G_base_cnt;     // 素数インデックス -> term数 [ClaudeCode加筆]
static MT_TLS vector<int> G_base_touched; // G_base_cntを触ったインデックス [ClaudeCode加筆]
static MT_TLS vector<int> G_base_self2;   // G_root_cnt < 2 かつ G_root_cnt + G_base_cnt >= 2 (昇順) [ClaudeCode加筆]

// Bの部分集合に対応するノードを集め、G_base_cntを数える [ClaudeCode加筆]
static void prune_base_gather(SubsetTrie::NodeId n, int pos, int nb)
{
  const SubsetTrie &T = *g_subset_trie;
  G_base_nodes.push_back(n);
  if(n != 0) // 根以外 [ClaudeCode加筆]
    {
      for(uint32_t k = T.leaf_begin[n]; k < T.leaf_begin[n+1]; k++)
	{
	  int i = T.leaf_list[k].first;
	  if(i >= G_pr_prime_end)
	    break;
	  if(G_base_cnt[i] == 0)
	    G_base_touched.push_back(i);
	  G_base_cnt[i] += T.leaf_list[k].second;
	}
    }
  if(!T.has_child(n))
    return;
  for(int j = pos; j < nb; j++)
    {
      SubsetTrie::NodeId c = T.find_child(n, G_pr_list[j]); // [ClaudeCode加筆]
      if(c != SubsetTrie::NONE)
	prune_base_gather(c, j+1, nb);
    }
}

// B = G_pr_list[0..nb-1] に対する G_base_* を作る [ClaudeCode加筆]
static void prune_base_build(int nb)
{
  for(size_t k = 0; k < G_base_touched.size(); k++)
    G_base_cnt[G_base_touched[k]] = 0;
  G_base_touched.clear();
  G_base_nodes.clear();
  G_base_self2.clear();

  prune_base_gather(0 /* 根 [ClaudeCode加筆] */, 0, nb);

  for(size_t k = 0; k < G_base_touched.size(); k++)
    {
      int i = G_base_touched[k];
      if(G_root_cnt[i] < 2 && G_root_cnt[i] + G_base_cnt[i] >= 2)
	G_base_self2.push_back(i);
    }
  sort(G_base_self2.begin(), G_base_self2.end());
}

// 最後の素数の段 (上のコメント参照) [ClaudeCode加筆]
// [ClaudeCode加筆] 2026/12/07 prune_leaf_level() の候補の計算を関数に分けた (-t2 の prune_dfs_rec() でも使う)。
// 最後の素数 (d = G_pr_depth-1) の候補を cand に昇順で入れる。d > 0 のときは d-1 の段で prune_base_build(d-1) を
// 済ませておくこと。
static void prune_leaf_candidates(int d, int first, vector<int> &cand)
{

  for(vector<int>::const_iterator itr = lower_bound(G_root_self2.begin(), G_root_self2.end(), first);
      itr != G_root_self2.end() && *itr < G_pr_prime_end; ++itr)
    cand.push_back(*itr);

  if(d > 0)
    {
      // d > 0 のとき、d-1 の段で prune_base_build(d-1) 済み [ClaudeCode加筆]
      int q = G_pr_list[d-1];

      for(vector<int>::const_iterator itr = lower_bound(G_base_self2.begin(), G_base_self2.end(), first);
	  itr != G_base_self2.end(); ++itr)
	cand.push_back(*itr);

      const SubsetTrie &T = *g_subset_trie;
      for(size_t k = 0; k < G_base_nodes.size(); k++)
	{
	  SubsetTrie::NodeId c = T.find_child(G_base_nodes[k], q); // [ClaudeCode加筆]
	  if(c == SubsetTrie::NONE)
	    continue;
	  for(uint32_t l = T.leaf_begin[c]; l < T.leaf_begin[c+1]; l++)
	    {
	      int i = T.leaf_list[l].first; // i > q [ClaudeCode加筆]
	      if(i >= G_pr_prime_end)
		break;
	      if(G_leaf_cnt[i] == 0)
		G_leaf_touched.push_back(i);
	      G_leaf_cnt[i] += T.leaf_list[l].second;
	    }
	}
      for(size_t k = 0; k < G_leaf_touched.size(); k++)
	{
	  int i = G_leaf_touched[k];
	  int base = G_root_cnt[i] + G_base_cnt[i];
	  // base >= 2 のものは G_root_self2 / G_base_self2 から加えている [ClaudeCode加筆]
	  if(base < 2 && base + G_leaf_cnt[i] >= 2)
	    cand.push_back(i);
	  G_leaf_cnt[i] = 0;
	}
      G_leaf_touched.clear();
    }
  sort(cand.begin(), cand.end());
}

static void prune_leaf_level(int d, int first)
{
  vector<int> cand;
  prune_leaf_candidates(d, first, cand); // [ClaudeCode加筆] 2026/12/07 関数に分けた

  int cur = first;
  for(size_t k = 0; k < cand.size(); k++)
    {
      int c = cand[k];
      if(RESTART_SKIP(d, c)) // [ClaudeCode加筆] 2026/12/06 --restart: 再開位置より前は飛ばす
	{
	  cur = c + 1;
	  continue;
	}
      prune_skip_range(d, cur, c);
      G_pr_list[d] = c;
      solve_combination(G_pr_depth, G_pr_list);
      cur = c + 1;
    }
  prune_skip_range(d, cur, G_pr_prime_end);
}

/* [ClaudeCode加筆]
  中間の段(d < r-1)で G_pr_list[d] = i の候補を求める。

  (1) prefixの素数pの判定は i について単調。pを含むterm Tについて
      m_T = (Tのうちprefix外の素数の最小値, 無ければINT_MAX) とすると
      Tが有効 ⇔ i <= m_T。有効なtermが2個以上必要なので、
      i の上限 limit = min_p (m_T の2番目に大きい値)。
  (2) 新しい素数 i 自身も「iを含み、他の素数が全てprefix内かiより大きい」
      termが2個以上必要 ⇔ m_T == i となる term T が2個以上。
      その個数 = G_pr_min_count[i] (Tの最小素数がi, prefixと無関係)
               + (prefixの素数を含み m_T == i の term 数)
  候補以外の i は全てbitmap_skipになるので、まとめて数える。
*/
/* [ClaudeCode加筆]
  (3) 2026/11/27 追加: 最終的な組み合わせ(素数r個)で使えるtermは、その組み合わせに
      含まれるので |T \ prefix| <= r-d (残りの枠の数) が必要。(1)(2)ともこの条件を
      満たすtermだけを数える。
*/
// [d][素数インデックス] -> その素数が最小素数で、素数の数が r-d 以下のterm数 [ClaudeCode加筆]
static vector<vector<int> > G_pr_min_count;
// [d] -> G_pr_min_count[d][i] >= 2 の素数インデックス(昇順) [ClaudeCode加筆]
static vector<vector<int> > G_pr_self2;

// [ClaudeCode加筆] 2026/12/07 prune_rec() の候補の計算を関数に分けた (-t2 の prune_dfs_rec() でも使う)。
// G_pr_list[0..d-1] を先頭に持つ組み合わせで、d 番目の素数の候補 (first 以上 hi 以下) を cand に昇順で入れる。
// 候補以外の素数を d 番目にすると、その組み合わせと、それに素数を加えた組み合わせ (素数は G_pr_depth 個まで) は
// どれも solve_combination() の bitmap 判定を通らない (上のコメントの (1)(2)(3))。
static void prune_candidates(int d, int first, int hi, vector<int> &cand)
{
  // prefixの素数を含むtermを走査: (1)の上限と(2)の prefix 依存分を求める [ClaudeCode加筆]
  const SubsetTrie &T = *g_subset_trie;
  for(int j = 0; j < d; j++)
    {
      int p = G_pr_list[j];
      int top1 = -1, top2 = -1;
      if(p < (int)T.prime_size())
	{
	  for(uint32_t k = T.prime_terms_off[p]; k < T.prime_terms_off[p+1]; k++) // [ClaudeCode加筆]
	    {
	      IndexType t = T.prime_terms_list[k];
	      if(g_atan_terms[t].get_cost() > g_cost_limit)
		continue;
	      int ps_size; // [ClaudeCode加筆]
	      const int *ps = T.term_primes(t, ps_size); // [ClaudeCode加筆]
	      int m = INT_MAX, first_prefix = -1, n_out = 0;
	      for(int l = 0; l < ps_size; l++)
		{
		  if(G_pr_in_prefix[ps[l]])
		    {
		      if(first_prefix < 0)
			first_prefix = ps[l];
		    }
		  else
		    {
		      if(m == INT_MAX)
			m = ps[l]; // 昇順なので最初が最小 [ClaudeCode加筆]
		      n_out++;
		    }
		}
	      if(n_out > G_pr_depth - d) // (3) 残りの枠に収まらない [ClaudeCode加筆]
		continue;
	      if(m > top1)
		{
		  top2 = top1;
		  top1 = m;
		}
	      else if(m > top2)
		top2 = m;

	      // (2) termを重複して数えないよう、prefix内の最小の素数のときだけ数える [ClaudeCode加筆]
	      if(first_prefix == p && m != INT_MAX && m >= first && m < G_pr_prime_end)
		{
		  if(G_leaf_cnt[m] == 0)
		    G_leaf_touched.push_back(m);
		  G_leaf_cnt[m]++;
		}
	    }
	}
      if(top2 < hi)
	hi = top2;
    }

  // (2) 候補 = G_pr_min_count[i] + prefix依存分 >= 2 [ClaudeCode加筆]
  for(size_t k = 0; k < G_leaf_touched.size(); k++)
    {
      int i = G_leaf_touched[k];
      if(i <= hi && G_pr_min_count[d][i] < 2 && G_pr_min_count[d][i] + G_leaf_cnt[i] >= 2)
	cand.push_back(i);
      G_leaf_cnt[i] = 0;
    }
  G_leaf_touched.clear();
  for(vector<int>::const_iterator itr = lower_bound(G_pr_self2[d].begin(), G_pr_self2[d].end(), first);
      itr != G_pr_self2[d].end() && *itr <= hi; ++itr)
    cand.push_back(*itr);
  sort(cand.begin(), cand.end());
}

#ifdef ENABLE_MULTITHREAD
static bool mt_dispatch_here(int d); // [ClaudeCode加筆] 2026/12/07
static bool mt_split_here(int d, bool &splitting); // [ClaudeCode加筆] 2026/12/08
static int G_mt_search_mode = 0; // [ClaudeCode加筆] 2026/12/07 子スレッドで探索する -t の番号 (0 または 3)
static void prune_next_rec(int d, int first, int node_count, int term_count,
			   BitmapType a_B1, BitmapType a_B2); // [ClaudeCode加筆] 2026/12/07 -t3
static void next_tls_init(int r);             // [ClaudeCode加筆] 2026/12/07 -t3
static void next_run_job(const int *list, int len); // [ClaudeCode加筆] 2026/12/07 -t3
#endif

// 枝刈り付きの組み合わせ生成 (d段目) [ClaudeCode加筆]
static void prune_rec(int d, int first)
{
#ifdef ENABLE_MULTITHREAD
  if(mt_dispatch_here(d)) // [ClaudeCode加筆] 2026/12/07 AtanList_mt: 親は先頭部分を JOB にして子スレッドに渡す
    return;
#endif
  if(d == G_pr_depth)
    {
      solve_combination(G_pr_depth, G_pr_list);
      return;
    }
  if(d == G_pr_depth - 1)
    {
      prune_leaf_level(d, first);
      return;
    }

  if(d == G_pr_depth - 2)
    prune_base_build(d); // 次の段(最後の素数)用。B = G_pr_list[0..d-1] [ClaudeCode加筆]

  vector<int> cand;
  prune_candidates(d, first, G_pr_prime_end - (G_pr_depth - d), cand); // [ClaudeCode加筆] 2026/12/07 関数に分けた

  int cur = first;
#ifdef ENABLE_MULTITHREAD
  bool splitting = false; // [ClaudeCode加筆] 2026/12/08 AtanList_mt: JOB を分割中
#endif
  for(size_t k = 0; k < cand.size(); k++)
    {
      int i = cand[k];
      if(RESTART_SKIP(d, i)) // [ClaudeCode加筆] 2026/12/06 --restart: 再開位置より前は飛ばす
	{
	  cur = i + 1;
	  continue;
	}
      prune_skip_range(d, cur, i);
      G_pr_list[d] = i;
#ifdef ENABLE_MULTITHREAD
      if(mt_split_here(d, splitting)) // [ClaudeCode加筆] 2026/12/08 AtanList_mt: 待っている子スレッドに渡す
	{
	  cur = i + 1;
	  continue;
	}
#endif
      G_pr_in_prefix[i] = 1;
      prune_rec(d+1, i+1);
      G_pr_in_prefix[i] = 0;
      cur = i + 1;
    }
  // 残り(候補の間, 上限超)は全てbitmap_skipになるので一括で数える [ClaudeCode加筆]
  prune_skip_range(d, cur, G_pr_prime_end);
}

// g_subset_trieの全ノードにleaf_countを設定する(log制限で捨てられるtermは数えない) [ClaudeCode加筆]
// (2026/11/30) SubsetTrie の leaf_begin/leaf_list を作る [ClaudeCode加筆]
static void prune_build_leaf_count(SubsetTrie &T)
{
  size_t nn = T.node_size();
  T.leaf_begin.assign(nn + 1, 0);
  T.leaf_list.clear();
  for(size_t n = 0; n < nn; n++)
    {
      T.leaf_begin[n] = T.leaf_list.size();
      for(SubsetTrie::NodeId c = T.child_begin[n]; c < T.child_begin[n+1]; c++)
	{
	  int cnt = 0;
	  for(uint32_t k = T.term_begin[c]; k < T.term_begin[c+1]; k++)
	    if(!(g_atan_terms[T.term_list[k]].get_cost() > g_cost_limit))
	      cnt++;
	  if(cnt > 0)
	    T.leaf_list.push_back(make_pair(T.node_prime[c], cnt));
	}
    }
  T.leaf_begin[nn] = T.leaf_list.size();
  vector<pair<int,int> >(T.leaf_list).swap(T.leaf_list); // 余分な容量を解放 [ClaudeCode加筆]
}

#ifdef ENABLE_MULTITHREAD
/* [ClaudeCode加筆] 2026/12/07 AtanList_mt (--threads 2 以上): -t0 の組み合わせの生成を子スレッドで並列に行う

  親スレッド: prune_rec() で組み合わせの先頭部分を作り、JOB として子スレッドに渡す (mt_dispatch_here())。
    JOB は、組み合わせ (素数 r 個) から最後の3個の素数を除いた先頭部分 (長さ r-3)。子スレッドは
    最後の3個を作る。r >= 4 (-c == -d >= 4) なので、先頭部分の長さは1以上。
  JOB の分割: JOB の大きさは大きく偏る (小さい素数を含む先頭部分ほど重い) ので、長さ r-3 の JOB を
    実行中の子スレッドは、r-2 個目の素数の候補を1つ進めるごとに、JOB を待っている子スレッドがあるか
    (G_mt_idle > 0) を調べ、あれば残りの候補をそれぞれ長さ r-2 の JOB にして置く (mt_split_here())。
    子スレッドは、全ての JOB が終わるまで (親が JOB を作り終え、実行中の JOB も無くなるまで) 終了しない。
  [ClaudeCode加筆] 2026/12/08 以前は長さ r-2 を基本にしていたが、枝刈りでほとんどの JOB がほぼ空になり、
    JOB の受け渡し (ロックと待ち合わせ) の負担が大きかったので、r-3 を基本にして、必要なときだけ分割する
    ようにした (LOG.txt 2026/12/08 参照)。分割しないで r-3 だけにすると、小さい条件で JOB の偏りで遅くなる。
  子スレッド: JOB の先頭部分を G_pr_list に入れて prune_rec() の続きを実行する。作業用の変数は
    MT_TLS でスレッドごとに持つ。素数表や term の表 (g_subset_trie, g_atan_terms) は読むだけ。
    -g が必須なので PARI は呼ばない。結果は子スレッドごとのファイル (mt + 3桁の番号 + ファイル名) に書く。
  progress 行: kill -USR2 PID を受けた後、どれかの JOB が終わった時点で、その子スレッドが親の出力ファイルに
    表示する。primes= は、まだ終わっていない JOB のうち最も前 (辞書順で最小) の JOB の先頭部分。
    (分割した JOB は、残りの候補を置いた後も、実行した部分が終わるまで終わっていない JOB とする。)
    これより前の JOB は全て終わっているので、AtanList_mt_re では --restart にそのまま与えて再開できる。
    (終わっていない JOB が無いとき (親が次の JOB を作る前) は表示を次の JOB の終わりまで延ばす。)
    total, bitmap_skip, pass は終わった JOB の合計 (親が飛ばした分は含まない)。
    jobs_done, jobs_queued は終わった JOB と、子スレッドに渡した JOB の数。
  kill PID (SIGTERM): progress 行を表示した後、全ての子スレッドは実行中の JOB を途中でやめて
    (MtStop を投げる)、ファイルを閉じる。親は "# terminated by SIGTERM" を表示して終了する。
  シグナルは親スレッドだけが受ける (子スレッドでは pthread_sigmask で止めておく)。
  JOB を終える順番はスレッドの実行状況で変わるので、結果の行の順番は AtanList と異なる。
  --restart (AtanList_mt_re, -DENABLE_RESTART も定義): 親は RESTART_SKIP で再開位置 P (JOB の先頭部分) より
    前の先頭部分を飛ばす。P に達した時点で g_restart_active は false になるので、子スレッドには再開の処理は無い。
    P が長さ r-2 のとき、P の手前の長さ r-3 の先頭部分を3個の JOB にしないよう、P に達する前は3個の JOB を作らない。
    P より後の JOB で中断前に終わっていたものはもう一度実行するので、その結果の行は重複する。
  [ClaudeCode加筆] 2026/12/07 -t3 にも対応 (G_mt_search_mode == 3)。方針は -t0 と同じ:
    親は prune_next_rec() で先頭部分を作り、prune_rec() と同じく入口の mt_dispatch_here() で JOB にする。
    子スレッドは next_run_job() で先頭部分のノードと term を集め直し (find_child() で辿る。親の処理と同じ結果)、
    prune_next_rec() の続きを実行する。-t3 の作業用の変数 (G_dfs_*, G_nx_*) も MT_TLS。
    -c == -d なので、-t3 の結果の行の集合は -t0 と同じ。progress 行の total, bitmap_skip は -t3 が調べた
    (素数 -d 個の) 組み合わせの数とそのうち bitmap 判定を通らなかった数で、枝刈りで作らなかった組み合わせは含まない。
*/
struct MtJob // [ClaudeCode加筆]
{
  int len;               // 先頭部分の長さ (r-2 または r-3)
  int prefix[MAX_DEPTH]; // 先頭部分の素数の番号
};
static mutex G_mt_mutex;                    // [ClaudeCode加筆] 以下の G_mt_* を守る
static condition_variable G_mt_cv_pop;      // [ClaudeCode加筆] JOB が入った/終わり
static condition_variable G_mt_cv_push;     // [ClaudeCode加筆] JOB の置き場が空いた/終わり
static deque<MtJob> G_mt_queue;             // [ClaudeCode加筆] 子スレッドに渡す JOB
static size_t G_mt_queue_max;               // [ClaudeCode加筆] G_mt_queue に置く JOB の最大数
static bool G_mt_closed = false;            // [ClaudeCode加筆] 親が全ての JOB を作り終えた
static atomic<int> G_mt_idle{0};            // [ClaudeCode加筆] 2026/12/08 JOB を待っている子スレッドの数
static int G_mt_running = 0;                // [ClaudeCode加筆] 2026/12/08 実行中の JOB の数
static uint64_t G_mt_jobs_split = 0;        // [ClaudeCode加筆] 2026/12/08 分割で置いた JOB の数
static uint64_t G_mt_jobs_queued = 0, G_mt_jobs_r3 = 0, G_mt_jobs_done = 0; // [ClaudeCode加筆]
static uint64_t G_mt_total = 0, G_mt_skip = 0, G_mt_call = 0; // [ClaudeCode加筆] 終わった JOB の合計
// [ClaudeCode加筆] 2026/12/08 JOB の先頭部分の辞書順 (先頭部分が一致するときは短い方が前)
struct MtJobLess
{
  bool operator()(const MtJob &a, const MtJob &b) const
  {
    return lexicographical_compare(a.prefix, a.prefix + a.len, b.prefix, b.prefix + b.len);
  }
};
static set<MtJob, MtJobLess> G_mt_pending;  // [ClaudeCode加筆] 子スレッドに渡して、まだ終わっていない JOB (辞書順) 2026/12/08 set に変更
static MtJob G_mt_last_pushed;              // [ClaudeCode加筆] 子スレッドに渡した JOB のうち辞書順で最後のもの

// [ClaudeCode加筆] 親: G_pr_list[0..len-1] を JOB にして置く。置き場が一杯なら空くまで待つ。
// 2026/12/08 子スレッド (split == true, JOB の分割) は待たずに置く (置き場の最大数を超えてもよい)。
static void mt_push(int len, bool split = false)
{
  MtJob job;
  job.len = len;
  for(int i = 0; i < len; i++)
    job.prefix[i] = G_pr_list[i];
  {
    unique_lock<mutex> lk(G_mt_mutex);
    if(!split)
      G_mt_cv_push.wait(lk, []{ return G_mt_queue.size() < G_mt_queue_max || mt_stop_requested(); });
    if(mt_stop_requested())
      throw MtStop();
    G_mt_queue.push_back(job);
    G_mt_pending.insert(job);
    if(G_mt_jobs_queued == 0 || MtJobLess()(G_mt_last_pushed, job))
      G_mt_last_pushed = job;
    G_mt_jobs_queued++;
    if(len == G_pr_depth - 3)
      G_mt_jobs_r3++;
    if(split)
      G_mt_jobs_split++;
  }
  G_mt_cv_pop.notify_one();
}

// [ClaudeCode加筆] 2026/12/08 子スレッド: 長さ r-3 の JOB の d == r-3 段目で、候補 i を G_pr_list[d] に入れた後に呼ぶ。
// JOB を待っている子スレッドがあれば (一度あれば、この段の残りの候補も全て) G_pr_list[0..d] を JOB にして置き、true を返す。
static bool mt_split_here(int d, bool &splitting)
{
  if(!G_mt_on || !G_mt_worker || d != G_pr_depth - 3)
    return false;
  if(!splitting && G_mt_idle.load(memory_order_relaxed) == 0)
    return false;
  splitting = true;
  mt_push(d + 1, true);
  return true;
}

// [ClaudeCode加筆] 親の prune_rec() から呼ぶ。d 段目以降を JOB にして子スレッドに渡したら true。
static bool mt_dispatch_here(int d)
{
  if(!G_mt_on || G_mt_worker)
    return false;
  if(d == G_pr_depth - 2 || (d == G_pr_depth - 3 && !RESTART_ON_PATH()))
    {
      mt_push(d);
      return true;
    }
  return false;
}

// [ClaudeCode加筆] progress 行を out000.txt に書く (2026/12/19 親の出力 (cout) から変更)。G_mt_mutex を取ってから呼ぶ。
// primes= は終わっていない最も前の JOB (無ければ最後に渡した JOB) の先頭部分。
static void mt_print_progress(void)
{
  const MtJob &job = G_mt_pending.empty() ? G_mt_last_pushed : *G_mt_pending.begin();
  string primes;
  for(int i = 0; i < job.len; i++)
    primes += format("{},", g_plist[job.prefix[i]]);
  g_log << format("# progress, primes={} total={}, bitmap_skip={}, pass={}, jobs_done={}, jobs_queued={}\n", // [ClaudeCode加筆] 2026/12/08 コンマが2個並ばないよう変更
		 primes, G_mt_total, G_mt_skip, G_mt_total - G_mt_skip,
		 G_mt_jobs_done, G_mt_jobs_queued);
  g_log.flush();
}

// [ClaudeCode加筆] 子スレッド: JOB を取り出して実行する。結果は out に書く。
static void mt_worker(ostream *out)
{
  G_mt_worker = true;
  G_mt_out = out;
  int list[MAX_DEPTH + 1] = {0};
  G_pr_list = list;
  G_pr_in_prefix.assign(G_pr_prime_end + 1, 0);
  G_leaf_cnt.assign(G_pr_prime_end + 1, 0);
  G_base_cnt.assign(G_pr_prime_end + 1, 0);
  if(G_mt_search_mode == 3) // [ClaudeCode加筆] 2026/12/07 -t3 の作業用の変数 (スレッドごと)
    next_tls_init(G_pr_depth);

  while(1)
    {
      MtJob job;
      {
	unique_lock<mutex> lk(G_mt_mutex);
	// [ClaudeCode加筆] 2026/12/08 実行中の JOB があれば、分割で JOB が置かれるかもしれないので待つ
	G_mt_idle++;
	G_mt_cv_pop.wait(lk, []{ return !G_mt_queue.empty() || (G_mt_closed && G_mt_running == 0) || mt_stop_requested(); });
	G_mt_idle--;
	if(mt_stop_requested() || G_mt_queue.empty())
	  break;
	job = G_mt_queue.front();
	G_mt_queue.pop_front();
	G_mt_running++;
      }
      G_mt_cv_push.notify_one();

      G_comb_total_counter = 0;
      G_comb_bitmap_skip_counter = 0;
      uint64_t call0 = g_atan_solve_call_count;
      for(int i = 0; i < job.len; i++)
	{
	  list[i] = job.prefix[i];
	  G_pr_in_prefix[list[i]] = 1;
	}
      try
	{
	  if(G_mt_search_mode == 3) // [ClaudeCode加筆] 2026/12/07 -t3
	    next_run_job(list, job.len);
	  else
	    prune_rec(job.len, list[job.len - 1] + 1);
	}
      catch(MtStop &)
	{
	  break; // kill PID: JOB を途中でやめる (作業用の変数は元に戻さない)
	}
      for(int i = 0; i < job.len; i++)
	G_pr_in_prefix[list[i]] = 0;

      bool stop = false;
      {
	lock_guard<mutex> lk(G_mt_mutex);
	G_mt_jobs_done++;
	G_mt_total += G_comb_total_counter;
	G_mt_skip += G_comb_bitmap_skip_counter;
	G_mt_call += g_atan_solve_call_count - call0;
	G_mt_pending.erase(job);
	G_mt_running--;
	if(G_mt_closed && G_mt_running == 0 && G_mt_queue.empty())
	  G_mt_cv_pop.notify_all(); // [ClaudeCode加筆] 2026/12/08 全ての JOB が終わった: 待っている子スレッドを終了させる
	// kill -USR2 / kill PID: JOB が終わった時点で表示する。終わっていない JOB が無いときは延ばす
	if(g_flag_progress_signal && !G_mt_pending.empty())
	  {
	    g_flag_progress_signal = 0;
	    mt_print_progress();
	    if(sigterm_received())
	      {
		G_mt_stop.store(true);
		stop = true;
	      }
	  }
      }
      if(stop)
	{
	  G_mt_cv_pop.notify_all();
	  G_mt_cv_push.notify_all();
	  break;
	}
    }
  if(mt_stop_requested())
    *out << format("{} terminated by SIGTERM\n", g_comment_prefix);
  else
    *out << format("{}EOF atan_solve_call_count={}\n", g_comment_prefix, g_atan_solve_call_count);
  out->flush();
}

// [ClaudeCode加筆] 親: 子スレッドを起動し、prune_rec() で JOB を作って渡す。全ての JOB が終わるまで待つ。
static void main_loop_mt(int offset)
{
  const int nth = g_mt_threads;
  G_mt_on = true;
  G_mt_queue_max = (size_t)nth * 16;

  // 子スレッドの出力ファイルを開く (開けなければ何もせずに終了)
  // [ClaudeCode加筆] 2026/12/19 ファイル名は outNNN.dat。-r で再開するときは追記する
  vector<ofstream *> outs(nth);
  for(int i = 0; i < nth; i++)
    {
      string name = out_file_name(i + 1);
      outs[i] = new ofstream(name, ios::out | (g_output_append ? ios::app : ios::trunc));
      if(!*outs[i])
	ERROR_EXIT(format("ERROR: cannot open output file: {}: {}\n", name, strerror(errno)));
      *outs[i] << format("{} AtanList_mt child thread {}/{} (log file: {})\n",
			 g_comment_prefix, i + 1, nth, LOG_FILE_NAME);
    }

  // シグナルは親だけが受けるよう、子スレッドを作る間は止めておく (子スレッドは止めたままになる)
  sigset_t sigs, old_sigs;
  sigemptyset(&sigs);
  sigaddset(&sigs, SIGUSR2);
  sigaddset(&sigs, SIGTERM);
  sigaddset(&sigs, SIGINT); // [ClaudeCode加筆] 2026/12/19 Ctrl-C も親だけが受ける
  pthread_sigmask(SIG_BLOCK, &sigs, &old_sigs);
  vector<thread> th;
  for(int i = 0; i < nth; i++)
    th.emplace_back(mt_worker, outs[i]);
  pthread_sigmask(SIG_SETMASK, &old_sigs, NULL);

  try
    {
      if(G_mt_search_mode == 3) // [ClaudeCode加筆] 2026/12/07 -t3
	prune_next_rec(0, offset, 1, 0, 0, 0);
      else
	prune_rec(0, offset);
    }
  catch(MtStop &)
    {
      // kill PID: 子スレッドが progress 行を表示した。JOB を作るのをやめる
    }
  {
    lock_guard<mutex> lk(G_mt_mutex);
    G_mt_closed = true;
  }
  G_mt_cv_pop.notify_all();
  for(int i = 0; i < nth; i++)
    th[i].join();
  for(int i = 0; i < nth; i++)
    delete outs[i]; // ファイルを閉じる

  g_atan_solve_call_count += G_mt_call;
  g_log << format("# threads: jobs={} (last 3 primes: {}, split: {}), total={}, bitmap_skip={}, pass={}\n",
		 G_mt_jobs_done, G_mt_jobs_r3, G_mt_jobs_split, G_mt_total, G_mt_skip, G_mt_total - G_mt_skip);
  // 全ての JOB が終わった後に kill -USR2 / kill PID を受けていた場合
  if(g_flag_progress_signal)
    {
      g_flag_progress_signal = 0;
      mt_print_progress();
    }
  exit_if_sigterm();
}
#endif

// [ClaudeCode加筆] 2026/12/07 main_loop_fixdepth_prune() の準備を関数に分けた (-t2 の prune_dfs_rec() でも使う)。
// 素数 r 個までの組み合わせ (素数の番号は g_plist_offset .. g_plist_offset+n-1) 用の表を作る。
// list は作業中の組み合わせ (r+1 個以上の大きさ)。
static void prune_setup(int n, int r, int *list)
{
  int offset = g_plist_offset;
  G_pr_depth = r;
  G_pr_prime_end = n + offset;
  G_pr_list = list;
  G_pr_in_prefix.assign(G_pr_prime_end + 1, 0);
  G_leaf_cnt.assign(G_pr_prime_end + 1, 0);
  G_leaf_touched.clear();

  static bool leaf_count_built = false; // [ClaudeCode加筆]
  if(!leaf_count_built)
    {
      prune_build_leaf_count(*g_subset_trie);
      leaf_count_built = true;
    }

  G_pr_min_count.assign(r, vector<int>(G_pr_prime_end + 1, 0));
  G_pr_self2.assign(r, vector<int>());
  for(size_t t = 1; t < g_subset_trie->term_size(); t++)
    {
      int sz; // [ClaudeCode加筆]
      const int *tps = g_subset_trie->term_primes(t, sz); // [ClaudeCode加筆]
      if(sz == 0)
	continue;
      if(g_atan_terms[t].get_cost() > g_cost_limit)
	continue;
      int m = tps[0];
      if(m >= G_pr_prime_end)
	continue;
      for(int d = 0; d < r; d++)
	if(sz <= r - d) // (3) [ClaudeCode加筆]
	  G_pr_min_count[d][m]++;
    }
  for(int d = 0; d < r; d++)
    for(int i = 0; i < G_pr_prime_end; i++)
      if(G_pr_min_count[d][i] >= 2)
	G_pr_self2[d].push_back(i);

  G_base_cnt.assign(G_pr_prime_end + 1, 0);
  G_base_touched.clear();
  G_base_nodes.clear();
  G_base_self2.clear();

  G_root_cnt.assign(G_pr_prime_end + 1, 0);
  G_root_self2.clear();
  {
    // 根の leaf [ClaudeCode加筆]
    const SubsetTrie &T = *g_subset_trie;
    for(uint32_t k = T.leaf_begin[0]; k < T.leaf_begin[1]; k++)
      if(T.leaf_list[k].first < G_pr_prime_end)
	{
	  G_root_cnt[T.leaf_list[k].first] = T.leaf_list[k].second;
	  if(T.leaf_list[k].second >= 2)
	    G_root_self2.push_back(T.leaf_list[k].first);
	}
  }
}

// main_loop_fixdepth() の枝刈り版の入口 [ClaudeCode加筆]
static void
main_loop_fixdepth_prune (int n, int r)
{
  if (n < r)
    return;

  int list[r + 1];
  int offset = g_plist_offset; // 最小の素数を5より大きくした場合
  for (int i = 0; i <= r; i++)
    list[i] = 0;

  prune_setup(n, r, list); // [ClaudeCode加筆] 2026/12/07 準備を関数に分けた

#ifdef ENABLE_MULTITHREAD
  if(g_mt_threads >= 2) // [ClaudeCode加筆] 2026/12/07 AtanList_mt: 子スレッドを使う
    {
      main_loop_mt(offset);
      return;
    }
#endif
  prune_rec(0, offset);
}

/* nCr の rを -c から -d まで変化させる。 */
void
main_loop (int psize, int start_depth, int end_depth)
{
  int i;

  for (i = start_depth; i <= end_depth; i++)
    {
      if (DEBUG)
	g_log << format("#*DEPTH={}\n", i);
#ifdef ENABLE_RESTART
      // [ClaudeCode加筆] 2026/12/06 --restart: 再開位置より少ない素数の組み合わせは処理済みなので飛ばす。
      // 再開位置の深さで P に達しなかったときは、次の深さから普通に探索する。
      int restart_depth = (int)g_restart_list.size();
#ifdef ENABLE_MULTITHREAD
      // [ClaudeCode加筆] 2026/12/07 AtanList_mt_re (--threads 2 以上): P は JOB の先頭部分 (r-3 または r-2 個) で、
      // 深さ i (= -c = -d) の探索の中で使う
      if (g_mt_threads >= 2)
	restart_depth = i;
#endif
      if (g_restart_active && i < restart_depth)
	continue;
      if (i > restart_depth)
	g_restart_active = false;
#endif
      if (g_subset_trie != NULL) // [ClaudeCode加筆]
	main_loop_fixdepth_prune (psize, i); // nCr(psize, i), 枝刈り版 [ClaudeCode加筆]
      else
	main_loop_fixdepth (psize, i); // nCr(psize, i)
    }
}

/* [ClaudeCode加筆] 2026/12/07 -t2 の高速化 (元の実装は -t12 = main_loop_t12())

  元の -t2 と同じく、素数の組み合わせを辞書順の深さ優先で作り (5 / 5,13 / 5,13,17 / ... / 5,17 / ...)、
  素数が -c 個以上 -d 個以下の組み合わせごとに、その素数だけからなる term を集めて bitmap 判定
  (全ての素数が2個以上の term に現れる) を通れば solve_collected_terms() に渡す。出力 (順番を含む) は元の実装と同じ。

  高速化: -t0 の枝刈りの候補の計算 prune_candidates() を使い、次に加える素数を候補だけにする。
  最後の素数 (-d 個目) の段は、-t0 と同じく prune_leaf_candidates() を使う (その前の段で prune_base_build())。
  候補以外の素数を加えた組み合わせと、それにさらに素数を加えた組み合わせ (素数は -d 個まで) は、
  どれも bitmap 判定を通らないので作らない。-t0 と違い途中の深さでも出力するので、候補の上限は
  素数の番号の最大値にする (残りの素数の個数では制限しない)。
  (元の -t2 は、加えた素数を含む term が無いときだけ飛ばしていた。)

  term の集め方: 素数を加えるたびに、組み合わせの部分集合に対応する g_subset_trie のノードの一覧を広げながら
  集める (元の -t2 と同じ考え方)。ノードと term は深さごとに配列の後ろに積む。
  (2026/12/07 組み合わせごとに collect_terms_trie() で集める -t1 版も作ったが、-t2 より遅く不要と判断して削除した。
  -t1 は元の実装 main_loop_t1() のまま。)
  progress 行は、kill -USR2 PID を受けた後に作った (素数が -c 個以上の) 組み合わせで表示する。形式は元の -t1 と同じ
  (元の -t2 は bitmap 判定を通った組み合わせでだけ表示していた)。
*/
static int G_t23_start_depth; // [ClaudeCode加筆] 出力する組み合わせの素数の最小個数 (-c)
// (2026/12/07 AtanList_mt の -t3 ではスレッドごとに持つので MT_TLS)
static MT_TLS vector<SubsetTrie::NodeId> G_t23_node; // [ClaudeCode加筆] 組み合わせの部分集合に対応するノード
static MT_TLS vector<BitmapType> G_t23_node_bit;     // [ClaudeCode加筆] そのノードの部分集合 (組み合わせの何番目の素数か)
static MT_TLS vector<TermBitmap> G_t23_term;        // [ClaudeCode加筆] 集めた term

// [ClaudeCode加筆] 2026/12/08 ノード c (組み合わせの部分集合 b) を G_t23_node[nc] に積み、その term を
// G_t23_term[tc..] に集めて B1, B2 を更新する (-t2, -t3, AtanList_mt の JOB の復元で共通)。
// 探索の内側のループで呼ぶので必ずインライン展開する。
static inline __attribute__((always_inline)) void
t23_add_node(const SubsetTrie &T, SubsetTrie::NodeId c, BitmapType b, int &nc, int &tc,
	     BitmapType &B1, BitmapType &B2)
{
  G_t23_node[nc] = c;
  G_t23_node_bit[nc] = b;
  nc++;
  const int s = T.term_begin[c+1] - T.term_begin[c];
  if(tc + s >= MAX_TERM_SIZE)
    ERROR_INTERNAL_EXIT("ERROR(internal): Overflow : term_count\n");
  const IndexType *v = T.term_list.data() + T.term_begin[c];
  for(int l = 0; l < s; l++)
    {
      const double lg = g_atan_terms[v[l]].get_cost();
      if(lg > g_cost_limit)
	continue;
      G_t23_term[tc++].set(v[l], b, lg);
      CAL_BITMAP(b, B1, B2);
    }
}

// [ClaudeCode加筆] 2026/12/08 d 番目の素数の候補を求める (-t2, -t3 で共通)。
static void t23_candidates(int d, int first, vector<int> &cand)
{
  if(d == G_pr_depth - 1)
    prune_leaf_candidates(d, first, cand); // 最後の素数: -t0 の prune_leaf_level() と同じ (速い)
  else
    prune_candidates(d, first, G_pr_prime_end - 1, cand);
  if(d == G_pr_depth - 2)
    prune_base_build(d); // 次の段 (最後の素数) 用。B = G_pr_list[0..d-1]
}

// [ClaudeCode加筆] 2026/12/08 -t2, -t3 の作業用の変数 (G_dfs_*) を用意する。
static void t23_tls_init(int r)
{
  G_t23_node.assign((size_t)1 << r, 0);
  G_t23_node_bit.assign((size_t)1 << r, 0);
  G_t23_term.assign(MAX_TERM_SIZE + 1, TermBitmap());
  G_t23_node[0] = 0; // 根 (空集合)
  G_t23_node_bit[0] = 0;
}

// [ClaudeCode加筆] progress 行 (元の -t1 と同じ形式)
static void t23_progress(int size, int term_count)
{
  g_flag_progress_signal = 0;
  string primes;
  for(int i = 0; i < size; i++)
    primes += format("{},", g_plist[G_pr_list[i]]);
  g_log << format("# progress, primes={} depth={}, term_count={}\n", primes, size, term_count);
  g_log.flush();
  exit_if_sigterm();
}

// [ClaudeCode加筆] G_pr_list[0..d-1] に d 番目の素数を加えた組み合わせを作る。
// node_count, term_count, a_B1, a_B2 が G_pr_list[0..d-1] のノードの数、term の数、bitmap。
static void prune_dfs_rec(int d, int first, int node_count, int term_count,
			  BitmapType a_B1, BitmapType a_B2)
{
  const SubsetTrie &T = *g_subset_trie;
  vector<int> cand;
  t23_candidates(d, first, cand);

  for(size_t k = 0; k < cand.size(); k++)
    {
      const int i = cand[k];
      if(RESTART_SKIP(d, i)) // --restart: 再開位置より前は飛ばす
	continue;
      G_pr_list[d] = i;
      G_pr_in_prefix[i] = 1;

      int nc = node_count, tc = term_count;
      BitmapType B1 = a_B1, B2 = a_B2;
      const BitmapType top = ((BitmapType)1) << d;
      B1 += top;
      B2 += top;
      for(int j = 0; j < node_count; j++)
	{
	  SubsetTrie::NodeId c = T.find_child(G_t23_node[j], i);
	  if(c == SubsetTrie::NONE)
	    continue;
	  const BitmapType b = G_t23_node_bit[j] | top;
	  t23_add_node(T, c, b, nc, tc, B1, B2);
	}

      // 組み合わせ G_pr_list[0..d] の出力 (--restart: 再開位置の途中は処理済み)
      if(d + 1 >= G_t23_start_depth && !RESTART_ON_PATH())
	{
	  if(g_flag_progress_signal)
	    t23_progress(d + 1, tc);
	  if((B1 | B2) == 0)
	    {
	      for(int l = 0; l < tc; l++)
		G_term_bitmap_list[l] = G_t23_term[l];
	      solve_collected_terms(d + 1, G_pr_list, tc);
	    }
	}

      if(d + 1 < G_pr_depth)
	prune_dfs_rec(d + 1, i + 1, nc, tc, B1, B2);
      G_pr_in_prefix[i] = 0;
    }
}

// [ClaudeCode加筆] -t2 の入口
void
main_loop_t2 (int psize, int start_depth, int end_depth)
{
  const int r = end_depth;
  int list[r + 1];
  for (int i = 0; i <= r; i++)
    list[i] = 0;
  prune_setup(psize, r, list);

  G_t23_start_depth = start_depth;
  t23_tls_init(r);
  prune_dfs_rec(0, g_plist_offset, 1, 0, 0, 0);
}

/* [ClaudeCode加筆] 2026/12/07 -t3 の高速化 (元の実装は -t13 = main_loop_t13())

  元の -t3 は、今の組み合わせの部分集合に対応する trie のノードの子を全部集めて素数の順に並べ
  (TrieNext、-T の表)、子のある素数だけを次に加えていた。新しい -t3 はこの考え方を g_subset_trie で行い、
  さらに -t2 (main_loop_t2) と同じく -t0 の枝刈りの候補だけに絞る:
    1. prune_candidates() / prune_leaf_candidates() で候補を求め、候補の素数に通し番号を付ける (G_nx_pos)。
    2. 今のノード (G_t23_node[0..node_count-1]) の子のうち、素数が候補であるものを集め、
       候補の番号で数え上げソートする (G_nx_ent、深さごとの表 G_nx_buf[d])。
    3. 子が1つも無い候補は飛ばす (その素数を含む term が無いので、その組み合わせと、それに素数を加えた
       組み合わせはどれも bitmap 判定を通らない)。子のある候補ごとに -t2 と同じく term を集めて出力・再帰する。
  -t2 との違いは、ノードごとに候補を二分探索 (find_child) するか、ノードの子を走査して候補に振り分けるか。
  出力 (順番を含む) は元の -t3 (= -t2) と同じ。-T は使わない (-t13 だけが使う)。
*/
struct NextEnt { SubsetTrie::NodeId child; int j; }; // [ClaudeCode加筆] 子のノードと、親の G_t23_node の番号
static MT_TLS vector<int> G_nx_pos;                 // [ClaudeCode加筆] 素数 -> 候補の番号 (候補でなければ -1)
static MT_TLS vector<vector<NextEnt> > G_nx_buf;    // [ClaudeCode加筆] 深さごとの子の表 (候補の番号順)
static MT_TLS vector<vector<uint32_t> > G_nx_begin; // [ClaudeCode加筆] 深さごと: 候補 k の子は G_nx_buf[d][begin[k] .. begin[k+1])

// [ClaudeCode加筆] 2026/12/07 -t3 の作業用の変数を用意する (AtanList_mt では子スレッドごとに呼ぶ)
static void next_tls_init(int r)
{
  t23_tls_init(r);
  G_nx_pos.assign(max<size_t>(G_pr_prime_end, g_subset_trie->prime_size()) + 1, -1);
  G_nx_buf.assign(r, vector<NextEnt>());
  G_nx_begin.assign(r, vector<uint32_t>());
}

// [ClaudeCode加筆] G_pr_list[0..d-1] に d 番目の素数を加えた組み合わせを作る (-t3)。
// node_count, term_count, a_B1, a_B2 は prune_dfs_rec() と同じ。
static void prune_next_rec(int d, int first, int node_count, int term_count,
			   BitmapType a_B1, BitmapType a_B2)
{
#ifdef ENABLE_MULTITHREAD
  if(mt_dispatch_here(d)) // [ClaudeCode加筆] 2026/12/07 AtanList_mt: 親は先頭部分を JOB にして子スレッドに渡す
    return;
#endif
  const SubsetTrie &T = *g_subset_trie;
  vector<int> cand;
  t23_candidates(d, first, cand);
  if(cand.empty())
    return;

  // 今のノードの子のうち候補の素数のものを、候補の番号で数え上げソートする
  const int nc_cand = cand.size();
  for(int k = 0; k < nc_cand; k++)
    G_nx_pos[cand[k]] = k;
  vector<uint32_t> &beg = G_nx_begin[d];
  vector<NextEnt> &buf = G_nx_buf[d];
  beg.assign(nc_cand + 1, 0);
  const int lo_p = cand.front(), hi_p = cand.back();
  for(int pass = 0; pass < 2; pass++)
    {
      for(int j = 0; j < node_count; j++)
	{
	  const SubsetTrie::NodeId n = G_t23_node[j];
	  SubsetTrie::NodeId a = T.child_begin[n], b = T.child_begin[n+1];
	  // 素数が lo_p 以上の最初の子 (子は素数の昇順)
	  while(a < b)
	    {
	      SubsetTrie::NodeId mid = a + (b - a) / 2;
	      if(T.node_prime[mid] < lo_p)
		a = mid + 1;
	      else
		b = mid;
	    }
	  for(SubsetTrie::NodeId c = a; c < T.child_begin[n+1]; c++)
	    {
	      const int p = T.node_prime[c];
	      if(p > hi_p)
		break;
	      const int k = G_nx_pos[p];
	      if(k < 0)
		continue;
	      if(pass == 0)
		beg[k + 1]++;
	      else
		buf[beg[k]++] = NextEnt{c, j};
	    }
	}
      if(pass == 0)
	{
	  for(int k = 0; k < nc_cand; k++)
	    beg[k + 1] += beg[k];
	  buf.resize(beg[nc_cand]);
	}
      else
	{
	  // beg[k] は候補 k の終わりになったので1つずらして始めに戻す
	  for(int k = nc_cand; k > 0; k--)
	    beg[k] = beg[k - 1];
	  beg[0] = 0;
	}
    }
  for(int k = 0; k < nc_cand; k++)
    G_nx_pos[cand[k]] = -1;

#ifdef ENABLE_MULTITHREAD
  bool splitting = false; // [ClaudeCode加筆] 2026/12/08 AtanList_mt: JOB を分割中
#endif
  for(int k = 0; k < nc_cand; k++)
    {
      if(beg[k] == beg[k + 1])
	continue; // 子が無い (この素数を含む term が無い)
      const int i = cand[k];
      if(RESTART_SKIP(d, i)) // --restart: 再開位置より前は飛ばす
	continue;
      G_pr_list[d] = i;
#ifdef ENABLE_MULTITHREAD
      if(mt_split_here(d, splitting)) // [ClaudeCode加筆] 2026/12/08 AtanList_mt: 待っている子スレッドに渡す
	continue;
#endif
      G_pr_in_prefix[i] = 1;

      int nc = node_count, tc = term_count;
      BitmapType B1 = a_B1, B2 = a_B2;
      const BitmapType top = ((BitmapType)1) << d;
      B1 += top;
      B2 += top;
      for(uint32_t e = beg[k]; e < beg[k + 1]; e++)
	{
	  const SubsetTrie::NodeId c = buf[e].child;
	  const BitmapType b = G_t23_node_bit[buf[e].j] | top;
	  t23_add_node(T, c, b, nc, tc, B1, B2);
	}

      // 組み合わせ G_pr_list[0..d] の出力 (--restart: 再開位置の途中は処理済み)
      if(d + 1 >= G_t23_start_depth && !RESTART_ON_PATH())
	{
	  // [ClaudeCode加筆] 2026/12/07 AtanList_mt の progress 行用に、調べた組み合わせの数を数える
	  // (-t0 と違い、枝刈りで作らなかった組み合わせは数えない)
	  G_comb_total_counter++;
	  if((B1 | B2) != 0)
	    G_comb_bitmap_skip_counter++;
#ifdef ENABLE_MULTITHREAD
	  if(mt_stop_requested()) // [ClaudeCode加筆] 2026/12/07 kill PID: 子スレッドは実行中の JOB をやめる
	    throw MtStop();
#endif
	  if(PROGRESS_SIGNAL_HERE()) // [ClaudeCode加筆] 2026/12/07 AtanList_mt では JOB の終わりに表示する
	    t23_progress(d + 1, tc);
	  if((B1 | B2) == 0)
	    {
	      for(int l = 0; l < tc; l++)
		G_term_bitmap_list[l] = G_t23_term[l];
	      solve_collected_terms(d + 1, G_pr_list, tc);
	    }
	}

      if(d + 1 < G_pr_depth)
	prune_next_rec(d + 1, i + 1, nc, tc, B1, B2);
      G_pr_in_prefix[i] = 0;
    }
}

#ifdef ENABLE_MULTITHREAD
// [ClaudeCode加筆] 2026/12/07 AtanList_mt の子スレッド: JOB の先頭部分 list[0..len-1] のノードと term を集め直してから
// prune_next_rec() の続きを実行する (G_pr_list == list、G_pr_in_prefix は呼び出し側で設定済み)。
// ノードは親の prune_next_rec() と同じ順 (親のノードの番号順) に並ぶ。
static void next_run_job(const int *list, int len)
{
  const SubsetTrie &T = *g_subset_trie;
  int nc = 1, tc = 0;
  BitmapType B1 = 0, B2 = 0;
  for(int d = 0; d < len; d++)
    {
      const int i = list[d];
      const BitmapType top = ((BitmapType)1) << d;
      B1 += top;
      B2 += top;
      const int n0 = nc;
      for(int j = 0; j < n0; j++)
	{
	  const SubsetTrie::NodeId c = T.find_child(G_t23_node[j], i);
	  if(c == SubsetTrie::NONE)
	    continue;
	  const BitmapType b = G_t23_node_bit[j] | top;
	  t23_add_node(T, c, b, nc, tc, B1, B2);
	}
    }
  prune_next_rec(len, list[len - 1] + 1, nc, tc, B1, B2);
}
#endif

// [ClaudeCode加筆] -t3 の入口
void
main_loop_t3 (int psize, int start_depth, int end_depth)
{
  const int r = end_depth;
  int list[r + 1];
  for (int i = 0; i <= r; i++)
    list[i] = 0;
  prune_setup(psize, r, list);

  G_t23_start_depth = start_depth;
  next_tls_init(r);
#ifdef ENABLE_MULTITHREAD
  if(g_mt_threads >= 2) // [ClaudeCode加筆] 2026/12/07 AtanList_mt: 子スレッドを使う (-t0 と同じ方針)
    {
      G_mt_search_mode = 3;
      main_loop_mt(g_plist_offset);
      return;
    }
#endif
  prune_next_rec(0, g_plist_offset, 1, 0, 0, 0);
}

static TermBitmap G_term_bitmap_work[MAX_TERM_SIZE+1];
static int *G_work_list;
static PrimeIdxList *G_comb_primes_list;
static BitmapType *G_bitmap_list;
static int G_prime_count;
static int G_max_depth;
static int G_start_depth;

/* [ClaudeCode加筆] 2026/12/08 -t1, -t12, -t13 (main_loop_t1, main_loop_t12, main_loop_t13) で共通の処理 */

// progress 行の先頭 ("# progress, primes=5,13,...,") を表示する。続きは呼び出し側で表示する。
static void legacy_progress_primes(int depth)
{
  g_log << "# progress";
  g_log << ", primes=" ;
  for(int i = 0; i < depth; i++)
    g_log << g_plist[G_work_list[i]] << ",";
}

// 集めた term (G_term_bitmap_work) を G_term_bitmap_list に写して solve_collected_terms() で解く。
static void legacy_emit(int depth, int term_count)
{
  G_term_bitmap_work[term_count].term=0;
  for(int i = 0; i < term_count; i++)
    G_term_bitmap_list[i] = G_term_bitmap_work[i];
  solve_collected_terms (depth, G_work_list, term_count);
}

// 素数の組み合わせ (bitmap b) の term のリスト terms を G_term_bitmap_work に追加する (log が大きいものは除く)。
// 多すぎる場合は msg を表示して false を返す (呼び出し側はその枝を打ち切る)。
static bool legacy_add_terms(const vector<IndexType> &terms, BitmapType b, int &term_count,
			     BitmapType &B1, BitmapType &B2, const char *msg)
{
  int s = terms.size();
  if((term_count + s) >= MAX_TERM_SIZE)
    {
      cerr << format("ERROR: {}. MAX_TERM_SIZE = {}\n", msg, MAX_TERM_SIZE);
      return false;
    }
  for(int k = 0; k < s; k++)
    {
      IndexType t = terms[k];
      double l = g_atan_terms.at(t).get_cost();

      if(l > g_cost_limit)
	continue;

      G_term_bitmap_work[term_count++].set(t, b, l);
      CAL_BITMAP(b, B1, B2);
    }
  return true;
}

// G_prime_count, G_max_depth, G_start_depth を設定し、G_work_list と G_bitmap_list を確保する。表の大きさ 2^G_max_depth を返す。
static int legacy_setup(int psize, int start_depth, int end_depth)
{
  G_prime_count = psize;
  G_max_depth = end_depth;
  G_start_depth = start_depth;

  const int leng = 1 << G_max_depth;

  G_work_list = new int [G_max_depth+1];
  for (int i = 0; i < G_max_depth; i++)
    G_work_list[i] = 0;

  G_bitmap_list = new BitmapType[leng+1];
  G_bitmap_list[0]=0;
  return leng;
}

static void legacy_cleanup(void)
{
  delete [] G_work_list;
  delete [] G_bitmap_list;
}

static void
main_loop_t1_aux(const int last, const int depth, const int a_term_count,
		      const BitmapType a_B1, const BitmapType a_B2)
{
  int offset = g_plist_offset; // 最小の素数を5より大きくした場合

  if(depth >= G_start_depth && (a_B1 | a_B2)==0 && !RESTART_ON_PATH()) // [ClaudeCode加筆] 2026/12/06 --restart: 再開位置の途中は処理済み
    {
      if(g_flag_progress_signal) // [ClaudeCode加筆] 2026/12/01 kill -USR2 PID を受けたときだけ表示
	{
	  g_flag_progress_signal = 0;
	  legacy_progress_primes(depth);
	  g_log << format(" depth={}, term_count={}\n", depth, a_term_count);

	  g_log.flush();
	  exit_if_sigterm(); // [ClaudeCode加筆] 2026/12/06 kill PID のときは表示後に終了
	}
      legacy_emit(depth, a_term_count);
    }

  if (G_max_depth == depth) {
    return;
  }

  for (int i = last; i < G_prime_count; i++) {
    if(RESTART_SKIP(depth, i + offset)) // [ClaudeCode加筆] 2026/12/06 --restart: 再開位置より前は飛ばす
      continue;
    int bp_size = 1 << depth;
    BitmapType NUMTOP1 = 1; NUMTOP1<<= depth;
    BitmapType B1 = a_B1 + NUMTOP1; //bitmapの向きが以前と逆。
    BitmapType B2 = a_B2 + NUMTOP1;
    int term_count = a_term_count;

    for(int j=0, k=bp_size; j < bp_size; j++,k++)
      {
	G_comb_primes_list[k]=G_comb_primes_list[j];

	G_comb_primes_list[k].push_back(i+offset);
	BitmapType b =G_bitmap_list[k];

	PrimesTermMap::iterator itr = g_primes_term_map.find(G_comb_primes_list[k]);
	if(itr != g_primes_term_map.end()
	   && !legacy_add_terms(itr->second, b, term_count, B1, B2, "Overflow term_count"))
	  return;
      }
    G_work_list[depth] = i + offset;

    main_loop_t1_aux(i+1, depth + 1, term_count, B1, B2);
  }
  G_work_list[depth] = 0;
}

void
main_loop_t1 (int psize, int start_depth, int end_depth)
{
  const int leng = legacy_setup(psize, start_depth, end_depth);

  BitmapType NUMTOP1 = 1;
  for (int i = 0, bp_size=1; i < G_max_depth; i++, NUMTOP1 <<=1, bp_size<<=1)
    for(int j=0, k=bp_size; j < bp_size; j++,k++)
      G_bitmap_list[k] = G_bitmap_list[j] + NUMTOP1;
  G_bitmap_list[leng]=0;
  G_comb_primes_list = new PrimeIdxList[leng+1];


  main_loop_t1_aux(0, 0, 0, 0, 0); // nCr(psize, end_depth)

  legacy_cleanup();
  delete [] G_comb_primes_list;
}

static PrimesTermTrie **G_comb_trie_nodes=NULL;

static void
main_loop_t12_aux(const int last, const int depth,
		   const int a_term_count, const int a_trie_count,
		   const BitmapType a_B1, const BitmapType a_B2)
{
  static uint64_t trie_skip_counter=0;
  static uint64_t comb_counter=0;

  int offset = g_plist_offset; // 最小の素数を5より大きくした場合


  /* main */
  if(depth >= G_start_depth && (a_B1 | a_B2)==0 && !RESTART_ON_PATH()) // [ClaudeCode加筆] 2026/12/06 --restart: 再開位置の途中は処理済み
    {
      comb_counter++;
      if(g_flag_progress_signal) // [ClaudeCode加筆] 2026/12/01 kill -USR2 PID を受けたときだけ表示
	{
	  g_flag_progress_signal = 0;
	  legacy_progress_primes(depth);
	  g_log << format(" comb_counter={}, trie_skip_counter={}, depth={}, term_count={}, trie_count={}\n",
			 comb_counter, trie_skip_counter, depth, a_term_count, a_trie_count);
	  g_log.flush();
	  exit_if_sigterm(); // [ClaudeCode加筆] 2026/12/06 kill PID のときは表示後に終了
	}
      legacy_emit(depth, a_term_count);
    }

  if (G_max_depth == depth) {
    return;
  }

  /* nCr 生成 */
  for (int i = last; i < G_prime_count; i++) {
    if(RESTART_SKIP(depth, i + offset)) // [ClaudeCode加筆] 2026/12/06 --restart: 再開位置より前は飛ばす
      continue;
    BitmapType NUMTOP1 = 1; NUMTOP1<<= depth;
    BitmapType B1 = a_B1 + NUMTOP1; //bitmapの向きが以前と逆。
    BitmapType B2 = a_B2 + NUMTOP1;
    int term_count = a_term_count;
    int trie_count = a_trie_count;

    /* trie 生成 */
    for(int j=0; j < trie_count ;j++, trie_count++)
      {
	if(j == 0)
	  G_comb_trie_nodes[trie_count] = g_primes_term_trie->find1(i+offset);
	else
	  G_comb_trie_nodes[trie_count] = G_comb_trie_nodes[j]->find1(i+offset);

	if(G_comb_trie_nodes[trie_count] == NULL)
	  {
	    trie_count--;
	    continue;
	  }

	BitmapType b =G_bitmap_list[trie_count] = G_bitmap_list[j] + NUMTOP1;
	vector<IndexType> *ap =G_comb_trie_nodes[trie_count]->atan_list;
	if(ap != NULL && !legacy_add_terms(*ap, b, term_count, B1, B2, "Overflow : term_count"))
	  return;
      }
    G_work_list[depth] = i + offset;
    if(a_trie_count == trie_count)
      {
	/* trieが増えなかったので飛ばす */
	trie_skip_counter++;
	continue;
      }
    //nCr再帰
    main_loop_t12_aux(i+1, depth + 1, term_count, trie_count, B1, B2);
  }
  G_work_list[depth] = 0;
}

void
main_loop_t12 (int psize, int start_depth, int end_depth)
{
  const int leng = legacy_setup(psize, start_depth, end_depth);

  G_comb_trie_nodes = new PrimesTermTrie*[leng+1];
  for(int i = 0; i <= leng; i++)
    G_comb_trie_nodes[i] = NULL;

  main_loop_t12_aux(0, 0, 0, 1, 0, 0); // nCr(psize, end_depth)

  legacy_cleanup();
  delete [] G_comb_trie_nodes;
}

// Trieの枝のある部分を集める
struct TrieNext{
  IndexType prime;
  int trie_count;
  PrimesTermTrie* next;
};

int g_trie_next_size = DEFAULT_TRIE_NEXT_SIZE;
static TrieNext *G_trie_next=NULL;
static int G_trie_next_count = 0;

// Trieの枝のある部分を集める実装
static int cmp_trie_next(const void *p1, const void *p2)
{
  const TrieNext *A = (const TrieNext*)p1;
  const TrieNext *B = (const TrieNext*)p2;

  if(A->prime < B->prime)
    return -1;
  if(A->prime > B->prime)
    return 1;

  if(A->trie_count < B->trie_count)
    return -1;

  if(A->trie_count > B->trie_count)
    return 1;

  return 0;
}

static void
main_loop_t13_aux(const int last, const int depth,
		   const int a_term_count, const int a_trie_count,
		   const BitmapType a_B1, const BitmapType a_B2)
{
  static uint64_t trie_skip_counter=0;// main_loop_t12_auxとだいたい同じ値になるが、ちょっと違う。
  static uint64_t comb_counter=0;

  /* H26.11.16
     素数の開始値を -n13 を付けると変。

     input:  ~/2n1/search/debug-data-20141116.txt
     -> 13以上の素数のみ含むデータ

     (AtanList-big は廃止した版、-t3 は現在の -t13)
     OK: ./AtanList-big -z3 -t3 -m 1000000
     NG: ./AtanList-big -z3 -t3 -n13 -m 1000000

     -> コードを記載したのが昔すぎてよく原因がわからない。
     -> 色々考えたが -n を指定した時点で読込データから捨てる。trieは無駄ループが少いので無害と判断。

     [ClaudeCode加筆] 2026/12/03 再調査
     -> 上記の NG の例は再現しない (-t0/-t2/-t3, -n5 と -n13 で出力が一致)。
     -> trie のキーは絶対番号で、-n 未満の素数を含む term は読込時に捨てる
        (pi2n1_index() が -1) ので、探索結果は正しい。
     -> 残っていたのは trie_skip_counter (進捗表示) の計算のずれだけで、修正済み。
  */

  /* main */
  if(depth >= G_start_depth && (a_B1 | a_B2)==0 && !RESTART_ON_PATH()) // [ClaudeCode加筆] 2026/12/06 --restart: 再開位置の途中は処理済み
    {
      comb_counter++;
      if(g_flag_progress_signal) // [ClaudeCode加筆] 2026/12/01 kill -USR2 PID を受けたときだけ表示
	{
	  g_flag_progress_signal = 0;
	  legacy_progress_primes(depth);
	  g_log << format(" comb_counter={}, trie_skip_counter={}, depth={}, term_count={}, trie_count={}, trie_next_count={}\n",
			 comb_counter, trie_skip_counter, depth, a_term_count, a_trie_count, G_trie_next_count);
	  g_log.flush();
	  exit_if_sigterm(); // [ClaudeCode加筆] 2026/12/06 kill PID のときは表示後に終了
	}
      legacy_emit(depth, a_term_count);
    }

  if (G_max_depth == depth) {
    return;
  }


  const int save_trie_next_count=G_trie_next_count;

  // trieの枝の事前収集
  {
    TrieNext *tn = G_trie_next + G_trie_next_count;
    int c=0;
    for(int i=0; i < a_trie_count ;i++)
      {
	PrimesTermTrie *np;
	if(i == 0)
	  np= g_primes_term_trie;
	else
	  np = G_comb_trie_nodes[i];

	if(np == NULL || np->node == NULL)
	  continue;

	map<int, PrimesTermTrie*>::const_iterator itr = np->node->begin();
	for(; itr != np->node->end(); itr++)
	  {
	    if(itr->first >= last)
	      {
		if(g_trie_next_size <= (G_trie_next_count+c))
		  {
		    // [ClaudeCode加筆] 2026/12/03 current size には表の大きさ (g_trie_next_size) を表示する
		    ERROR_EXIT(format("ERROR: Please increase the value of the -T argument. current size : {}\n", g_trie_next_size));
		  }
		tn[c].prime = itr->first;
		tn[c].trie_count = i;
		tn[c].next = itr->second;
		c++;
	      }
	  }
      }

    if(c==0)
      {
	// [ClaudeCode加筆] 2026/12/03 last は絶対番号、G_prime_count は -n 分を引いた個数なので
	// g_plist_offset を足してそろえる。(-n 指定時に進捗表示の値がずれていた)
	if(G_prime_count + g_plist_offset > last) // [ClaudeCode加筆] 負の値を足さない
	  trie_skip_counter+= (G_prime_count + g_plist_offset - last); // main_loop_t12_auxと出力がだいたい同じになるように。
	return;
      }

    qsort(G_trie_next+G_trie_next_count, c, sizeof(TrieNext), cmp_trie_next);

    tn[c].prime = -1;
    tn[c].next = NULL;
    c++;

    G_trie_next_count += c;
  }

  // main loop
  {
    TrieNext *tn = G_trie_next + save_trie_next_count;

    for (int i = tn->prime; tn->prime!=-1;i=tn->prime)
      {
	if(RESTART_SKIP(depth, i)) // [ClaudeCode加筆] 2026/12/06 --restart: 再開位置より前は飛ばす (i は絶対番号)
	  {
	    while(tn->prime == i)
	      tn++;
	    continue;
	  }
	BitmapType NUMTOP1 = 1; NUMTOP1<<= depth;
	BitmapType B1 = a_B1 + NUMTOP1; //bitmapの向きが以前と逆。
	BitmapType B2 = a_B2 + NUMTOP1;
	int term_count = a_term_count;
	int trie_count = a_trie_count;

	for(;tn->prime == i; trie_count++, tn++)
	  {
	    G_comb_trie_nodes[trie_count] = tn->next;

	    BitmapType b =G_bitmap_list[trie_count] = G_bitmap_list[tn->trie_count] + NUMTOP1;
	    vector<IndexType> *ap =G_comb_trie_nodes[trie_count]->atan_list;
	    if(ap != NULL && !legacy_add_terms(*ap, b, term_count, B1, B2, "Overflow : term_count"))
	      return;
	  }

	G_work_list[depth] = i;
	/* 再帰 */
	main_loop_t13_aux(i+1, depth + 1, term_count, trie_count, B1, B2);
      }
  }
  G_work_list[depth] = 0;
  G_trie_next_count= save_trie_next_count;
}

void
main_loop_t13 (int psize, int start_depth, int end_depth)
{
  /* [ClaudeCode加筆] 2026/12/03: G_prime_count は -n 分を引いた個数。trieのキーは絶対番号。 */
  const int leng = legacy_setup(psize, start_depth, end_depth);

  G_comb_trie_nodes = new PrimesTermTrie*[leng+1];
  for(int i = 0; i <= leng; i++)
    G_comb_trie_nodes[i] = NULL;

  G_trie_next = new TrieNext[g_trie_next_size+1];

  g_log << "# trie_next_size = " << g_trie_next_size << endl;

  main_loop_t13_aux(0, 0, 0, 1, 0, 0); // nCr(psize, end_depth)

  legacy_cleanup();
  delete [] G_comb_trie_nodes;
  delete [] G_trie_next;
}

