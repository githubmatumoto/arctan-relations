/*
  License: GNU General Public License v2.0 or later
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  last updated : 2026年12月9日 (JST)
*/

#ifndef ATAN_LIST_H
#define ATAN_LIST_H

#if __cplusplus >=  202002L
#include <format>
#else
#error "C++20 or later is required."
#endif

#include <iostream>
#include <fstream> // [ClaudeCode加筆] 2026/12/19 g_log (out000.txt) 用
#include <string>
#include <algorithm>
#include <vector>
#include <utility>
#include <inttypes.h>
#include <map>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h> // [ClaudeCode加筆] exit/atoi/atof/strtoull 用に明示
#include <stdexcept> // [ClaudeCode加筆] ChunkVector::at の out_of_range 用 (2026/11/30)
#include <string.h>
#include <limits.h>
#include <math.h>
#include <time.h>
#include <unistd.h>

#include <signal.h>
#include <gmp.h>
#include <gmpxx.h>

// TODO: 大規模な機能改変があった場合は数字を手作業で更新する。
// TODO: AtanList.hの冒頭にあるlast updateは手作業で更新する。
// TODO: githubのmainにうつしたら1.00にする。
// 2026/12/9: (0.90beta):変数追加
// 2026/12/18: (0.91beta): ファイル名規則修正/再スタート時の挙動統一
#define ATAN_LIST_VERSION "0.91beta"

#ifndef UINT64_MAX
#define UINT64_MAX 18446744073709551615ull
#endif

#define ATAN_TERM_MEMORY_COMPLEX /* メモリけちる */
#define NON_INV_INTEGER_WEIGHT 1.5 /* 整数の逆数でない項のlogの評価値を増やす。 see cal_logatan() */

#ifdef  ATAN_TERM_MEMORY_COMPLEX
#define ATANTERM_ALLOCATE_SIZE 10000 /* 一回に請求するバッファサイズ */
#endif

// [ClaudeCode加筆] 2026/12/04 AtanList-big, AtanList-uint-big を廃止 (-p で大きな素数表を読めるため)。
// 以前の BIG_PLIST_TABLE のとき (big 版) の値 30000 に統一した (以前の AtanList, AtanList-uint は 10000)。
#define MAX_TERM_SIZE 30000 /* 3万 最終段階のterm の組み合わせ関数solve_combination
			       のバッファの大きさ. 2014/11/25, 1万から3万にふやす。*/

#define DEFAULT_MIN_X_OVER_U 2 /* see g_min_x_over_u */
#define DEFAULT_MAX_DEPTH 4 /* 組み合わせる素数の個数の最大値のデフォルト ([ClaudeCode加筆] 2026/12/01 「最小値」を修正) */
#define MAX_DEPTH 15 /* 多分最大 63ぐらい。要 solve_combination()のコード検証。一部staticにメモリ取るので極力小さく */
#define DEFAULT_MAX_PRIME_NUMBER 30 /* デフォルトの最大の素数 */
#define DEBUG 0

#define LINE_BUFFER_SIZE 10000 /* 素因数分解表を読み込む時のラインバッファ*/
#define MAX_PRIME_LIST_SIZE 100 /* 素因数の数がこれ以上だとエラーになる。 5*5*13 は3個と数える。*/

#define DEFAULT_TRIE_NEXT_SIZE 100000 /* -t13 (元の -t3) が使う内部表の大きさ。newで請求する量 */

extern "C" {
  // [ClaudeCode加筆] 2026/12/04 素数は最大 2^32-1 なので、素数の配列 a_prime_list を const int から const uint32_t に変更
  void pari_solver_init(void);
  int atan_solver0_64bit(const uint32_t a_prime_list[], int pl_size,
			const uint64_t a_term_list[], int tl_size);

  int atan_solver1_64bit(const uint32_t a_prime_list[], int pl_size,
			const uint64_t a_term_list[], int tl_size);


  int atan_solver0_str(const uint32_t a_prime_list[], int pl_size,
			const char*const a_term_list[], int tl_size);

  int atan_solver1_str(const uint32_t a_prime_list[], int pl_size,
			const char*const a_term_list[], int tl_size);

  int atan_solver2_str(const uint32_t a_prime_list[], int pl_size,
		       const char*const a_term_list[], const int8_t a_sign_list[], int tl_size);

  // 高速版(2026/11/27): 項ごとの値をPARI側でキャッシュする。 [ClaudeCode加筆]
  int atan_term_is_registered(int idx);
  void atan_term_register(int idx, const char *str);
  int atan_solver2_idx(const uint32_t a_prime_list[], int pl_size,
		       const int term_idx[], const int8_t a_sign_list[], int tl_size);

  extern int g_flag_zero;
  extern double g_non_inv_integer_weight;
}

using namespace std;

// [ClaudeCode加筆] 2026/12/04 uint64_t の値を gmpxx に渡すとき unsigned long に変換している (macOS 対応)。
// unsigned long が64ビットでない環境 (Windows など) では値が切り捨てられるので、コンパイル時に止める。
static_assert(sizeof(unsigned long) == sizeof(uint64_t), "unsigned long must be 64-bit");

