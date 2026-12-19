/*
  search2 : 素因数分解表から円周率の arctan 関係式 (Machin-like formula) を探索する
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  初版作成: 2026年12月18日 (JST)
  last updated : 2026年12月18日 (JST)

  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。

  4n+1 型素数の表。
  素数 p = a^2 + b^2 に対し、ガウス整数 a+bi を法として i ≡ r (mod a+bi) となる r を持つ。
  (a+bi) が x+ui を割り切る <=> x + u*r ≡ 0 (mod p)
  (a-bi) が x+ui を割り切る <=> x - u*r ≡ 0 (mod p)
*/
#ifndef SEARCH2_PRIME_TABLE_H
#define SEARCH2_PRIME_TABLE_H

#include "common.h"

#include <cstdint>
#include <string>
#include <vector>

struct PrimeInfo
{
  uint32_t p;    // 素数 (4n+1 型)
  uint32_t a, b; // p = a^2 + b^2, a > b > 0
  uint32_t r;    // r^2 ≡ -1 (mod p), a + b*r ≡ 0 (mod p)
};

class PrimeTable
{
public:
  std::vector<PrimeInfo> v; // 昇順。max_prime 以下のものだけを持つ
  std::string source;       // "built-in" またはファイル名
  uint32_t max_prime = 0;   // 引数の max_prime
  uint64_t file_lines = 0;  // ファイルから読んだ行数 (max_prime を超えた所で読むのをやめる)

  // 組み込みの表を作る (max_prime <= 65521)
  bool build_builtin(uint32_t max_prime, Message &err);
  // CSV (1行に「素数,a,b」) を読む。max_prime 以下の素数だけを使う。
  bool load_csv(const char *file, uint32_t max_prime, Message &err);
  // 素数 p の表の番号。無ければ -1。
  int64_t index_of(uint64_t p) const;
  size_t size() const { return v.size(); }

private:
  bool finish(Message &err);
};

// 決定的 Miller-Rabin (n < 2^32)
bool is_prime_u32(uint32_t n);

#endif
