/*
  search2 : 素因数分解表から円周率の arctan 関係式 (Machin-like formula) を探索する
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  初版作成: 2026年12月18日 (JST)
  last updated : 2026年12月19日 (JST)

  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。

  探索の本体。

  1. 4n+1 型素数の組み合わせ P (depth 個, 昇順) を深さ優先で作る。
  2. P の部分集合だけを素因数に持つ項を集める。
  3. 集めた項の符号付き指数ベクトルの「極小な一次従属な集合」(サーキット) のうち、
     項の素数を合わせると P 全体になるものを全て求める。サーキットの一次従属の
     係数 c_n が arctan 関係式 Σ c_n arctan(u_n/x_n) = kπ/4 の係数になる。
     (参考文献「円周率の公式集」https://www.pluto.ai.kyutech.ac.jp/~matumoto/dvi/pi.pdf の
     3.5 節の (4)〜(7) で、S+1 個以内の項の組み合わせを調べるのと同じ)

  サーキットは一意に P (その項の素数の和集合) に属すので、各関係式はちょうど1回出力される。
  P の各素数は、関係式の中の2個以上の項に現れる (1個だけだとその項の係数が0になる)。
  この条件を使って、組み合わせを作る途中で枝刈りする。
*/
#ifndef SEARCH2_SEARCH_H
#define SEARCH2_SEARCH_H

#include "common.h"
#include "logger.h"
#include "prime_table.h"
#include "term_table.h"

#include <atomic>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

// 子スレッドごとの集計 (親スレッドが進行ログのために読む)
struct SearchStats
{
  std::atomic<uint64_t> prefixes{0};  // 処理した JOB (組み合わせの先頭部分) の数
  std::atomic<uint64_t> states{0};    // 枝刈りの判定をした組み合わせ (途中の深さを含む)
  std::atomic<uint64_t> leaves{0};    // 全ての素数が2個以上の項に現れた (depth 個の) 組み合わせ
  std::atomic<uint64_t> circuits{0};  // 見つけた関係式 (k=0 を含む)
  std::atomic<uint64_t> formulas{0};  // 出力した関係式 (k>=1)
  std::atomic<uint64_t> zero{0};      // k=0 の関係式 (-z のときだけ出力する) [ClaudeCode加筆] 2026/12/19 -z を追加
  std::atomic<uint64_t> warnings{0};  // 計算上の警告 (オーバーフローなど)
  void add(std::atomic<uint64_t> &a, uint64_t v = 1) { a.store(a.load(std::memory_order_relaxed) + v, std::memory_order_relaxed); }
};

// 全スレッドで共有する読み出し専用のデータ
struct SearchShared
{
  const TermTable *tt = nullptr;
  const PrimeTable *pt = nullptr;
  int depth = 0;
  double cost_limit = HUGE_VAL; // [ClaudeCode加筆] 2026/12/19 -l: 評価値 (cost) がこれ以上の関係式は出力しない
  bool show_zero = false;       // [ClaudeCode加筆] 2026/12/19 -z: k=0 の関係式も出力する
  uint32_t np = 0;                                   // 素数の個数
  std::vector<std::pair<uint32_t, uint32_t>> singles; // (素数の番号, 素数1個だけの項の数), 昇順
  std::vector<uint32_t> single_cnt;                   // 素数の番号 -> 素数1個だけの項の数
  // 素数2個だけの項 {c, d}: pair_d[pair_off[c] .. pair_off[c+1]-1] が d (昇順), pair_cnt がその項の数
  std::vector<uint64_t> pair_off;
  std::vector<uint32_t> pair_d, pair_cnt;
  std::vector<uint32_t> max_pair;   // 素数の番号 c -> max_d (項 {c, d} の数)
  std::vector<uint64_t> root_start; // 素数の番号 q -> 最小の素数の番号が q 以上の最初の項
  void init(const TermTable &t, const PrimeTable &p, int d);
};

class Searcher
{
public:
  Searcher(const SearchShared &sh, SearchStats &st, FILE *out, Logger &log);