// [ClaudeCode加筆] 2026/12/03 ERROR(internal) (プログラムの不具合) の2行目に出す、デバッグ用の発生場所。
// 形式: 「ERROR(internal): ファイル名:行数:関数名()」
// __FILE_NAME__ は gcc 12 以降の固有機能 (ディレクトリを除いたファイル名)。無ければ __FILE__ を使う。
#ifdef __FILE_NAME__
#define ERROR_INTERNAL_WHERE_FILE __FILE_NAME__
#else
#define ERROR_INTERNAL_WHERE_FILE __FILE__
#endif
#define ERROR_INTERNAL_WHERE() \
  (std::cerr << std::format("ERROR(internal): {}:{}:{}()\n", ERROR_INTERNAL_WHERE_FILE, __LINE__, __func__))
// [ClaudeCode加筆] 2026/12/08 内部エラー: 引数 (cerr << に続けて書く式) を表示し、発生場所を表示して終了する。
// 発生場所に呼び出し側の __LINE__, __func__ を使うためマクロにしている。
#define ERROR_INTERNAL_EXIT(...) \
  do { std::cerr << __VA_ARGS__; ERROR_INTERNAL_WHERE(); exit(1); } while(0)
// [ClaudeCode加筆] 2026/12/08 利用者向けのエラー: 引数 (cerr << に続けて書く式) を表示して終了する。
#define ERROR_EXIT(...) \
  do { std::cerr << __VA_ARGS__; exit(1); } while(0)

// [ClaudeCode加筆] 2026/12/06 PrimeIdxList の要素も素数そのものではなく、素数表 g_plist の番号 (インデックス)。
typedef vector<int> PrimeIdxList;

//メモリの後始末をしないクラスなので注意。
// コピーコンストラクタもないので、原則値を変更してはならない。
class AtanTerm
{
private:
  uint64_t x;//分母
  union
  {
    // x==0のときはgmpが入る. mpq_classにはatan(u/x)の場合逆数のx/uが入る
    // get_den()は実際は分母を得る関数だが、逆数のため、分子が返る。
    // get_num()は実際は分子を得る関数だが、逆数のため、分母が返る。
    //メモリ管理が行儀が悪い。
    mpq_class *g;
    // x!=0のときは整数型で分子が入る。
    uint64_t i;
  } u;
/*
  テイラー級数で1万桁計算するのに必要な項数。
*/
  double cost;
public:
#ifdef ENABLE_MULTITHREAD
  // [ClaudeCode加筆] 2026/12/08 AtanList_mt (-DENABLE_MULTITHREAD) では prime と sign を持たない (メモリ節約)。
  // prime と sign は -s2 の符号の表 (gen_sign_list()) にだけ使うので、AtanList_mt では -s2 を無効にした
  // (デフォルトは -s1)。calc_sign() と memalloc() も無い。
  AtanTerm(void)
    {
      x = 0;
      u.i = 0; // 問題ないと思うが暗黙にNULL==0を想定している。
      cost = -1;
    };
#elif defined(ATAN_TERM_MEMORY_COMPLEX)
  //メモリ管理が行儀が悪い。
  // [ClaudeCode加筆] 2026/12/06 prime は素数そのものではなく、素数表 g_plist の番号 (インデックス)。
  // 素数は g_plist[prime[k]] (uint32_t) で得る。2^32 未満の素数は約2億個 (< 2^31) なので番号は int32_t で足りる。
private: // [ClaudeCode加筆] 2026/12/08 prime と sign は private にして get_prime(), get_sign() で読む
  int32_t *prime;
  int8_t *sign; // [ClaudeCode加筆] 2026/12/08 sign[0] は要素数 n、sign[1]〜sign[n] が符号付きの指数
  static int32_t *prime_buffer;
  static unsigned pb_len;
  static int8_t *sign_buffer;
  static unsigned sb_len;
public:
  AtanTerm(void)
    {
      x = 0;
      u.i = 0; // 問題ないと思うが暗黙にNULL==0を想定している。
      sign = NULL;
      prime = NULL;
      cost = -1;
    };
private: // [ClaudeCode加筆] 2026/12/08 memalloc() は set_size() からだけ呼ぶので private にした
  void memalloc(unsigned sls)
  {
    {
      if(pb_len < sls)
	{
	  prime_buffer = new int32_t[ATANTERM_ALLOCATE_SIZE];
	  pb_len = ATANTERM_ALLOCATE_SIZE;
	}
      prime = prime_buffer;
      prime_buffer += sls;
      pb_len -= sls;
    }
    sls++; // at.signは先頭 (sign[0]) に要素数が入るので一つ長い。 [ClaudeCode加筆]
    {
      if(sb_len < sls)
	{
	  sign_buffer = new int8_t[ATANTERM_ALLOCATE_SIZE];
	  sb_len = ATANTERM_ALLOCATE_SIZE;
	}
      sign = sign_buffer;
      sign_buffer[0] = sls-1; // [ClaudeCode加筆] 2026/12/08 要素数
      sign_buffer += sls;
      sb_len -= sls;
    }
  }
#else
private: // [ClaudeCode加筆] 2026/12/08 prime と sign は private にして get_prime(), get_sign() で読む
  int32_t prime[MAX_DEPTH]; // [ClaudeCode加筆] 2026/12/06 素数表 g_plist の番号 (上の ATAN_TERM_MEMORY_COMPLEX 側のコメント参照)
  int8_t sign[MAX_DEPTH+1]; // [ClaudeCode加筆] 2026/12/08 sign[0] は要素数 n、sign[1]〜sign[n] が符号付きの指数
public:
  AtanTerm(void)
    {
      x = u.i = 0;
      for(int i = 0; i < MAX_DEPTH;i++){
	sign[i]=0;
	prime[i]=0;
      }
      sign[MAX_DEPTH]=0; // signは一つ長い。
      cost = -1;
    }
private: // [ClaudeCode加筆] 2026/12/08 memalloc() は set_size() からだけ呼ぶので private にした
  void memalloc(unsigned sls) { sign[0] = sls; } // [ClaudeCode加筆] 2026/12/08 要素数を入れる
#endif
#ifndef ENABLE_MULTITHREAD
public:
  // [ClaudeCode加筆] 2026/12/08 素数の個数 n を設定し、prime と sign の領域を確保する (memalloc() を呼ぶ)。
  // 書き込みは set_prime(), set_sign() で行う。n は MAX_DEPTH 以下 (固定長の配列の版の大きさ)。
  void set_size(unsigned n) // [ClaudeCode加筆]
  {
    if(n > MAX_DEPTH)
      ERROR_INTERNAL_EXIT("ERROR(internal): Out of range.\n");
    memalloc(n);
  }
  // [ClaudeCode加筆] 2026/12/08 k = 0〜n-1 番目の素数の番号と符号付きの指数を設定する。k が範囲外なら内部エラーで終了する。
  void set_prime(int k, int32_t p) { check_range(k); prime[k] = p; } // [ClaudeCode加筆]
  void set_sign(int k, int8_t s) { check_range(k); sign[k+1] = s; } // [ClaudeCode加筆]
  // [ClaudeCode加筆] 2026/12/08 素数の個数 n (sign[0]) と、k = 0〜n-1 番目の素数の番号 (素数表 g_plist の番号)
  // と符号付きの指数 (sign[k+1])。k が範囲外なら内部エラーで終了する。
  int get_size() const { return sign[0]; } // [ClaudeCode加筆]
  int32_t get_prime(int k) const { check_range(k); return prime[k]; } // [ClaudeCode加筆]
  int8_t get_sign(int k) const { check_range(k); return sign[k+1]; } // [ClaudeCode加筆]
private:
  void check_range(int k) const // [ClaudeCode加筆] 2026/12/08 get_prime(), get_sign() の引数の範囲の検査
  {
    if(k < 0 || k >= sign[0])
      ERROR_INTERNAL_EXIT("ERROR(internal): Out of range.\n");
  }
public:
#endif
  bool is_gmp() const{
    if(x != 0)
      return false;
    if(u.g == NULL)
      ERROR_INTERNAL_EXIT("ERROR(internal): maybe not initialized.\n");
    return true;
  }
  // 整数の逆数ならtrue.
  bool is_inverse_integer() const{
    if(x != 0)
      return u.i==1;
    if(u.g == NULL)
      ERROR_INTERNAL_EXIT("ERROR(internal): maybe not initialized.\n");
    // get_den()は分母を取る関数だが、u.gには逆数が入ってるので、
    // get_den()で分子が取れる。
    return(u.g->get_den() == 1);
  }

