/*
  search2 : 素因数分解表から円周率の arctan 関係式 (Machin-like formula) を探索する
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  初版作成: 2026年12月18日 (JST)
  last updated : 2026年12月19日 (JST)

  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。

  共通の型、128ビット整数の補助関数、メッセージの言語切り替え。
*/
#ifndef SEARCH2_COMMON_H
#define SEARCH2_COMMON_H

#include <cstdint>
#include <cstdio>
#include <string>

#define SEARCH2_VERSION "1.2.0"

// 探索する素数の組み合わせの個数 (depth) の上限。ビットマスクを uint32_t で持つため32。
constexpr int MAX_DEPTH = 32;

typedef unsigned __int128 u128;
typedef __int128 s128;

// ---- メッセージの言語 ------------------------------------------------------
// 環境変数 LC_ALL, LC_MESSAGES, LANG の順に調べ、最初に空でない値が "ja" で
// 始まれば日本語とする (POSIX のロケールの優先順位と同じ)。
bool lang_is_japanese();
// 日本語環境なら ja を、それ以外なら en を返す。
inline const char *L(const char *ja, const char *en) { return lang_is_japanese() ? ja : en; }

// 日本語と英語の両方で持つメッセージ。画面 (標準エラー出力) には環境の言語で、
// 進行ログ (out000.txt) には常に英語で書くために使う。
struct Message
{
  std::string ja, en;
  Message &add(const char *j, const char *e)
  {
    ja += j;
    en += e;
    return *this;
  }
  Message &add(const std::string &both)
  {
    ja += both;
    en += both;
    return *this;
  }
  const std::string &local() const { return lang_is_japanese() ? ja : en; }
};

// ---- 128ビット整数 ---------------------------------------------------------
std::string u128_to_string(u128 v);
// 10進数を読む。読めた桁数が0、または 2^128 を超える場合は false。
// p は読んだ直後の位置に進む。overflow が true なら値は不定 (桁は読み飛ばす)。
bool parse_u128(const char *&p, const char *end, u128 &out, bool &overflow);
u128 gcd_u128(u128 a, u128 b);
// a*b を 256 ビットで求めて比較する: a1*b1 <=> a2*b2 を -1,0,1 で返す。
int cmp_mul_u128(u128 a1, u128 b1, u128 a2, u128 b2);
// u128 を long double に変換する。
inline long double u128_to_ld(u128 v)
{
  return (long double)(uint64_t)(v >> 64) * 18446744073709551616.0L + (long double)(uint64_t)v;
}

// ---- 法 2^61-1 の演算 (独立性の判定に使う) ---------------------------------
constexpr uint64_t M61 = (1ULL << 61) - 1;
inline uint64_t mod61(u128 v)
{
  uint64_t lo = (uint64_t)(v & M61), hi = (uint64_t)(v >> 61);
  // v < 2^122 を前提とする (64ビット同士の積)。hi < 2^61。
  uint64_t r = lo + hi;
  while(r >= M61) r -= M61;
  return r;
}
inline uint64_t mulmod61(uint64_t a, uint64_t b) { return mod61((u128)a * b); }
inline uint64_t addmod61(uint64_t a, uint64_t b) { uint64_t r = a + b; return r >= M61 ? r - M61 : r; }
inline uint64_t submod61(uint64_t a, uint64_t b) { return a >= b ? a - b : a + M61 - b; }
uint64_t powmod61(uint64_t a, uint64_t e);
inline uint64_t to_mod61(int64_t v) { return v >= 0 ? (uint64_t)v % M61 : submod61(0, (uint64_t)(-v) % M61); }
// 任意の u128 を法 2^61-1 で
inline uint64_t u128_mod61(u128 v)
{
  // v = hi*2^64 + lo, 2^64 ≡ 8 (mod 2^61-1)
  uint64_t hi = (uint64_t)(v >> 64), lo = (uint64_t)v;
  return addmod61(mulmod61(hi % M61, 8), lo % M61);
}

#endif
