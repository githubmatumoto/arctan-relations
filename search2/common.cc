/*
  search2 : 素因数分解表から円周率の arctan 関係式 (Machin-like formula) を探索する
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  初版作成: 2026年12月18日 (JST)
  last updated : 2026年12月18日 (JST)

  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。
*/
#include "common.h"

#include <cstdlib>
#include <cstring>

bool lang_is_japanese()
{
  static int cached = -1;
  if(cached < 0)
    {
      const char *names[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
      cached = 0;
      for(const char *n : names)
        {
          const char *v = getenv(n);
          if(v && v[0])
            {
              cached = (strncmp(v, "ja", 2) == 0) ? 1 : 0;
              break;
            }
        }
    }
  return cached == 1;
}

std::string u128_to_string(u128 v)
{
  if((v >> 64) == 0)
    return std::to_string((uint64_t)v);
  char buf[48];
  int i = 47;
  buf[i] = 0;
  while(v > 0)
    {
      buf[--i] = (char)('0' + (int)(v % 10));
      v /= 10;
    }
  return std::string(buf + i);
}

bool parse_u128(const char *&p, const char *end, u128 &out, bool &overflow)
{
  const u128 MAX = ~(u128)0;
  u128 v = 0;
  int digits = 0;
  overflow = false;
  while(p < end && *p >= '0' && *p <= '9')
    {
      unsigned d = (unsigned)(*p - '0');
      if(!overflow)
        {
          if(v > (MAX - d) / 10)
            overflow = true;
          else
            v = v * 10 + d;
        }
      p++;
      digits++;
    }
  out = v;
  return digits > 0;
}

u128 gcd_u128(u128 a, u128 b)
{
  while(b != 0)
    {
      u128 t = a % b;
      a = b;
      b = t;
    }
  return a;
}

// 128x128 -> 256 ビットの積 (hi, lo)
static void mul_256(u128 a, u128 b, u128 &hi, u128 &lo)
{
  uint64_t a0 = (uint64_t)a, a1 = (uint64_t)(a >> 64);
  uint64_t b0 = (uint64_t)b, b1 = (uint64_t)(b >> 64);
  u128 p00 = (u128)a0 * b0, p01 = (u128)a0 * b1, p10 = (u128)a1 * b0, p11 = (u128)a1 * b1;
  u128 mid = (p00 >> 64) + (uint64_t)p01 + (uint64_t)p10;
  lo = (mid << 64) | (uint64_t)p00;
  hi = p11 + (p01 >> 64) + (p10 >> 64) + (mid >> 64);
}

int cmp_mul_u128(u128 a1, u128 b1, u128 a2, u128 b2)
{
  u128 h1, l1, h2, l2;
  mul_256(a1, b1, h1, l1);
  mul_256(a2, b2, h2, l2);
  if(h1 != h2)
    return h1 < h2 ? -1 : 1;
  if(l1 != l2)
    return l1 < l2 ? -1 : 1;
  return 0;
}

uint64_t powmod61(uint64_t a, uint64_t e)
{
  uint64_t r = 1;
  a %= M61;
  while(e)
    {
      if(e & 1)
        r = mulmod61(r, a);
      a = mulmod61(a, a);
      e >>= 1;
    }
  return r;
}