  void set_uint64(uint64_t a_x, uint64_t a_u)
  {
    if(x == 0 && u.g !=NULL)
      ERROR_INTERNAL_EXIT("ERROR(internal): maybe gmp initialized.\n");

    if(a_x == 0)
      ERROR_INTERNAL_EXIT("ERROR(internal): bad x.\n");
    if(a_u == 0)
      ERROR_INTERNAL_EXIT("ERROR(internal): bad u.\n");
    if( a_x < a_u)
      ERROR_INTERNAL_EXIT("ERROR(internal): x < u.\n");

    x = a_x;
    u.i = a_u;
  }

  uint64_t get_x(void) const
  {
    if(x == 0)
      ERROR_INTERNAL_EXIT((u.i != 0 ? "ERROR(internal): gmp stored.\n" : "ERROR(internal): maybe not initialized.\n"));
    return x;
  }
  uint64_t get_u(void) const
  {
    if(x == 0)
      ERROR_INTERNAL_EXIT((u.i != 0 ? "ERROR(internal): gmp stored.\n" : "ERROR(internal): maybe not initialized.\n"));
    return u.i;
  }
  const mpq_class& get_gmp(void)const
  {
    if(x != 0)
      ERROR_INTERNAL_EXIT("ERROR(internal): uint64 stored.\n");
    return *(u.g);
  }

  void set_gmp(const mpq_class &term){
    if(x != 0)
      ERROR_INTERNAL_EXIT("ERROR(internal): maybe uint64 initialized.\n");
    if(x == 0 && u.g != NULL)
      ERROR_INTERNAL_EXIT("ERROR(internal): maybe gmp initialized.\n");
    if(term < 1)
      ERROR_INTERNAL_EXIT("ERROR(internal): x < u.\n");
    x=0;
    u.g = new mpq_class(term);
  }

  void to_str(char *str, int str_len)const{
    str[0] = '\0';
    if(is_gmp()){
      const mpq_class &q = get_gmp();
      int ret = gmp_snprintf(str, str_len, "%Qd", q.get_mpq_t());
      if(ret >= (str_len-1))
	ERROR_INTERNAL_EXIT("ERROR(internal): convert error(gmp).\n");
    } else {
      if(get_u() == 1) // [ClaudeCode加筆] gmp の "%Qd" と同じく分母1は "x" と出力する
	snprintf(str, str_len, "%" PRIu64, get_x());
      else // [ClaudeCode加筆]
      snprintf(str, str_len, "%" PRIu64 "/%" PRIu64,get_x(),get_u());
      if(str[0] == '\0')
	ERROR_INTERNAL_EXIT("ERROR(internal): convert error(uint64).\n");
    }
  }
/*
  テイラー級数で1万桁計算するのに必要な項数。
*/
  void calc_cost(void);
  double get_cost (void)const {
    if(cost < 0.0)
      ERROR_INTERNAL_EXIT("ERROR(internal): maybe uninitialized.\n");
    return cost;
  }
#ifndef ENABLE_MULTITHREAD // [ClaudeCode加筆] 2026/12/08 AtanList_mt では prime と sign が無い (-s2 は無効)
  void calc_sign(const PrimeIdxList &prime_l, const PrimeIdxList &expo_l);
#endif


};

