/*
  search2 : 素因数分解表から円周率の arctan 関係式 (Machin-like formula) を探索する
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  初版作成: 2026年12月18日 (JST)
  last updated : 2026年12月19日 (JST)

  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。

  素因数分解表の書式:
    x:素因数1,素因数2,...,素因数n.      (u = 1, x^2+1 の素因数分解)
    x/u:素因数1,素因数2,...,素因数n.    (x^2+u^2 の素因数分解, x > u >= 1)
  素因数は 2 と 4n+1 型の素数。同じ素数は指数の数だけ並ぶ。
*/
#include "term_table.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <numeric>

namespace
{

struct Reader
{
  FILE *fp;
  std::vector<char> buf;
  size_t beg = 0, end = 0;
  bool eof = false;
  explicit Reader(FILE *f) : fp(f), buf(1 << 22) {}

  // 1行を [*ls, *le) に返す (改行は含まない)。ファイルの終わりなら false。
  bool next_line(const char *&ls, const char *&le)
  {
    for(;;)
      {
        const char *s = buf.data() + beg;
        const char *nl = (const char *)memchr(s, '\n', end - beg);
        if(nl)
          {
            ls = s;
            le = nl;
            beg = (size_t)(nl - buf.data()) + 1;
            return true;
          }
        if(eof)
          {
            if(beg == end)
              return false;
            ls = s; // 最後の行に改行が無い場合
            le = buf.data() + end;
            beg = end;
            return true;
          }
        // 残りを先頭に寄せて読み足す
        memmove(buf.data(), buf.data() + beg, end - beg);
        end -= beg;
        beg = 0;
        if(end == buf.size())
          buf.resize(buf.size() * 2); // 非常に長い行
        size_t r = fread(buf.data() + end, 1, buf.size() - end, fp);
        end += r;
        if(r == 0)
          eof = true;
      }
  }
};

} // namespace

long double term_cost(u128 x, u128 u) // [ClaudeCode加筆] 2026/12/19
{
  return 5000.0L * logl(10.0L) / (logl(u128_to_ld(x)) - logl(u128_to_ld(u)));
}