  typedef std::function<void(const uint32_t *, int)> EmitFunc;
  // 親スレッド用: 組み合わせの先頭部分 (JOB) を作るごとに emit(素数の番号の列, 長さ) を呼ぶ。
  // JOB の長さは emit_max。ただし長さ emit_min で最後の素数の番号が split_index 以上なら
  // そこで JOB にする (小さい素数で始まる重い部分だけ細かく分ける)。
  // [ClaudeCode加筆] 2026/12/19 start (素数の番号の列) が空でなければ、辞書順で start より前の JOB は作らない
  // (再スタート用)。start の接頭辞になっている JOB は作る (その JOB の一部は前回処理済みでも、抜けを作らないため)。
  void generate(int emit_min, int emit_max, uint32_t split_index, const EmitFunc &emit,
                const std::vector<uint32_t> &start = std::vector<uint32_t>());
  // 子スレッド用: 先頭 L 個が pre の組み合わせを全て調べる
  void run_prefix(const uint32_t *pre, int L);

private:
  struct Node
  {
    uint64_t lo, mid, hi; // 項の区間。[lo,mid) がこのノードで終わる項
    uint64_t gt;          // [gt,hi) が次の素数が最後の素数より大きい項 (pending)
    uint64_t p1, p2;      // [p1,hi) が最大の key の項, [p2,p1) が2番目の key の項 (p2==p1 なら無し)
    uint32_t L;           // 深さ (= 部分集合の要素数)
    uint32_t mask;        // 組み合わせの何番目の素数を含むか
  };

  const SearchShared &sh;
  const TermTable &tt;
  SearchStats &st;
  FILE *out;
  Logger &log;
  int S;
  std::vector<std::vector<Node>> nodes; // nodes[d]: 先頭 d 個の素数の部分集合に対応する trie のノード
  uint32_t pre[MAX_DEPTH + 1];
  int emit_min = 0, emit_max = 0;
  uint32_t split_index = 0;
  const EmitFunc *emit = nullptr;
  std::vector<uint32_t> gen_start; // [ClaudeCode加筆] 2026/12/19 generate() の start
  std::vector<std::vector<uint64_t>> ptrs, nxts;                    // dfs() の作業用 (深さごと)
  std::vector<std::vector<std::pair<uint32_t, uint64_t>>> cands;  // last_level() の作業用
  std::vector<std::pair<int64_t, uint64_t>> scratch; // evaluate() の作業用

  // 探索
  Node make_node(uint64_t lo, uint64_t hi, uint32_t L, uint32_t mask) const;
  void extend(int d, uint32_t p);
  bool evaluate(int d, uint32_t &U);
  void dfs(int d, uint32_t U);
  bool should_emit(int len) const;
  bool last_possible(int d, int64_t c);
  void last_level(int d, uint32_t U);
  void leaf();

  // サーキット (関係式) の探索
  std::vector<std::pair<uint64_t, uint32_t>> c_order; // leaf() の作業用
  std::vector<uint64_t> c_tid;    // 項の番号
  std::vector<uint32_t> c_mask;   // 項の素数 (組み合わせの何番目か)
  std::vector<int64_t> c_vec;     // 項の符号付き指数ベクトル (m x S)
  std::vector<uint64_t> c_vecm;   // 同じものを 2^61-1 を法として
  std::vector<uint32_t> c_suffix; // c_suffix[i] = c_mask[i..m-1] の OR
  std::vector<long double> c_cost; // 項の評価値 (-l のときだけ使う) [ClaudeCode加筆] 2026/12/19
  uint32_t c_all = 0;
  int c_m = 0;
  uint64_t c_rows[MAX_DEPTH + 1][MAX_DEPTH]; // 法 2^61-1 の基底 (行は追加するだけ)
  int c_piv[MAX_DEPTH + 1];
  int c_set[MAX_DEPTH + 2];
  std::string line;

  void cdfs(int start, int size, uint32_t c1, uint32_t c2, long double cost); // [ClaudeCode加筆] 2026/12/19 cost を追加
  void check_candidate(int size);
  void output_relation(const int *idx, const s128 *c, int m);
};

#endif