typedef int IndexType; // vectorのインデックス
/* [ClaudeCode加筆] (2026/11/30 メモリ節約4)
  2^CHUNK_BITS 個ずつのブロックで確保する配列。vector と違い、伸ばすときに既存要素の
  コピー(旧領域+新領域の一時的な倍増)が起きず、余分な容量も最大1ブロック。
  g_atan_terms で使う操作 (push_back, size, operator[], at) だけを持つ。
  要素は確保後に移動しないので、要素への参照・ポインタは push_back 後も有効。
*/
template <class T, int CHUNK_BITS = 16>
class ChunkVector
{
  vector<T*> chunks; // [ClaudeCode加筆]
  size_t n;          // [ClaudeCode加筆] 要素数
  static const size_t CHUNK = (size_t)1 << CHUNK_BITS; // [ClaudeCode加筆]
  ChunkVector(const ChunkVector &); // コピー禁止 [ClaudeCode加筆]
  ChunkVector &operator=(const ChunkVector &); // [ClaudeCode加筆]
 public:
  ChunkVector(void) : n(0) {}
  ~ChunkVector(void)
  {
    for(size_t i = 0; i < chunks.size(); i++)
      delete [] chunks[i];
  }
  size_t size(void) const { return n; }
  void push_back(const T &v)
  {
    if((n >> CHUNK_BITS) >= chunks.size())
      chunks.push_back(new T[CHUNK]);
    chunks[n >> CHUNK_BITS][n & (CHUNK - 1)] = v;
    n++;
  }
  T &operator[](size_t i) { return chunks[i >> CHUNK_BITS][i & (CHUNK - 1)]; }
  const T &operator[](size_t i) const { return chunks[i >> CHUNK_BITS][i & (CHUNK - 1)]; }
  T &at(size_t i)
  {
    if(i >= n)
      throw out_of_range("ChunkVector::at"); // vector::at と同じく例外 [ClaudeCode加筆]
    return (*this)[i];
  }
  const T &at(size_t i) const
  {
    if(i >= n)
      throw out_of_range("ChunkVector::at"); // [ClaudeCode加筆]
    return (*this)[i];
  }
};

typedef ChunkVector<AtanTerm> AtanTermList; // [ClaudeCode加筆]
extern AtanTermList g_atan_terms;


/* 素数の組み合わせに対応する atan(u/x)のリスト */
typedef map<PrimeIdxList, vector<IndexType> > PrimesTermMap;
extern PrimesTermMap g_primes_term_map;

/* 2n1の素数の個数関数π(x), 5は0番目の素数, 13は1番目の素数,,,,,  g_plistの逆。
   [ClaudeCode加筆] 2026/12/03 AtanListInp.cc の pi2n1_index() (g_plist の二分探索) で求める。*/

class PrimesTermTrie
{
 public:
  vector<IndexType> *atan_list;
  map<int, PrimesTermTrie*> *node;

  PrimesTermTrie(void) {node = NULL; atan_list = NULL; }
  ~PrimesTermTrie(void){
    if(node != NULL)
      {
	map<int, PrimesTermTrie*>::iterator itr = node->begin();
	for(; itr != node->end(); itr++)
	  {
	    delete itr->second;
	  }
	delete node;
      }

    if(atan_list != NULL) delete atan_list;
  };

  void insert(const PrimeIdxList &f, IndexType num)
  {
    PrimesTermTrie* n = this;
    PrimeIdxList::const_iterator itr = f.begin();
    for(; itr != f.end(); itr++)
      {
	if(n->node == NULL)
	  n->node = new map<int, PrimesTermTrie*>;
	else
	  {
	    map<int, PrimesTermTrie*>::iterator itr2 = n->node->find(*itr);
	    if(itr2 != n->node->end())
	      {
		n = itr2->second;
		continue;
	      }
	  }
	PrimesTermTrie* nn = new PrimesTermTrie;
	n->node->insert(pair<int, PrimesTermTrie*>(*itr, nn));
	n = nn;
      }
    if(n->atan_list == NULL)
      n->atan_list = new vector<IndexType>;
    n->atan_list->push_back(num);
  }

  PrimesTermTrie *find1(IndexType num)//素数numを含む枝があるか調べる。
    {
      PrimesTermTrie* n = this;
      if(n->node == NULL)
	return NULL;

      map<int, PrimesTermTrie*>::iterator itr2 = n->node->find(num);
      if(itr2 == n->node->end())
	{
	  return NULL;
	}
      return itr2->second;
    };
};
extern PrimesTermTrie *g_primes_term_trie;

