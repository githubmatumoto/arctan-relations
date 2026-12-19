/*
  search2 : 素因数分解表から円周率の arctan 関係式 (Machin-like formula) を探索する
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  初版作成: 2026年12月18日 (JST)
  last updated : 2026年12月18日 (JST)

  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。
*/
#include "prime_table.h"
#include "common.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>

static uint64_t powmod_u64(uint64_t a, uint64_t e, uint64_t m)
{
  uint64_t r = 1 % m;
  a %= m;
  while(e)
    {
      if(e & 1)
        r = (uint64_t)((u128)r * a % m);
      a = (uint64_t)((u128)a * a % m);
      e >>= 1;
    }
  return r;
}

bool is_prime_u32(uint32_t n)
{
  if(n < 2)
    return false;
  for(uint32_t q : {2u, 3u, 5u, 7u, 11u, 13u, 61u})
    if(n % q == 0)
      return n == q;
  uint64_t d = n - 1;
  int s = 0;
  while((d & 1) == 0)
    {
      d >>= 1;
      s++;
    }
  for(uint64_t a : {2ull, 7ull, 61ull})
    {
      uint64_t x = powmod_u64(a, d, n);
      if(x == 1 || x == n - 1)
        continue;
      bool ok = false;
      for(int i = 1; i < s; i++)
        {
          x = (uint64_t)((u128)x * x % n);
          if(x == n - 1)
            {
              ok = true;
              break;
            }
        }
      if(!ok)
        return false;
    }
  return true;
}

// r = -a * b^{-1} mod p を求め、表を検査する
bool PrimeTable::finish(Message &err)
{
  for(PrimeInfo &e : v)
    {
      uint64_t p = e.p;
      uint64_t binv = powmod_u64(e.b, p - 2, p);
      uint64_t r = (p - (uint64_t)e.a % p) % p * binv % p;
      if((r * r + 1) % p != 0)
        {
          err.add("内部エラー: 素数表の r の計算に失敗: p=", "internal error: failed to compute r for p=")
            .add(std::to_string(p));
          return false;
        }
      e.r = (uint32_t)r;
    }
  return true;
}

bool PrimeTable::build_builtin(uint32_t a_max_prime, Message &err)
{
  max_prime = a_max_prime;
  source = "built-in";
  v.clear();
  for(uint32_t p = 5; p <= a_max_prime; p += 4)
    {
      if(!is_prime_u32(p))
        continue;
      PrimeInfo e{p, 0, 0, 0};
      for(uint32_t b = 1; 2 * b * b < p; b++)
        {
          uint32_t rest = p - b * b;
          uint32_t a = 1;
          while(a * a < rest)
            a++;
          if(a * a == rest)
            {
              e.a = a;
              e.b = b;
              break;
            }
        }
      if(e.a == 0)
        {
          err.add("内部エラー: 2つの平方数の和が見つかりません: p=", "internal error: two squares not found for p=")
            .add(std::to_string(p));
          return false;
        }
      v.push_back(e);
    }
  return finish(err);
}

bool PrimeTable::load_csv(const char *file, uint32_t a_max_prime, Message &err)
{
  max_prime = a_max_prime;
  source = file;
  v.clear();
  FILE *fp = fopen(file, "r");
  if(!fp)
    {
      err.add("素数表のファイルを開けません: ", "cannot open the prime table file: ").add(std::string(file) + ": " + strerror(errno));
      return false;
    }
  char line[256];
  uint64_t prev = 0;
  uint64_t lineno = 0;
  auto bad = [&](const char *ja, const char *en) {
    err.add("素数表の書式エラー (", "prime table format error (")
      .add(std::string(file) + ":" + std::to_string(lineno) + "): ")
      .add(ja, en);
    fclose(fp);
    return false;
  };
  while(fgets(line, sizeof line, fp))
    {
      lineno++;
      size_t n = strlen(line);
      if(n == sizeof line - 1 && line[n - 1] != '\n')
        return bad("行が長すぎます", "line too long");
      while(n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' ' || line[n - 1] == '\t'))
        line[--n] = 0;
      if(n == 0 || line[0] == '#')
        continue;
      unsigned long long p, a, b;
      int pos = 0;
      if(sscanf(line, "%llu,%llu,%llu%n", &p, &a, &b, &pos) != 3 || line[pos] != 0)
        return bad("「素数,a,b」の形式ではありません", "not in the form \"prime,a,b\"");
      if(p > 0xFFFFFFFFull)
        return bad("素数が 2^32-1 を超えています", "prime exceeds 2^32-1");
      if(p <= prev)
        return bad("素数が昇順ではありません", "primes are not in ascending order");
      prev = p;
      if(p > a_max_prime)
        break; // 昇順なので、これ以降は使わない
      if(p % 4 != 1)
        return bad("素数が 4n+1 型ではありません", "prime is not of the form 4n+1");
      if(a >= 65536 || a <= b || b == 0)
        return bad("a > b > 0 ではありません", "a > b > 0 does not hold");
      if(a * a + b * b != p)
        return bad("素数 = a^2+b^2 ではありません", "prime != a^2+b^2");
      if(!is_prime_u32((uint32_t)p))
        return bad("素数ではありません", "not a prime");
      v.push_back(PrimeInfo{(uint32_t)p, (uint32_t)a, (uint32_t)b, 0});
    }
  file_lines = lineno;
  if(ferror(fp))
    {
      err.add("素数表の読み込みエラー: ", "read error on the prime table: ").add(file);
      fclose(fp);
      return false;
    }
  fclose(fp);
  if(v.empty())
    {
      err.add("素数表に max_prime 以下の素数がありません: ", "the prime table has no prime <= max_prime: ").add(file);
      return false;
    }
  return finish(err);
}

int64_t PrimeTable::index_of(uint64_t p) const
{
  auto it = std::lower_bound(v.begin(), v.end(), p, [](const PrimeInfo &e, uint64_t q) { return e.p < q; });
  if(it == v.end() || it->p != p)
    return -1;
  return it - v.begin();
}