bool read_terms(FILE *fp, const char *name, const PrimeTable &pt, int depth, double cost_limit, TermTable &tt,
                InputStats &st, Logger &log, Message &err, const std::atomic<bool> *abort)
{
  Reader rd(fp);
  const char *ls, *le;
  std::vector<u128> fac;                 // 1行の素因数
  std::vector<std::pair<uint32_t, int>> grp; // (素数の番号, 指数)
  // 一時的な (並べ替え前の) 表
  std::vector<u128> X, U;
  std::vector<uint64_t> OFF{0};
  std::vector<uint32_t> PR;
  std::vector<int16_t> EX;

  const uint64_t max_prime = pt.max_prime;
  auto t_start = std::chrono::steady_clock::now();
  auto t_last = t_start;

  auto fmt_err = [&](const char *ja, const char *en) {
    std::string line(ls, (size_t)std::min<ptrdiff_t>(le - ls, 200));
    err.add("素因数分解表の書式エラー (", "factor table format error (")
      .add(std::string(name) + ":" + std::to_string(st.lines) + "): ")
      .add(ja, en)
      .add(": " + line);
    return false;
  };

  while(rd.next_line(ls, le))
    {
      st.lines++;
      // [ClaudeCode加筆] 2026/12/19 kill (SIGTERM) で中断する
      if((st.lines & 0xFFFF) == 0 && abort && abort->load(std::memory_order_relaxed))
        return false;
      if((st.lines & 0xFFFFF) == 0)
        {
          auto now = std::chrono::steady_clock::now();
          if(now - t_last >= std::chrono::seconds(60))
            {
              t_last = now;
              log.log("reading input: lines=%llu, kept=%llu, elapsed=%.0f s", (unsigned long long)st.lines,
                      (unsigned long long)st.kept, std::chrono::duration<double>(now - t_start).count());
            }
        }
      while(le > ls && (le[-1] == '\r' || le[-1] == ' ' || le[-1] == '\t'))
        le--;
      if(ls == le || ls[0] == '#')
        {
          st.blank++;
          continue;
        }
      const char *p = ls;
      u128 x, u = 1;
      bool ov;
      if(!parse_u128(p, le, x, ov))
        return fmt_err("x がありません", "x is missing");
      if(ov)
        return fmt_err("x が 2^128 以上です", "x >= 2^128");
      if(p < le && *p == '/')
        {
          p++;
          if(!parse_u128(p, le, u, ov))
            return fmt_err("u がありません", "u is missing");
          if(ov)
            return fmt_err("u が 2^128 以上です", "u >= 2^128");
        }
      if(p >= le || *p != ':')
        return fmt_err("':' がありません", "':' is missing");
      p++;
      if(!(x > u && u >= 1))
        return fmt_err("x > u >= 1 ではありません", "x > u >= 1 does not hold");

      // 素因数
      fac.clear();
      bool big = false;
      for(;;)
        {
          u128 f;
          if(!parse_u128(p, le, f, ov))
            return fmt_err("素因数がありません", "a prime factor is missing");
          if(ov || f > max_prime)
            big = true;
          else
            fac.push_back(f);
          if(p < le && *p == ',')
            {
              p++;
              continue;
            }
          if(p < le && *p == '.')
            {
              p++;
              break;
            }
          return fmt_err("素因数の後に ',' か '.' がありません", "',' or '.' is missing after a prime factor");
        }
      if(p != le)
        return fmt_err("'.' の後に余分な文字があります", "extra characters after '.'");
      // [ClaudeCode加筆] 2026/12/19 x/u < 2 (x - u < u) の項は常に捨てる (旧プログラムの既定 -f 2 と同じ)
      if(x - u < u)
        {
          st.skip_small++;
          continue;
        }
      // [ClaudeCode加筆] 2026/12/19 -l: 評価値が上限以上の項は捨てる (旧プログラムの -L の既定と同じ)
      if(cost_limit < HUGE_VAL && term_cost(x, u) >= (long double)cost_limit)
        {
          st.skip_cost++;
          continue;
        }
      if(big)
        {
          st.skip_big++;
          continue;
        }

      // 素数表で番号に変換する。2 は (1+i) に対応し、arctan の係数には関係しない。
      std::sort(fac.begin(), fac.end());
      grp.clear();
      bool missing = false;
      int twos = 0;
      for(u128 f : fac)
        {
          if(f == 2)
            {
              twos++;
              continue;
            }
          if(f % 4 != 1)
            return fmt_err("素因数が 2 でも 4n+1 型でもありません", "a prime factor is neither 2 nor of the form 4n+1");
          if(!grp.empty() && pt.v[grp.back().first].p == (uint32_t)f)
            {
              grp.back().second++;
              continue;
            }
          int64_t idx = pt.index_of((uint64_t)f);
          if(idx < 0)
            {
              missing = true;
              break;
            }
          grp.push_back({(uint32_t)idx, 1});
        }
      if(missing)
        {
          st.skip_missing++;
          continue;
        }
      if(grp.empty())
        return fmt_err("4n+1 型の素因数がありません", "no prime factor of the form 4n+1");
      if((int)grp.size() > depth)
        {
          st.skip_many++;
          continue;
        }
      if(u != 1 && gcd_u128(x, u) != 1)
        {
          st.skip_not_coprime++;
          continue;
        }
      if(twos > 1)
        return fmt_err("素因数 2 が2個以上あります (gcd(x,u)=1 なら高々1個)",
                       "prime factor 2 appears more than once (at most once when gcd(x,u)=1)");

      // 素因数分解の検査: x^2+u^2 と素因数の積を 2^128 と 2^61-1 を法として比べる
      {
        u128 lhs = x * x + u * u; // 2^128 を法として (オーバーフローは無視)
        uint64_t xm = u128_mod61(x), um = u128_mod61(u);
        uint64_t lhs61 = addmod61(mulmod61(xm, xm), mulmod61(um, um));
        u128 rhs = 1;
        uint64_t rhs61 = 1;
        for(u128 f : fac)
          {
            rhs *= f;
            rhs61 = mulmod61(rhs61, (uint64_t)f % M61);
          }
        if(lhs != rhs || lhs61 != rhs61)
          return fmt_err("素因数の積が x^2+u^2 と一致しません", "the product of the prime factors differs from x^2+u^2");
      }

      // 符号付きの指数
      X.push_back(x);
      U.push_back(u);
      for(auto &g : grp)
        {
          const PrimeInfo &e = pt.v[g.first];
          uint64_t q = e.p;
          uint64_t xq = (uint64_t)(x % q), uq = (uint64_t)(u % q);
          uint64_t ur = uq * e.r % q;
          int sign;
          if((xq + ur) % q == 0)
            sign = 1; // a+bi が x+ui を割り切る
          else if((xq + q - ur) % q == 0)
            sign = -1; // a-bi が x+ui を割り切る
          else
            return fmt_err("素因数が x^2+u^2 を割り切りません", "a prime factor does not divide x^2+u^2");
          PR.push_back(g.first);
          EX.push_back((int16_t)(sign * g.second));
        }
      OFF.push_back(PR.size());
      st.kept++;
    }
  if(ferror(fp))
    {
      err.add("素因数分解表の読み込みエラー: ", "read error on the factor table: ").add(name);
      return false;
    }

  // 素数の番号の列の辞書順 (短い方が先), 次に x, u の順に並べる
  size_t n = X.size();
  std::vector<uint64_t> perm(n);
  std::iota(perm.begin(), perm.end(), 0);
  std::sort(perm.begin(), perm.end(), [&](uint64_t a, uint64_t b) {
    uint64_t ia = OFF[a], ea = OFF[a + 1], ib = OFF[b], eb = OFF[b + 1];
    for(; ia < ea && ib < eb; ia++, ib++)
      if(PR[ia] != PR[ib])
        return PR[ia] < PR[ib];
    if((ea - ia) != (eb - ib))
      return (ea - ia) < (eb - ib);
    if(X[a] != X[b])
      return X[a] < X[b];
    return U[a] < U[b];
  });

  tt.x.clear();
  tt.u.clear();
  tt.off.assign(1, 0);
  tt.pr.clear();
  tt.ex.clear();
  tt.x.reserve(n);
  tt.u.reserve(n);
  tt.off.reserve(n + 1);
  tt.pr.reserve(PR.size());
  tt.ex.reserve(EX.size());
  for(size_t k = 0; k < n; k++)
    {
      uint64_t a = perm[k];
      if(!tt.x.empty() && tt.x.back() == X[a] && tt.u.back() == U[a])
        {
          st.duplicates++; // 同じ x/u は同じ素因数を持つので隣り合う
          continue;
        }
      tt.x.push_back(X[a]);
      tt.u.push_back(U[a]);
      for(uint64_t i = OFF[a]; i < OFF[a + 1]; i++)
        {
          tt.pr.push_back(PR[i]);
          tt.ex.push_back(EX[i]);
        }
      tt.off.push_back(tt.pr.size());
    }
  tt.n = tt.x.size();
  return true;
}