/* [ClaudeCode加筆] (2026/11/30 メモリ節約3)
  -t0 用のコンパクトなtrie。以前の PrimesTermTrie(g_subset_trie), g_term_primes, g_terms_of_prime,
  leaf_count と同じ情報を、読み込み後に作る配列で持つ。
  - 読み込み中は add_term() で各termの素数インデックス列(昇順)を貯めるだけ。
  - build() でtrieを作る。ノード番号は深さ順(同じ深さでは素数列の辞書順)で、根は0。
      ノードnの子     : ノード番号 [child_begin[n], child_begin[n+1]) (素数の昇順)
      ノードnのterm   : term_list[term_begin[n] .. term_begin[n+1]) (ux_indexの昇順)
  - prune_build_leaf_count() (AtanListOut.cc) で leaf_count に相当する
      ノードnの leaf  : leaf_list[leaf_begin[n] .. leaf_begin[n+1]) = (子の素数, その子の有効term数)
    を作る (有効term数が0の子は含めない)。
*/
class SubsetTrie
{
 public:
  typedef uint32_t NodeId; // [ClaudeCode加筆]
  static const NodeId NONE = UINT32_MAX; // [ClaudeCode加筆]

  // termの素数インデックス列: ux_index t の素数は term_primes_pool[term_primes_off[t] .. term_primes_off[t]+term_primes_len[t]) [ClaudeCode加筆]
  // (2026/11/30 メモリ節約4) ChunkVector で持つ。1つのtermの素数列がブロックをまたがないよう、
  // ブロック境界の手前の余りは使わない(-1で埋める)。 [ClaudeCode加筆]
  ChunkVector<uint32_t> term_primes_off;
  ChunkVector<uint8_t> term_primes_len;
  ChunkVector<int> term_primes_pool;
  // 素数インデックス p を含むterm: prime_terms_list[prime_terms_off[p] .. prime_terms_off[p+1]) (ux_indexの昇順) [ClaudeCode加筆]
  vector<uint32_t> prime_terms_off;
  vector<IndexType> prime_terms_list;
  // ノード [ClaudeCode加筆]
  vector<int> node_prime;      // ノードの素数インデックス(根は -1)
  vector<NodeId> child_begin;  // 大きさ ノード数+1
  vector<uint32_t> term_begin; // 大きさ ノード数+1
  vector<IndexType> term_list;
  vector<uint32_t> leaf_begin; // 大きさ ノード数+1 (prune_build_leaf_count()後)
  vector<pair<int,int> > leaf_list;

  SubsetTrie(void) {} // [ClaudeCode加筆]

  size_t term_size(void) const { return term_primes_off.size(); } // [ClaudeCode加筆] ux_index の上限+1
  size_t node_size(void) const { return node_prime.size(); } // [ClaudeCode加筆]
  size_t prime_size(void) const { return prime_terms_off.size() - 1; } // [ClaudeCode加筆] 素数インデックスの上限+1

  // termの素数列の先頭と長さ [ClaudeCode加筆]
  const int *term_primes(IndexType t, int &len) const
  {
    len = term_primes_len[t];
    if(len == 0)
      return NULL;
    return &term_primes_pool[term_primes_off[t]];
  }

  // ux_index t のterm(素数インデックス列 pl, 昇順)を登録。t は 1,2,3,... の順に呼ばれる [ClaudeCode加筆]
  void add_term(IndexType t, const PrimeIdxList &pl)
  {
    while(term_primes_off.size() < (size_t)t) // 登録されないux_index(0番のダミー)は空 [ClaudeCode加筆]
      {
	term_primes_off.push_back(term_primes_pool.size());
	term_primes_len.push_back(0);
      }
    if(pl.size() > 255) // term_primes_len は uint8_t [ClaudeCode加筆]
      {
	ERROR_INTERNAL_EXIT("ERROR(internal): SubsetTrie too long term.\n");
      }
    // ブロック(2^16)をまたぐなら次のブロックの先頭から [ClaudeCode加筆]
    size_t pos = term_primes_pool.size();
    size_t start = pos; // [ClaudeCode加筆] 2026/12/04 この term の素数列を置く位置
    if(pl.size() > 0 && (pos >> 16) != ((pos + pl.size() - 1) >> 16))
      start = (pos + 0xffff) & ~(size_t)0xffff;
    // [ClaudeCode加筆] 2026/12/04 term_primes_off は uint32_t。以前は追加した後に検査していたので、検査の前に
    // 2^32 以上の値が term_primes_off に入る (上位が切り捨てられる) ことがあった (使う前に終了するので実害はない)。
    // 追加する前に、終わりの位置で検査するようにした (しきい値は以前と同じ)。
    if(start + pl.size() >= (size_t)UINT32_MAX)
      ERROR_INTERNAL_EXIT("ERROR(internal): SubsetTrie overflow (tp_pool).\n");
    while(term_primes_pool.size() < start)
      term_primes_pool.push_back(-1);
    term_primes_off.push_back(term_primes_pool.size());
    term_primes_len.push_back(pl.size());
    for(size_t i = 0; i < pl.size(); i++)
      term_primes_pool.push_back(pl[i]);
  }

  // 子のうち素数インデックスが p のもの。無ければ NONE [ClaudeCode加筆]
  NodeId find_child(NodeId n, int p) const
  {
    NodeId lo = child_begin[n], hi = child_begin[n+1];
    while(lo < hi)
      {
	NodeId mid = lo + (hi - lo) / 2;
	if(node_prime[mid] < p)
	  lo = mid + 1;
	else
	  hi = mid;
      }
    if(lo < child_begin[n+1] && node_prime[lo] == p)
      return lo;
    return NONE;
  }
  bool has_child(NodeId n) const { return child_begin[n] != child_begin[n+1]; } // [ClaudeCode加筆]

