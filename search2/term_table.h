/*
  search2 : 素因数分解表から円周率の arctan 関係式 (Machin-like formula) を探索する
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  初版作成: 2026年12月18日 (JST)
  last updated : 2026年12月19日 (JST)

  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。

  項 (term) の表。項は arctan(u/x) 1個に対応し、x^2+u^2 の 4n+1 型素因数を持つ。

  ガウス整数で x+ui = (単数) * (1+i)^τ * Π π_s^{α(s)} と分解する。
  π_s は素数 p_s = a_s^2 + b_s^2 の素因子 a_s+b_si で、共役 a_s-b_si が割り切る場合は
  α(s) を負にする (符号付きの指数)。Σ c_n arctan(u_n/x_n) = kπ/4 となる必要十分条件は
  全ての s について Σ c_n α(s,n) = 0 である (「円周率の公式集」3.5 節の定理と同じ。
  https://www.pluto.ai.kyutech.ac.jp/~matumoto/dvi/pi.pdf)。

  項は素数の番号の列 (昇順) の辞書順に並べる。短い列が先 (接頭辞が等しければ
  長さの短い方が先)。こうすると、素数の列の trie の各ノードが項の連続した区間になり、
  trie を明示的に作らずに二分探索だけで子をたどれる。
*/
#ifndef SEARCH2_TERM_TABLE_H
#define SEARCH2_TERM_TABLE_H

#include "common.h"
#include "logger.h"
#include "prime_table.h"

#include <algorithm>
#include <atomic>
#include <vector>

struct InputStats
{
  uint64_t lines = 0;           // 読んだ行数
  uint64_t blank = 0;           // 空行と # で始まる行
  uint64_t kept = 0;            // 採用した項 (重複を除く前)
  uint64_t skip_small = 0;      // x/u < 2 (常に捨てる) [ClaudeCode加筆] 2026/12/19
  uint64_t skip_cost = 0;       // 項の評価値が -l の上限以上 [ClaudeCode加筆] 2026/12/19
  uint64_t skip_big = 0;        // max_prime を超える素因数を持つ
  uint64_t skip_missing = 0;    // 素数表に無い素因数を持つ
  uint64_t skip_many = 0;       // 異なる 4n+1 型素因数が depth 個より多い
  uint64_t skip_not_coprime = 0;// gcd(x,u) > 1
  uint64_t duplicates = 0;      // 同じ x/u が2回以上現れた
};

class TermTable
{
public:
  std::vector<u128> x, u;      // arctan(u/x)
  std::vector<uint64_t> off;   // 項 t の素数は pr[off[t] .. off[t+1]-1]
  std::vector<uint32_t> pr;    // 素数表の番号 (昇順)
  std::vector<int16_t> ex;     // 符号付きの指数
  size_t n = 0;

  uint32_t len(size_t t) const { return (uint32_t)(off[t + 1] - off[t]); }
  // trie の深さ L での key: 長さが L 以下なら -1 (そのノードで終わる項)
  int64_t key(size_t t, uint32_t L) const { return len(t) > L ? (int64_t)pr[off[t] + L] : -1; }
  // [lo,hi) は深さ L で key の昇順。key(t,L) >= k となる最初の t
  size_t lower_key(size_t lo, size_t hi, uint32_t L, int64_t k) const
  {
    while(lo < hi)
      {
        size_t m = lo + (hi - lo) / 2;
        if(key(m, L) < k)
          lo = m + 1;
        else
          hi = m;
      }
    return lo;
  }
  // lower_key と同じ。答えが lo に近いとき速い (指数探索してから二分探索)
  size_t lower_key_gallop(size_t lo, size_t hi, uint32_t L, int64_t k) const
  {
    size_t step = 1, b = lo;
    while(b < hi && key(b, L) < k)
      {
        lo = b + 1;
        b = lo + step;
        step *= 2;
      }
    return lower_key(lo, std::min(b, hi), L, k);
  }
};

// 素因数分解表を読む。エラーなら false を返し err にメッセージを入れる。
// [ClaudeCode加筆] 2026/12/19 x/u < 2 の項は常に捨てる。項の評価値 term_cost(x,u) が cost_limit 以上の項も捨てる
// (cost_limit は -l の値。指定が無ければ無限大)。
// [ClaudeCode加筆] 2026/12/19 abort (nullptr 可) が true になったら読み込みをやめて false を返す (err は空のまま)。
bool read_terms(FILE *fp, const char *name, const PrimeTable &pt, int depth, double cost_limit, TermTable &tt,
                InputStats &st, Logger &log, Message &err, const std::atomic<bool> *abort = nullptr);

// [ClaudeCode加筆] 2026/12/19 項 arctan(u/x) の評価値 5000*log(10)/log(x/u)
// (テイラー級数で1万桁を計算するのに必要な項数の目安。旧プログラムの評価値と同じ)
long double term_cost(u128 x, u128 u);

#endif