  // 読み込み後に呼ぶ [ClaudeCode加筆]
  void build(void)
  {
    size_t nt = term_size();
    // 素数 -> term [ClaudeCode加筆]
    int np = 0;
    size_t total = 0; // 素数列の長さの合計 [ClaudeCode加筆]
    for(size_t t = 1; t < nt; t++)
      for(uint32_t k = term_primes_off[t]; k < term_primes_off[t] + term_primes_len[t]; k++)
	{
	  if(term_primes_pool[k] + 1 > np)
	    np = term_primes_pool[k] + 1;
	  total++;
	}
    prime_terms_off.assign(np + 1, 0);
    for(size_t t = 1; t < nt; t++)
      for(uint32_t k = term_primes_off[t]; k < term_primes_off[t] + term_primes_len[t]; k++)
	prime_terms_off[term_primes_pool[k] + 1]++;
    for(int p = 0; p < np; p++)
      prime_terms_off[p + 1] += prime_terms_off[p];
    prime_terms_list.resize(total);
    {
      vector<uint32_t> cur(prime_terms_off.begin(), prime_terms_off.end() - 1);
      for(size_t t = 1; t < nt; t++)
	for(uint32_t k = term_primes_off[t]; k < term_primes_off[t] + term_primes_len[t]; k++)
	  prime_terms_list[cur[term_primes_pool[k]]++] = t;
    }

    /* [ClaudeCode加筆] 2026/12/03 高速化
       以前は全termを素数列の辞書順に比較ソート (std::sort) してから、段ごとに全termを走査していた。
       比較や走査のたびに ChunkVector を通して離れた場所を読むので遅かった
       (3k-all-10m-e10-un3 の先頭1000万行で約11秒)。
       今は段 L ごとに、L番目の素数をキーにして並べる。ノード番号の付け方 (深さ順、同じ深さでは
       素数列の辞書順 = (親のノード番号, 素数) の順) と、各配列の内容は以前と同じ。
       作業用の配列 (どれも長さL以上のtermの数、同じ並び):
         ord[k] : term番号。段Lのノード番号順 (= (親, L番目の素数) の順、同じノードの中は term番号順)。
         nd[k]  : ord[k] の段L-1のノード (親)。ノードを作った後は段Lのノードに書き換える。
         key[k] : ord[k] のL番目の素数。
         fin[k] : ord[k] の長さがちょうどL (段Lのノードで終わる) なら1。
       - 段1: 1番目の素数で計数ソートする (termを番号順に読むのでメモリを順に読む)。
       - 段L (L>=2): 段L-1 の並びから fin の要素を除くと、親 (nd) の順に並んでいる。
         親が同じ範囲の中だけを (L番目の素数, term番号) でソートすればよい。
       - ノードは並びの順に作る。(親, 素数) が変わったら新しいノード。
         term_list には、ノードを作る順に、そのノードで終わるterm (fin) を追加する。
         ノード番号順・同じノードの中は term番号順になるので、以前と同じ内容になる。
       - child_begin は、ノードを作りながら親の最初の子を記録し、子の無いノードは後ろから埋める。
       以前の tn (term -> ノード)、parent 配列、lower_bound は不要になった。 */
    node_prime.assign(1, -1);
    child_begin.assign(1, (NodeId)NONE); // [ClaudeCode加筆] (NodeId) で値を渡す (NONE は宣言だけなので参照で渡せない)
    term_list.clear();
    term_list.reserve(nt > 0 ? nt - 1 : 0);
    term_begin.assign(1, 0);
    int maxlen = 0; // [ClaudeCode加筆] termの素数列の長さの最大値
    for(size_t t = 1; t < nt; t++)
      {
	if(term_primes_len[t] > maxlen)
	  maxlen = term_primes_len[t];
	if(term_primes_len[t] == 0) // 素数を持たないtermは根のterm [ClaudeCode加筆]
	  term_list.push_back(t);
      }

    vector<IndexType> ord; // [ClaudeCode加筆] (上のコメント参照)
    vector<NodeId> nd;     // [ClaudeCode加筆]
    vector<int> key;       // [ClaudeCode加筆]
    vector<uint8_t> fin;   // [ClaudeCode加筆]
    struct GrpEnt { int key; IndexType t; uint8_t fin; // [ClaudeCode加筆] 親が同じ範囲のソート用
      bool operator<(const GrpEnt &o) const { return key != o.key ? key < o.key : t < o.t; } };
    vector<GrpEnt> grp; // [ClaudeCode加筆]
    NodeId level_begin = 0, level_end = 1;
    for(int L = 1; L <= maxlen; L++)
      {
	if(L == 1)
	  {
	    // 段1: 1番目の素数で計数ソート (同じ素数の中は term番号順)。親はすべて根 [ClaudeCode加筆]
	    vector<size_t> cnt(np + 1, 0);
	    size_t m = 0;
	    for(size_t t = 1; t < nt; t++)
	      if(term_primes_len[t] >= 1)
		{
		  cnt[term_primes_pool[term_primes_off[t]] + 1]++;
		  m++;
		}
	    for(int p = 0; p < np; p++)
	      cnt[p + 1] += cnt[p];
	    ord.resize(m);
	    key.resize(m);
	    fin.resize(m);
	    nd.assign(m, 0);
	    for(size_t t = 1; t < nt; t++)
	      if(term_primes_len[t] >= 1)
		{
		  int p = term_primes_pool[term_primes_off[t]];
		  size_t k = cnt[p]++;
		  ord[k] = t;
		  key[k] = p;
		  fin[k] = (term_primes_len[t] == 1);
		}
	  }
	else
	  {
	    // 段L: 段L-1 で終わったtermを除き (順番は保つ)、L番目の素数を読む [ClaudeCode加筆]
	    size_t m = 0;
	    for(size_t k = 0; k < ord.size(); k++)
	      if(!fin[k])
		{
		  IndexType t = ord[k];
		  ord[m] = t;
		  nd[m] = nd[k];
		  key[m] = term_primes_pool[term_primes_off[t] + L - 1];
		  fin[m] = (term_primes_len[t] == L);
		  m++;
		}
	    ord.resize(m);
	    nd.resize(m);
	    key.resize(m);
	    fin.resize(m);
	    // 親が同じ範囲を (L番目の素数, term番号) でソート [ClaudeCode加筆]
	    for(size_t a = 0; a < m; )
	      {
		size_t b = a + 1;
		while(b < m && nd[b] == nd[a])
		  b++;
		if(b - a > 1)
		  {
		    grp.resize(b - a);
		    for(size_t k = a; k < b; k++)
		      {
			grp[k - a].key = key[k];
			grp[k - a].t = ord[k];
			grp[k - a].fin = fin[k];
		      }
		    sort(grp.begin(), grp.end());
		    for(size_t k = a; k < b; k++)
		      {
			key[k] = grp[k - a].key;
			ord[k] = grp[k - a].t;
			fin[k] = grp[k - a].fin;
		      }
		  }
		a = b;
	      }
	  }

	// 並びの順にノードを作る。(親, 素数) が変わったら新しいノード [ClaudeCode加筆]
	NodeId prev_parent = NONE;
	int prev_prime = -1;
	for(size_t k = 0; k < ord.size(); k++)
	  {
	    NodeId par = nd[k];
	    int p = key[k];
	    if(par != prev_parent || p != prev_prime)
	      {
		if(node_prime.size() >= (size_t)UINT32_MAX - 1)
		  ERROR_INTERNAL_EXIT("ERROR(internal): SubsetTrie overflow (node).\n");
		if(par != prev_parent)
		  child_begin[par] = node_prime.size(); // 親 par の最初の子 [ClaudeCode加筆]
		term_begin.push_back(term_list.size()); // 前のノードのtermの終わり = このノードの始め [ClaudeCode加筆]
		node_prime.push_back(p);
		child_begin.push_back((NodeId)NONE); // [ClaudeCode加筆] 上と同じ理由で値を渡す
		prev_parent = par;
		prev_prime = p;
	      }
	    nd[k] = node_prime.size() - 1;
	    if(fin[k])
	      term_list.push_back(ord[k]); // このノードで終わるterm [ClaudeCode加筆]
	  }
	// 子の無い親は、次のノードの child_begin (無ければ次の段の終わり) にする [ClaudeCode加筆]
	{
	  NodeId next = node_prime.size();
	  for(NodeId n = level_end; n-- > level_begin; )
	    {
	      if(child_begin[n] == NONE)
		child_begin[n] = next;
	      next = child_begin[n];
	    }
	}
	level_begin = level_end;
	level_end = node_prime.size();
      }
    // 最後の段のノードには子が無い [ClaudeCode加筆]
    for(NodeId n = level_begin; n < level_end; n++)
      child_begin[n] = level_end;
    child_begin.push_back(node_prime.size()); // 番兵 [ClaudeCode加筆]
    term_begin.push_back(term_list.size());   // 番兵 [ClaudeCode加筆]
    // 作業用の領域を解放 [ClaudeCode加筆]
    vector<IndexType>().swap(ord);
    vector<NodeId>().swap(nd);
    vector<int>().swap(key);
    vector<uint8_t>().swap(fin);
    vector<GrpEnt>().swap(grp);
  }
};
// -t0/-t2/-t3 の solve_combination() と枝刈り用 (2026/11/27追加)。 [ClaudeCode加筆]
// -t0/-t2/-t3 では g_primes_term_map は作らず、こちらだけを使う (2026/11/30)。 [ClaudeCode加筆]
extern SubsetTrie *g_subset_trie;
extern int g_search_mode;

extern int g_trie_next_size;
/*
  cout 関連関数
*/

static inline ostream &operator << (ostream &s, const PrimeIdxList &o)
{
  PrimeIdxList::const_iterator niter = o.begin();
  for(; niter != o.end(); niter++)
    {
      s << *niter << ",";
    }
  return s;
}

static inline ostream &operator << (ostream &s, const AtanTerm &o)
{
  if(o.is_gmp()){
    s << o.get_gmp();
  } else if(o.is_inverse_integer())
    s << o.get_x();
  else
    s << o.get_x() << "/" << o.get_u();
  return s;
}


extern void read_term_table(PrimesTermMap &mr, PrimesTermTrie *tr, int end_depth, int psize);
extern void main_loop (int psize, int start_depth, int end_depth);
extern void main_loop_t1 (int psize, int start_depth, int end_depth);
extern void main_loop_t2 (int psize, int start_depth, int end_depth); // [ClaudeCode加筆] 2026/12/07 -t2
extern void main_loop_t3 (int psize, int start_depth, int end_depth); // [ClaudeCode加筆] 2026/12/07 -t3
extern void main_loop_t12 (int psize, int start_depth, int end_depth);
extern void main_loop_t13 (int psize, int start_depth, int end_depth);

extern int g_solver_select;
extern double g_cost_limit;
extern double g_term_cost_limit;
//atan(u/x)の最大のu。超える場合は捨てる。(2025/6/12仕様変更)
// 0の場合は検査しない。
extern uint64_t g_max_u;
extern int g_min_x_over_u;

// [ClaudeCode加筆] 2026/12/04 素数表を -p (--prime-table) のファイルから読めるようにしたため、配列からポインタに変更。
// 素数は最大 2^32-1 なので uint32_t。表は AtanListInp.cc の use_builtin_prime_table() / load_prime_table() が作る。
extern const uint32_t *g_plist;
extern int g_plist_total; // [ClaudeCode加筆] 2026/12/04 素数表の素数の個数
void use_builtin_prime_table(void); // [ClaudeCode加筆] 2026/12/04 組み込みの表 (64k) を使う
void load_prime_table(const char *file); // [ClaudeCode加筆] 2026/12/04 CSV「素数,a,b」のファイルから読む
extern int g_plist_offset;
extern int g_plist_size; // [ClaudeCode加筆] 2026/12/03 -m で決まる g_plist の使用範囲の終わり (g_plist[g_plist_offset .. g_plist_size-1] を使う)


#ifdef ENABLE_MULTITHREAD
/* [ClaudeCode加筆] 2026/12/07 --threads (AtanList_mt のみ。-DENABLE_MULTITHREAD でコンパイル)
  -t0 の組み合わせの生成を、子スレッドで並列に行う。詳しくは AtanListOut.cc の main_loop_mt() を参照。
  MT_TLS: スレッドごとに持つ変数に付ける (thread_local)。AtanList では何も付かない。
*/
#define MT_TLS thread_local
#define MT_MAX_THREADS 999         // --threads の最大値 (子スレッドのファイル名の番号は3桁)
extern int g_mt_threads;            // --threads の値 (2 以上で子スレッドを使う)
bool sigterm_received(void);    // kill PID (SIGTERM) を受けたか
#else
#define MT_TLS
#endif

/* [ClaudeCode加筆] 2026/12/19 出力ファイル (-o は廃止。カレントディレクトリに作る)
  out000.txt: ログ (ヘッダ、progress 行、#EOF 行、最後に exit status 行)。コメントは常に "#"。
  out001.dat: 結果。AtanList と AtanList_mt の --threads 1 は out001.dat だけ (AtanList の --stdout では標準出力)。
  AtanList_mt の --threads 2 以上は、子スレッド n の結果を outNNN.dat (NNN は3桁の n) に書く。
  結果のファイルのコメントは g_comment_prefix ("#"、-g のときは "\\")。
*/
#define LOG_FILE_NAME "out000.txt"
constexpr int EXIT_INTERRUPTED = 3; // kill PID / Ctrl-C で中断したときの終了コード
string out_file_name(int id);  // 0: "out000.txt", 1 以上: "outNNN.dat"
extern std::ofstream g_log;    // out000.txt
extern bool g_output_append;   // -r で再開する: 結果のファイルに追記する (AtanList_mt の子スレッドのファイルも)

extern MT_TLS uint64_t g_atan_solve_call_count; // [ClaudeCode加筆] 2026/12/07 AtanList_mt ではスレッドごと

// [ClaudeCode加筆] 2026/12/01 kill -USR2 PID でprogress行を1回表示する (標準では表示しない)
extern sig_atomic_t volatile g_flag_progress_signal;
// [ClaudeCode加筆] 2026/12/06 kill PID (SIGTERM) を受けていれば終了する。progress 行を表示した後に呼ぶ
// 2026/12/19 Ctrl-C (SIGINT) も同じ。終了コードは EXIT_INTERRUPTED
void exit_if_sigterm(void);

#ifdef ENABLE_RESTART
/* [ClaudeCode加筆] 2026/12/06 --restart (AtanList_re のみ。-DENABLE_RESTART でコンパイル)
  progress 行の primes= の素数の並び P から探索を再開する。組み合わせは辞書順に作るので、
  P より前の組み合わせを飛ばし、P 自身から探索する (P は progress 行を表示した時点では未処理)。
  g_restart_list: P の素数の番号 (素数表 g_plist の番号)。
  g_restart_active: まだ P に達していない (P の先頭部分をたどっている) 間 true。
  深さ d で番号 v を選ぶとき、v < P[d] は飛ばす。v > P[d] なら P を過ぎたので false にする。
  v == P[d] で P の最後なら P 自身なので false にする (P から探索)。
  -t1/-t2/-t3 は途中の深さでも出力するが、P の先頭部分 (P より前に処理済み) は出力しない (RESTART_ON_PATH)。
*/
extern vector<int> g_restart_list;
extern bool g_restart_active;
static inline bool restart_skip(int d, int v)
{
  if(v < g_restart_list[d])
    return true;
  if(v > g_restart_list[d] || d + 1 == (int)g_restart_list.size())
    g_restart_active = false;
  return false;
}
#define RESTART_ON_PATH() (g_restart_active)
#define RESTART_SKIP(d, v) (g_restart_active && restart_skip((d), (v)))
#else
#define RESTART_ON_PATH() (false)
#define RESTART_SKIP(d, v) (false)
#endif

//add 2025/6/5, pari/gpのオフロード
// pari/gpを呼び出さずに、coutに吐き出す。
extern  bool g_pari_gp_offload;
extern bool g_exclude235; // [ClaudeCode加筆] 2026/12/06 --exclude235
extern const char *g_comment_prefix; // [ClaudeCode加筆] stdoutのコメント行の先頭 ("#" または -g のとき "\\\\")

#endif // ATAN_LIST_H
//EOF
