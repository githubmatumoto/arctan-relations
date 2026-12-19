/*
 * sieve4n1.c -- x^2+1 の素因数分解表を作成するフルイ (優先順位付きQUEUE版)
 *
 * last updated : 2026年12月14日 (JST)
 * 記入者 : [ClaudeCode加筆] (新規作成)
 *
 * 論文 "計算効率の良い arctan 関係式の探索の試み" (atan-factor-x21.pdf)
 *   https://www.pluto.ai.kyutech.ac.jp/~matumoto/atan-factor-x21.pdf  [ClaudeCode加筆]
 * 4.1 "フルイを使った高速化" のフルイを実装する。
 *
 * Copyright (C) 2026  松元隆二 (MATSUMOTO Ryuji)
 *                     <matsumoto.ryuji959(AT)mail.kyutech.jp>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ---------------------------------------------------------------------
 * アルゴリズム概要 [ClaudeCode加筆]
 *
 *  - x^2+1 の素因数は 2 (高々1回) と P≡1 (mod 4) 型素数のみ。
 *  - P≡1 (mod 4) の素数 P と n>=1 について t^2+1≡0 (mod P^n) の解 t は
 *    ちょうど2個 (t, P^n-t)。P^n < 2^64 となる全ての n について
 *    {x, P, log(P), P^n} を優先順位付きQUEUE (xをキーとする最小ヒープ) に入れる。
 *  - x^2+1 が P^k で割り切れるとき、x には n=1..k の k 個のセルが届くので、
 *    log(P) を k 回加算すれば log(P^k) が得られ、素因数の重複度も分かる。
 *  - QUEUE から同一 x のセルを全て pop し log を合計、素数2は x が奇数なら加算。
 *    合計が log(x^2+1)*0.9 を超えたら出力する。
 *  - pop したセルは x に P^n を加算して再 push (実装上はヒープ先頭の置換)。
 *
 *  依頼内容2: Segmented sieve [ClaudeCode加筆]
 *  - x の範囲を SEG_SIZE 個ずつの区間に分け、"小型の配列" (float) に log(P) を加算する。
 *  - P^n <= SEG_SIZE のセルは配列 small[] に置き、区間内を i += P^n で直接フルイにかける
 *    (毎回の QUEUE への push が不要)。P^n > SEG_SIZE のセル (区間内に高々1回しか
 *    当たらない) だけを優先順位付きQUEUE に残す。
 *  - 候補 (log 合計 > log(x^2+1)*0.9) の素因数は、候補がある区間だけ第2パスで
 *    再度フルイをかけて集める。
 *
 *  依頼内容3: 初期値パターン [ClaudeCode加筆]
 *  - 頻出する素数 2,5,5^2,13,17,29 (PATTERN_PRIMES, PATTERN_POW5 で変更可) はセルを作らず、
 *    x mod (2*5^2*13*17*29) ごとの log 合計を前計算したパターンを "小型の配列" の
 *    初期値として memcpy する (従来の memset の代わり)。
 *  - 候補の素因数のうちパターン素数は、x mod 周期 の表 (ビット集合) から求める。
 *
 *  依頼内容5: 配列の整数化 [ClaudeCode加筆]
 *  - "小型の配列" を uint16_t にし、log(P)*256 を切り上げた整数を加算する (SLOT_BITS で変更可)。
 *  - 閾値判定は、バイアス 2^15-T を足して最上位ビットが立つかを uint64_t 単位で
 *    4要素まとめて調べる (SWAR)。区間先頭の閾値による粗い判定で、正確な判定は
 *    素因数を集めた後に float の log の和で行う。
 *
 *  - 閾値の走査は AVX-512BW (32要素) / AVX2 (16要素) が使えれば SIMD で行う。[ClaudeCode加筆]
 *
 *  案3: バケツ方式 (-t2) [ClaudeCode加筆]
 *  - 区間を SEG2_SIZE (既定 2^15) に小さくし、P^n <= SEG2_SIZE は配列で直接フルイ、
 *    SEG2_SIZE < P^n <= BUCKET_MAX (2^20) は「何区間先に当たるか」ごとのバケツに入れ、
 *    それより大きい P^n は QUEUE で扱う。-t0 / -t1 はそのまま残している。
 *
 *  依頼内容6: マルチスレッド [ClaudeCode加筆]
 *  - 根 (t, P^n)、初期値パターン、log 表は最初に1回だけ作り、全スレッドで読み出し専用で共有。
 *  - 範囲 s..e をブロック (最大 2^26 個、SEG_SIZE の倍数) に分け、子スレッドが
 *    atomic カウンタでブロック番号を1つずつ取る (動的割り当て)。
 *  - 親スレッドは out000.txt にログ (進捗を60秒ごと)、子スレッド k は outNNN.dat に結果を出力。
 *
 *  依頼内容7: x^2+u^2 のフルイ (-DEXTENDED_SEARCH、プログラム名 sieve4n1u) [ClaudeCode加筆]
 *  - gcd(x,u)=1 なら x^2+u^2 の素因数は 2 (x,u が両方奇数のとき1回) と P≡1 (mod 4) 型素数のみ。
 *  - x^2+u^2 ≡ 0 (mod P^n) ⇔ x ≡ ±t*u (mod P^n) (t は t^2≡-1 の根)。根を u 倍するだけで
 *    同じフルイが使える。P | u の素数は gcd(x,u)≠1 の x にしか当たらないのでセルを作らない。
 *  - 閾値は log(x^2+u^2)*0.9。出力は x > u かつ gcd(x,u)=1 の x のみ "x/u:..." の形式。
 *  - 第5引数 u (1 < u < 512)。x < 2^64, u < 512 なら x^2+u^2 < 2^128。
 *
 *  max_prime=3733 限定版 (-DLIMITED_SEARCH、プログラム名 sieve4n1lim) [ClaudeCode加筆]
 *  - max_prime は 3733 (4n+1 型素数 256 個) のみ。u=1 のみ。既定の方式は -t2。
 *  - 小型の配列を uint8_t (LOG_SCALE=2) にし、和が 255 を超えないことを利用して、
 *    閾値の判定を符号なし比較 (AVX-512BW で64要素、AVX2 で32要素ずつ) で行う。
 *  - -DSIEVE_SUBTRACT: log を足すのではなく引いていく実装 (試作)。初期値は x の偶奇による
 *    2周期の値、37..3733 のセルで引き、残りがパターン素数の積の最大値 d 以下なら候補。[ClaudeCode加筆]
 * ---------------------------------------------------------------------
 */

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* __uint128_t の存在チェック [ClaudeCode加筆] */
#ifndef __SIZEOF_INT128__
#error "This program requires __uint128_t (GCC/Clang on a 64-bit target)."
#endif

typedef __uint128_t u128; /* [ClaudeCode加筆] */

#include "sieve4n1_common.h"     /* ファイル名・終了の行・max_prime の範囲 (complete_data と共有) [ClaudeCode加筆] */

/*
 * 依頼内容7: x^2+u^2 のフルイ (-DEXTENDED_SEARCH のときのみ。プログラム名 sieve4n1u) [ClaudeCode加筆]
 * U_VAL は x^2+U_VAL^2 の u。通常版では定数 1 (x^2+1) なので、コンパイラが畳み込み
 * 通常版の速度は変わらない。
 */
#if defined(EXTENDED_SEARCH) && defined(LIMITED_SEARCH)
#error "EXTENDED_SEARCH and LIMITED_SEARCH cannot be used together"
#endif
/*
 * max_prime を 3733 に限定した版 (-DLIMITED_SEARCH、プログラム名 sieve4n1lim) [ClaudeCode加筆]
 * 3733 以下の 4n+1 型素数は 256 個。小型の配列を uint8_t にし (log の倍率 2)、
 * 閾値の判定は折り返しなしの符号なし比較で行う。u=1 (x^2+1) のみ。既定の方式は -t2。
 */
#ifdef LIMITED_SEARCH
#define LIM_MAX_PRIME 3733u       /* sieve4n1lim の max_prime (これ以外はエラー) [ClaudeCode加筆] */
#ifndef SLOT_BITS
#define SLOT_BITS 8
#endif
#endif
#ifdef EXTENDED_SEARCH
#define PROGRAM_NAME "sieve4n1u"
#define U_MAX 512u                /* 1 < u < U_MAX [ClaudeCode加筆] */
static uint64_t g_u = 1;          /* 第5引数 u。main() でスレッド起動前に設定 [ClaudeCode加筆] */
#define U_VAL g_u
#elif defined(LIMITED_SEARCH)
#define PROGRAM_NAME "sieve4n1lim"
#define U_VAL ((uint64_t)1)
#else
#define PROGRAM_NAME "sieve4n1"
#define U_VAL ((uint64_t)1)
#endif
#define N_MIN 1000000000ull      /* 第2引数 n の下限 10^9 (他のプログラムの仕様) [ClaudeCode加筆] */
/*
 * max_prime の範囲 MAX_PRIME_MIN (101) .. MAX_PRIME_LIMIT (2^16) は sieve4n1_common.h [ClaudeCode加筆]
 * 下限 101: 小さい素数は小型の配列の初期値パターンで使うため。101 以上なら p≡1 (mod 4) の素数表の
 * 先頭は必ず 5,13,17,29,37,... となり、パターン素数 (最大5個) が常に揃う。
 */
#ifndef THRESHOLD_RATIO          /* -D で変更可能 (テスト用) [ClaudeCode加筆] */
#define THRESHOLD_RATIO 0.9      /* log(x^2+1) に掛ける判定係数 [ClaudeCode加筆] */
#endif
/* マルチスレッド関係 (依頼内容6) [ClaudeCode加筆] */
/* MAX_THREADS, LOG_FILE (out000.txt), DAT_FILE_FMT (outNNN.dat) は sieve4n1_common.h (complete_data と共有) */
#ifndef BLOCK_MAX
#define BLOCK_MAX (1ull << 26)        /* 1ブロックの x の個数の上限 */
#endif
#ifndef PROGRESS_SEC
#define PROGRESS_SEC 60               /* 進捗ログの間隔 (秒) */
#endif

/* x^2+1 < 2^128 なので素因数の個数(重複込み)は128未満 [ClaudeCode加筆] */
#define MAX_FACTORS 160
/*
 * 依頼内容3: "小型の配列" の初期値パターンに含める P≡1 (mod 4) 素数の個数 [ClaudeCode加筆]
 * 先頭から 5,13,17,29,37 の順に PATTERN_PRIMES 個 (+ 素数2) をパターンに入れ、
 * それらの P^1 のセルは作らない。0 なら素数2のみ。-DPATTERN_PRIMES=n で変更可 (0..5)。
 */
#ifndef PATTERN_PRIMES
#define PATTERN_PRIMES 4     /* 実測で最速 (CHANGELOG 参照) [ClaudeCode加筆] */
#endif
#if PATTERN_PRIMES < 0 || PATTERN_PRIMES > 5
#error "PATTERN_PRIMES must be 0..5"
#endif
/*
 * 5 の何乗までをパターンに入れるか (1..3)。2 なら 5 と 5^2 をパターンに入れ、
 * 5^1, 5^2 のセルは作らない。PATTERN_PRIMES>=1 のときのみ有効。[ClaudeCode加筆]
 */
#ifndef PATTERN_POW5
#define PATTERN_POW5 2       /* 実測で最速 (CHANGELOG 参照) [ClaudeCode加筆] */
#endif
#if PATTERN_POW5 < 1 || PATTERN_POW5 > 3
#error "PATTERN_POW5 must be 1..3"
#endif

/* Segmented sieve の "小型の配列" の要素数。既定 2^16 (P<=65536 の P^1 は全て配列側に入る) [ClaudeCode加筆] */
#ifndef SEG_SIZE
#define SEG_SIZE 65536u
#endif

/*
 * 依頼内容5: "小型の配列" の要素の型 [ClaudeCode加筆]
 *  SLOT_BITS=32: float (log をそのまま加算)
 *  SLOT_BITS=16: uint16_t (log(P)*LOG_SCALE を切り上げて整数化)
 *  SLOT_BITS=8 : uint8_t  (同上。sieve4n1lim の既定) [ClaudeCode加筆]
 * uint16 版の閾値判定は「バイアスを足して最上位ビットが立つか」を uint64_t 単位で4要素ずつ
 * (または SIMD で) 調べる。
 * uint8 版は LOG_SCALE=2 とし、和が 255 を超えない (折り返さない) ことを保証して、
 * 符号なし比較 v >= T で判定する [ClaudeCode加筆]。和の上限:
 *   各当たりは ceil(LOG_SCALE*log P) < LOG_SCALE*log P + 1、当たりの数 (2 と P^n の個数) は
 *   1 + log(x^2+1)/log 5 <= 56 なので、和 < LOG_SCALE*log(2^128) + 56 = 2*88.7+56 = 233.4。
 *   この上限は max_prime に依存しない (main() で LOG_SCALE を検査する)。
 */
#ifndef SLOT_BITS
#define SLOT_BITS 16
#endif
#if SLOT_BITS == 32
typedef float slot_t;
#elif SLOT_BITS == 16
typedef uint16_t slot_t;
#ifndef LOG_SCALE
#define LOG_SCALE 256.0f
#endif
#define LANE_H    0x8000800080008000ull   /* 各要素の最上位ビット */
#define LANE_ONE  0x0001000100010001ull
#elif SLOT_BITS == 8
typedef uint8_t slot_t;
#ifndef LOG_SCALE
#define LOG_SCALE 2.0f            /* 和が 255 を超えない上限 (2.25 以下) [ClaudeCode加筆] */
#endif
#define LANE_H    0x8080808080808080ull
#define LANE_ONE  0x0101010101010101ull
#else
#error "SLOT_BITS must be 32, 16 or 8"
#endif
#define LANES (64 / SLOT_BITS)

/*
 * フルイを引いていく実装 (-DSIEVE_SUBTRACT、sieve4n1lim のみ。試作) [ClaudeCode加筆]
 *  - 区間の初期値は x の偶奇だけで決まる2周期の値 (パターンの memcpy を使わない):
 *      偶数 x: ceil(LOG_SCALE*log(x^2+1))          + SUB_BIAS
 *      奇数 x: ceil(LOG_SCALE*log((x^2+1)/2))      + SUB_BIAS
 *    (x は区間末尾の値。区間内で log はほぼ一定で、末尾が最大なので取りこぼさない)
 *  - 37..3733 の素数のべきのセルで ceil(LOG_SCALE*log P) を引く。パターン素数
 *    (5, 5^2, 13, 17, 29 の P^1) はセルを作らない (従来どおり) ので引かれない。
 *  - 残り R <= SUB_BIAS + ceil(LOG_SCALE*log d + 1) + SUB_MARGIN を候補とする。
 *    d = 5^2*13*17*29 = 160225 (パターン素数の積の最大値)。
 *  取りこぼしが無いこと: x^2+1 が 3733 以下の素数で割り切れる場合、引かれずに残る
 *    のはパターン素数の部分 (<= d) だけ。切り上げた値を引くので R は真の値以下となり、
 *    初期値の切り上げ (+1) を見込めば R <= SUB_BIAS + LOG_SCALE*log d + 1 となる。
 *  折り返しが無いこと: 切り上げの誤差はセル1個あたり 1 未満。各セルは log 5 以上なので
 *    セルの個数は log(2^128)/log 5 = 55.1 以下。よって R >= SUB_BIAS - 55 > 0。
 *    初期値の上限は ceil(2*88.73)+SUB_BIAS = 178+64 = 242 <= 255。
 *  SUB_FLOOR を定義すると引く値を切り下げにする (折り返さないが、誤差の分だけ
 *    取りこぼしうるので SUB_MARGIN を大きくする必要がある。比較実験用)。
 */
#ifdef SIEVE_SUBTRACT
#if !defined(LIMITED_SEARCH) || SLOT_BITS != 8
#error "SIEVE_SUBTRACT requires LIMITED_SEARCH (uint8 slots)"
#endif
#ifndef SUB_BIAS
#define SUB_BIAS 64            /* 引き過ぎによる折り返し防止 [ClaudeCode加筆] */
#endif
#ifndef SUB_MARGIN
#define SUB_MARGIN 1           /* 判定値 d に加える余裕 (LOG_SCALE 単位) [ClaudeCode加筆] */
#endif
#endif

/* log(P) を配列に加算する値に変換する [ClaudeCode加筆] */
static inline slot_t to_slot(float lp)
{
#if SLOT_BITS == 32
    return lp;
#elif defined(SIEVE_SUBTRACT) && defined(SUB_FLOOR)
    return (slot_t)(uint32_t)floorf(lp * LOG_SCALE);   /* 引く値の切り下げ (実験用) [ClaudeCode加筆] */
#else
    /* 切り上げ: 整数の和 >= LOG_SCALE * (真の log の和) となり、候補を取りこぼさない */
    return (slot_t)(uint32_t)ceilf(lp * LOG_SCALE);
#endif
}

/*
 * QUEUE に入れるセル [ClaudeCode加筆]
 * 依頼の構造体 {x, prime, log_prime} に、再pushの際に加算する P^n (step) を追加した。
 * log_prime (float) は削除し、配列に加算する整数値 add = ceil(log(P)*LOG_SCALE) を持つ
 * (-t1/-t2 で毎回 to_slot() で変換していたのをやめた。-t0 は log の表 logtab[P] を引く)。
 */
struct sievel_cell {
    uint64_t x;         /* 次に P^n で割り切れる x */
    uint64_t step;      /* P^n [ClaudeCode加筆] */
    uint32_t prime;     /* P */
    slot_t add;         /* to_slot(log(P)) (LOG_SCALE 倍して切り上げた整数) [ClaudeCode加筆] */
};

/* 最小ヒープ (優先順位付きQUEUE) [ClaudeCode加筆] */
struct heap {
    struct sievel_cell *a;
    size_t n;
    size_t cap;
};

/*
 * 素因数を出力するか (オプション -f) [ClaudeCode加筆]
 * 0 (既定): 第2パスを省略し、候補の x を "x:." と出力する (素因数分解は出力ファイルから後で行う)。
 * 1 (-f)  : 第2パスで素因数を集めて "x:p1,p2,...,pn." または "x:." と出力する。
 * main() でスレッド起動前に設定し、以後は読み出しのみ。
 */
static int g_factor_output = 0;

/* ---------------- 言語判定・メッセージ [ClaudeCode加筆] ---------------- */

/* 環境変数が日本語なら1を返す [ClaudeCode加筆] */
static int is_japanese(void)
{
    const char *names[] = { "LC_ALL", "LC_MESSAGES", "LANG" };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        const char *v = getenv(names[i]);
        if (v != NULL && v[0] != '\0')
            return strncmp(v, "ja", 2) == 0;
    }
    return 0;
}

/*
 * ヘルプの通常版 / sieve4n1u (依頼内容7) で異なる部分 [ClaudeCode加筆]
 */
#ifdef EXTENDED_SEARCH
#define H_USAGE_U  " u"
#define H_EXPR     "x^2+u^2"
#define H_X        "x/u"
#define H_DESC_JA  "x > u かつ gcd(x,u) = 1 の x のみ出力します。\n"
#define H_DESC_EN  "Only x with x > u and gcd(x,u) = 1 are printed.\n"
#define H_ARG_U_JA "  u           x^2+u^2 の u (1 < u < 512)\n"
#define H_ARG_U_EN "  u           u of x^2+u^2 (1 < u < 512)\n"
#endif
/* sieve4n1lim (LIMITED_SEARCH) で異なる部分 [ClaudeCode加筆] */
#ifdef LIMITED_SEARCH
#define H_MAXP_JA  "  max_prime   使用する最大の素数 (sieve4n1lim では 3733 のみ。小型の配列は uint8)\n"
#define H_MAXP_EN  "  max_prime   largest prime used by the sieve (sieve4n1lim: 3733 only; uint8 array)\n"
#define H_DEF1_JA  ""
#define H_DEF2_JA  " (既定)"
#define H_DEF1_EN  ""
#define H_DEF2_EN  " (default)"
#else
#define H_MAXP_JA  "  max_prime   使用する最大の素数 (101 以上 65536 以下)\n"
#define H_MAXP_EN  "  max_prime   largest prime used by the sieve (101 .. 65536)\n"
#define H_DEF1_JA  " (既定)"
#define H_DEF2_JA  ""
#define H_DEF1_EN  " (default)"
#define H_DEF2_EN  ""
#endif
#ifndef EXTENDED_SEARCH
#define H_USAGE_U  ""
#define H_EXPR     "x^2+1"
#define H_X        "x"
#define H_DESC_JA  ""
#define H_DESC_EN  ""
#define H_ARG_U_JA ""
#define H_ARG_U_EN ""
#endif

/* ヘルプ出力 [ClaudeCode加筆] */
static void print_help(FILE *fp)
{
    if (is_japanese()) {
        fprintf(fp,
            "使い方: %s [-t方式] [-f] スレッド数 n m max_prime" H_USAGE_U "\n"
            "       %s -h\n"
            "\n"
            H_EXPR " (n <= x < m) を max_prime 以下の素数でフルイにかけ、\n"
            "素因数分解できた x を出力します。\n"
            H_DESC_JA
            "\n"
            "引数:\n"
            "  スレッド数  使用するスレッド数 (1 以上 999 以下。物理コア数を推奨)\n"
            "  n           フルイを開始する値 (10^9 = 1000000000 以上)\n"
            "  m           フルイを終了する値。m は含まず m-1 までをフルイにかける\n"
            "              (2^64-1 = 18446744073709551615 以下, n < m)\n"
            "              n, m は指数形式 '仮数e指数' も可 (例: 1e15, 25e14。仮数は整数、指数は 0..19)\n"
            H_MAXP_JA
            H_ARG_U_JA
            "\n"
            "オプション:\n"
            "  -t0         QUEUE のみの方式 (デバッグ用、遅い)\n"
            "  -t1         Segmented sieve の方式" H_DEF1_JA "\n"
            "  -t2         Segmented sieve + バケツ方式 (小型の配列を小さくし、大きい P^n はバケツで扱う)" H_DEF2_JA "\n"
            "  -f          候補の素因数を求めて出力する (既定は候補の x のみ '" H_X ":.' と出力)\n"
            "  -h          このヘルプを表示\n"
            "\n"
            "出力ファイル (カレントディレクトリ):\n"
            "  out000.txt  親スレッドのログ ('#' で始まる行)。既に存在する場合はエラー\n"
            "  out001.dat  子スレッド1の計算結果、out002.dat は子スレッド2、...\n"
            "              範囲を区間ごとに動的に各スレッドへ割り当てるため、各ファイルは\n"
            "              飛び飛びの範囲の x を含む (ファイル内は x の昇順)\n"
            "\n"
            "出力形式:\n"
            "  既定:  " H_X ":.     (候補の x のみ。素因数分解は出力ファイルから別途行う)\n"
            "         粗い判定のため、正確な判定では除かれる x も少し含まれます。\n"
            "  -f 時: " H_X ":素因数1,素因数2,...,素因数n.   (素因数は昇順)\n"
            "  判定はゆるい基準 (log の合計 > log(" H_EXPR ")*0.9) で行うため、\n"
            "  max_prime を超える素因数が残った場合は '" H_X ":.' と出力します。\n"
            "\n"
            "ライセンス: GPL v2 またはそれ以降\n",
            PROGRAM_NAME, PROGRAM_NAME);
    } else {
        fprintf(fp,
            "Usage: %s [-tMETHOD] [-f] threads n m max_prime" H_USAGE_U "\n"
            "       %s -h\n"
            "\n"
            "Sieves " H_EXPR " (n <= x < m) with primes up to max_prime and prints\n"
            "the x whose " H_EXPR " is factored.\n"
            H_DESC_EN
            "\n"
            "Arguments:\n"
            "  threads     number of threads (1 .. 999; the number of physical cores is recommended)\n"
            "  n           first value of x (>= 10^9 = 1000000000)\n"
            "  m           end of the range; m itself is excluded (the last x is m-1)\n"
            "              (<= 2^64-1 = 18446744073709551615, n < m)\n"
            "              n and m may also be written as 'MANTISSAeEXPONENT' (e.g. 1e15, 25e14;\n"
            "              integer mantissa, exponent 0..19)\n"
            H_MAXP_EN
            H_ARG_U_EN
            "\n"
            "Options:\n"
            "  -t0         priority queue only (for debugging, slow)\n"
            "  -t1         segmented sieve" H_DEF1_EN "\n"
            "  -t2         segmented sieve + bucket sieve (smaller segment, large p^n in buckets)" H_DEF2_EN "\n"
            "  -f          factor the candidates and print the factors\n"
            "              (default: print only the candidates as '" H_X ":.')\n"
            "  -h          show this help\n"
            "\n"
            "Output files (current directory):\n"
            "  out000.txt  log of the parent thread ('#' lines); error if it already exists\n"
            "  out001.dat  results of child thread 1, out002.dat of child thread 2, ...\n"
            "              Blocks of x are assigned to threads dynamically, so each file\n"
            "              holds scattered ranges of x (ascending within the file).\n"
            "\n"
            "Output format:\n"
            "  default: " H_X ":.     (candidate x only; factor them later from the file)\n"
            "           The coarse test may also output a few x that the exact\n"
            "           test would reject.\n"
            "  with -f: " H_X ":p1,p2,...,pn.   (prime factors in ascending order)\n"
            "  The test is loose (sum of logs > log(" H_EXPR ")*0.9); if a factor\n"
            "  larger than max_prime remains, '" H_X ":.' is printed.\n"
            "\n"
            "License: GPL v2 or later\n",
            PROGRAM_NAME, PROGRAM_NAME);
    }
}

/* 引数エラーを出力して終了 [ClaudeCode加筆] */
static void arg_error(const char *msg_ja, const char *msg_en, const char *arg)
{
    if (is_japanese())
        fprintf(stderr, "%s: エラー: %s", PROGRAM_NAME, msg_ja);
    else
        fprintf(stderr, "%s: error: %s", PROGRAM_NAME, msg_en);
    if (arg != NULL)
        fprintf(stderr, " '%s'", arg);
    fputc('\n', stderr);
    if (is_japanese())
        fprintf(stderr, "'%s -h' でヘルプを表示します。\n", PROGRAM_NAME);
    else
        fprintf(stderr, "Try '%s -h' for help.\n", PROGRAM_NAME);
    exit(EXIT_FAILURE);
}

/* 10進の符号なし整数を解析する。失敗時は0を返す [ClaudeCode加筆] */
static int parse_u64(const char *s, uint64_t *out)
{
    if (s == NULL || *s < '0' || *s > '9')   /* 先頭の符号・空白を拒否 */
        return 0;
    errno = 0;
    char *end;
    unsigned long long v = strtoull(s, &end, 10);
    if (errno != 0 || *end != '\0')
        return 0;
    *out = (uint64_t)v;
    return 1;
}

/*
 * n (s), m (e) 用: 10進の整数、または指数形式 "仮数e指数" を解析する [ClaudeCode加筆]
 * 仮数は 0..2^64-1 の整数、指数は 0..19 の整数 (どちらも符号なし)。'E' も可。
 * 例: "1e15" = 10^15、"12e3" = 12000、"18446744073709551615e0"。
 * 仮数×10^指数 が 2^64-1 を超える場合や形式が正しくない場合は 0 を返す。
 */
static int parse_num(const char *str, uint64_t *out)
{
    const char *ep = strpbrk(str, "eE");
    if (ep == NULL)
        return parse_u64(str, out);
    /* 仮数部 (e の前) を取り出す */
    size_t mlen = (size_t)(ep - str);
    char mbuf[32];
    if (mlen == 0 || mlen >= sizeof(mbuf))
        return 0;
    memcpy(mbuf, str, mlen);
    mbuf[mlen] = '\0';
    uint64_t mant, ex;
    if (!parse_u64(mbuf, &mant) || !parse_u64(ep + 1, &ex) || ex > 19)
        return 0;
    u128 v = mant;
    for (uint64_t k = 0; k < ex; k++) {
        v *= 10;
        if (v > (u128)UINT64_MAX) {
            if (mant == 0)      /* 0e63 など (0 のまま) */
                break;
            return 0;
        }
    }
    *out = (uint64_t)v;
    return 1;
}

/* ---------------- 整数論ユーティリティ [ClaudeCode加筆] ---------------- */

/* a^b mod m (m < 2^32) [ClaudeCode加筆] */
static uint64_t powmod32(uint64_t a, uint64_t b, uint64_t m)
{
    uint64_t r = 1 % m;
    a %= m;
    while (b > 0) {
        if (b & 1)
            r = r * a % m;
        a = a * a % m;
        b >>= 1;
    }
    return r;
}

/* p≡1 (mod 4) の素数 p について t^2≡-1 (mod p) の解 t を1つ返す [ClaudeCode加筆] */
static uint64_t sqrt_minus1_mod_p(uint64_t p)
{
    for (uint64_t c = 2; c < p; c++) {
        uint64_t t = powmod32(c, (p - 1) / 4, p);
        if (t * t % p == p - 1)
            return t;
    }
    return 0; /* p≡1 (mod 4) なら到達しない */
}

/*
 * t^2+1≡0 (mod pk) の解 t を Hensel 持ち上げで mod pk*p の解にする [ClaudeCode加筆]
 *   t' = t + j*pk,  j ≡ -((t^2+1)/pk) * (2t)^{-1} (mod p)
 * 呼び出し側で pk*p < 2^64 を保証すること。
 */
static uint64_t hensel_lift(uint64_t t, uint64_t pk, uint64_t p)
{
    u128 q = ((u128)t * t + 1) / pk;          /* 割り切れる */
    uint64_t qm = (uint64_t)(q % p);
    uint64_t inv2t = powmod32((2 * t) % p, p - 2, p); /* フェルマーの小定理 */
    uint64_t j = (p - qm) % p * inv2t % p;
    return t + j * pk;
}

/* ---------------- 最小ヒープ [ClaudeCode加筆] ---------------- */

static void heap_push(struct heap *h, struct sievel_cell c)
{
    if (h->n == h->cap) {
        h->cap = h->cap ? h->cap * 2 : 1024;
        h->a = realloc(h->a, h->cap * sizeof(*h->a));
        if (h->a == NULL) {
            fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
            exit(EXIT_FAILURE);
        }
    }
    size_t i = h->n++;
    while (i > 0) {
        size_t parent = (i - 1) / 2;
        if (h->a[parent].x <= c.x)
            break;
        h->a[i] = h->a[parent];
        i = parent;
    }
    h->a[i] = c;
}

/* 先頭要素を c で置き換えて sift down する (pop + push を1回で行う) [ClaudeCode加筆] */
static void heap_replace_top(struct heap *h, struct sievel_cell c)
{
    size_t n = h->n, i = 0;
    for (;;) {
        size_t child = 2 * i + 1;
        if (child >= n)
            break;
        if (child + 1 < n && h->a[child + 1].x < h->a[child].x)
            child++;
        if (c.x <= h->a[child].x)
            break;
        h->a[i] = h->a[child];
        i = child;
    }
    h->a[i] = c;
}

/* 先頭要素を削除する [ClaudeCode加筆] */
static void heap_pop(struct heap *h)
{
    h->n--;
    if (h->n > 0)
        heap_replace_top(h, h->a[h->n]);
}

/* 単純な追加 (配列として使う。ヒープ順序は保たない) [ClaudeCode加筆] */
static void vec_push(struct heap *v, struct sievel_cell c)
{
    if (v->n == v->cap) {
        v->cap = v->cap ? v->cap * 2 : 1024;
        v->a = realloc(v->a, v->cap * sizeof(*v->a));
        if (v->a == NULL) {
            fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
            exit(EXIT_FAILURE);
        }
    }
    v->a[v->n++] = c;
}

/* ---------------- フルイの準備 [ClaudeCode加筆] ---------------- */

/* 2..max_prime の素数表 (エラトステネスのフルイ)。p≡1 (mod 4) のみ返す [ClaudeCode加筆] */
static uint32_t *make_primes_1mod4(uint32_t max_prime, size_t *count)
{
    uint8_t *comp = calloc((size_t)max_prime + 1, 1);
    uint32_t *list = malloc(sizeof(uint32_t) * ((size_t)max_prime / 2 + 1));
    if (comp == NULL || list == NULL) {
        fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
        exit(EXIT_FAILURE);
    }
    size_t n = 0;
    for (uint32_t i = 2; i <= max_prime; i++) {
        if (comp[i])
            continue;
        if (i % 4 == 1)
            list[n++] = i;
        for (uint64_t j = (uint64_t)i * i; j <= max_prime; j += i)
            comp[j] = 1;
    }
    free(comp);
    *count = n;
    return list;
}

/*
 * x ≡ t (mod m) を満たす最初の x >= s を求めてセルを登録する。x > e なら登録しない。
 * [ClaudeCode加筆] (依頼内容2で変更)
 * P^n <= small_limit のセルは配列 small[] に (区間内を直接フルイにかける)、
 * P^n >  small_limit のセルは優先順位付きQUEUE に入れる。
 * small_limit=0 なら全て QUEUE (-t0)。[ClaudeCode加筆]
 */
static int push_first(struct heap *h, struct heap *small, uint64_t small_limit,
                      uint64_t t, uint64_t m, uint32_t p, slot_t add,
                      uint64_t s, uint64_t e)
{
    uint64_t r = s % m;
    uint64_t d = (t >= r) ? (t - r) : (t + (m - r));
    u128 x = (u128)s + d;
    if (x > e)
        return 0;
    struct sievel_cell c = { (uint64_t)x, m, p, add };
    if (m <= small_limit)
        vec_push(small, c);
    else
        heap_push(h, c);
    return 1;
}

/*
 * t^2+1≡0 (mod P^n) の解 (根) [ClaudeCode加筆] (依頼内容6)
 * 根は全スレッド・全ブロックで共通なので最初に1回だけ計算し、
 * ブロックごとには place_cells() で初期位置だけを求める。
 */
struct root {
    uint64_t t;         /* 解 (0 <= t < m) */
    uint64_t m;         /* P^n */
    uint32_t prime;     /* P */
    slot_t add;         /* to_slot(log(P)) [ClaudeCode加筆] */
};

/*
 * 全ての P^n (P^n < 2^64) について根を求める [ClaudeCode加筆]
 * 初期値パターンに含めた素数 (primes[0..npat-1] の P^1、5 は 5^PATTERN_POW5 まで) は除く。
 */
static struct root *build_roots(const uint32_t *primes, size_t np, size_t npat,
                                size_t *nroots, uint64_t *max_power_cells)
{
    size_t n = 0, cap = 4096;
    struct root *r = malloc(cap * sizeof(*r));
    if (r == NULL) {
        fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
        exit(EXIT_FAILURE);
    }
    *max_power_cells = 0;
    for (size_t i = 0; i < np; i++) {
        uint64_t p = primes[i];
        /*
         * 依頼内容7: P | u の素数はセルを作らない [ClaudeCode加筆]
         * x^2+u^2 ≡ x^2 (mod P) なので P | x のときだけ割り切れ、gcd(x,u) != 1 になる。
         */
        if (U_VAL % p == 0)
            continue;
        slot_t lp = to_slot((float)log((double)p));   /* 配列への加算値 [ClaudeCode加筆] */
        uint64_t t = sqrt_minus1_mod_p(p);
        uint64_t m = p;
        for (;;) {
            /* 解は t と m-t の2個 */
            *max_power_cells += 2;
            /* 初期値パターンに含めた素数 (primes[0..npat-1]) の P^1 は作らない [ClaudeCode加筆] */
            /* 5 は 5^PATTERN_POW5 までパターンで扱う [ClaudeCode加筆] */
            int in_pat = (i < npat) &&
                         (m == p || (p == 5 && m <= (uint64_t)(PATTERN_POW5 == 1 ? 5 :
                                                     PATTERN_POW5 == 2 ? 25 : 125)));
            if (!in_pat) {
                if (n + 2 > cap) {
                    cap *= 2;
                    r = realloc(r, cap * sizeof(*r));
                    if (r == NULL) {
                        fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
                        exit(EXIT_FAILURE);
                    }
                }
                /*
                 * x^2+u^2 ≡ 0 (mod P^n) の解は x ≡ ±t*u (mod P^n) [ClaudeCode加筆] (依頼内容7)
                 * (t*u)^2 + u^2 = u^2 (t^2+1) ≡ 0。u=1 なら従来どおり t。
                 */
                uint64_t tu = (U_VAL == 1) ? t : (uint64_t)((u128)t * U_VAL % m);
                r[n++] = (struct root){ tu, m, (uint32_t)p, lp };
                r[n++] = (struct root){ m - tu, m, (uint32_t)p, lp };
            }
            if (m > UINT64_MAX / p)      /* m*p >= 2^64 なら終了 */
                break;
            t = hensel_lift(t, m, p);
            m *= p;
        }
    }
    *nroots = n;
    return r;
}

/* ブロック [lo, hi] の初期セルを登録する [ClaudeCode加筆] */
static void place_cells(struct heap *h, struct heap *small, uint64_t small_limit,
                        const struct root *roots, size_t nroots, uint64_t lo, uint64_t hi)
{
    h->n = 0;
    small->n = 0;
    for (size_t k = 0; k < nroots; k++)
        push_first(h, small, small_limit, roots[k].t, roots[k].m, roots[k].prime,
                   roots[k].add, lo, hi);
}

/* ---------------- 出力 [ClaudeCode加筆] ---------------- */

/*
 * x を出力の対象にするか [ClaudeCode加筆] (依頼内容7)
 * sieve4n1u では x > u かつ gcd(x,u) == 1 の x のみ。通常版では常に 1。
 */
static inline int x_wanted(uint64_t x)
{
#ifdef EXTENDED_SEARCH
    if (x <= g_u)
        return 0;
    uint64_t a = g_u, b = x % g_u;          /* gcd(u, x mod u) */
    while (b != 0) {
        uint64_t t = a % b;
        a = b;
        b = t;
    }
    return a == 1;
#else
    (void)x;
    return 1;
#endif
}

/* 行頭の "x:" (sieve4n1u では "x/u:") を出力する [ClaudeCode加筆] */
static inline void print_x(FILE *fp, uint64_t x)
{
#ifdef EXTENDED_SEARCH
    fprintf(fp, "%llu/%llu:", (unsigned long long)x, (unsigned long long)g_u);
#else
    fprintf(fp, "%llu:", (unsigned long long)x);
#endif
}

/* 小さい配列の挿入ソート [ClaudeCode加筆] */
static void sort_u32(uint32_t *a, int n)
{
    for (int i = 1; i < n; i++) {
        uint32_t v = a[i];
        int j = i - 1;
        while (j >= 0 && a[j] > v) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = v;
    }
}

/*
 * 候補 x を検査して出力する。戻り値: 1=完全分解, 0=余因数あり [ClaudeCode加筆]
 * 余因数 (max_prime を超える素因数) が残った場合は "x:." と出力する
 * (別プログラムの仕様: 結果が怪しいときの出力)。[ClaudeCode加筆]
 * fac[] は x^2+1 を割る素数 (重複込み、2 を含む)。
 * P^n >= 2^64 の分のセルは存在しないため、念のため重複度を割り算で補正する。
 */
static int output_candidate(FILE *fp, uint64_t x, uint32_t *fac, int nf)
{
    u128 rem = (u128)x * x + (u128)U_VAL * U_VAL;    /* x^2+u^2 (u=1 なら x^2+1) [ClaudeCode加筆] */
    for (int i = 0; i < nf; i++)
        rem /= fac[i];
    sort_u32(fac, nf);

    /* 重複度の補正 (極めて稀) */
    int nf0 = nf;
    for (int i = 0; i < nf0; i++) {
        if (i > 0 && fac[i] == fac[i - 1])
            continue;
        while (rem % fac[i] == 0 && nf < MAX_FACTORS) {
            rem /= fac[i];
            fac[nf++] = fac[i];
        }
    }
    if (nf != nf0)
        sort_u32(fac, nf);

    print_x(fp, x);
    if (rem != 1) {
        /* 分解できなかった: 素因数は出力せずドットのみ [ClaudeCode加筆] */
        fputs(".\n", fp);
        return 0;
    }
    for (int i = 0; i < nf; i++) {
        if (i > 0)
            fputc(',', fp);
        fprintf(fp, "%u", fac[i]);
    }
    fputs(".\n", fp);
    return rem == 1;
}

/* ---------------- Segmented sieve [ClaudeCode加筆] ---------------- */

/*
 * 閾値の走査に使う SIMD (依頼内容5の bitmask 判定の高速化) [ClaudeCode加筆]
 * uint16 のときのみ。コンパイラの -march で AVX-512BW / AVX2 が使えれば自動で選ぶ。
 * -DNO_SIMD で無効化 (SWAR のみ)。
 */
#if SLOT_BITS == 16 && !defined(NO_SIMD) && defined(__AVX512BW__)
#define SCAN_SIMD 512
#elif SLOT_BITS == 16 && !defined(NO_SIMD) && defined(__AVX2__)
#define SCAN_SIMD 256
#else
#define SCAN_SIMD 0
#endif
/* uint8 版の閾値の走査に使う SIMD [ClaudeCode加筆] */
#if SLOT_BITS == 8 && !defined(NO_SIMD) && defined(__AVX512BW__)
#define SCAN_SIMD8 512
#elif SLOT_BITS == 8 && !defined(NO_SIMD) && defined(__AVX2__)
#define SCAN_SIMD8 256
#else
#define SCAN_SIMD8 0
#endif
#if SCAN_SIMD || SCAN_SIMD8
#include <immintrin.h>
#endif
/* 配列に書ける候補番号+1 の上限 (float は 2^24 まで整数を正確に表せる) [ClaudeCode加筆] */
#if SLOT_BITS == 32
#define MARK_MAX (1u << 24)
#else
#define MARK_MAX ((1u << SLOT_BITS) - 1)
#endif
#if SEG_SIZE % 8 != 0
#error "SEG_SIZE must be a multiple of 8"
#endif


/*
 * 整数版: 要素ごとの加算 (要素間で桁上がりしない, mod 2^SLOT_BITS) [ClaudeCode加筆]
 */
#if SLOT_BITS != 32
static inline uint64_t lane_add(uint64_t a, uint64_t b)
{
    return ((a & ~LANE_H) + (b & ~LANE_H)) ^ ((a ^ b) & LANE_H);
}
#endif

/* 第2パスで集める (候補番号, 素数) の組 [ClaudeCode加筆] */
struct hit {
    uint32_t cid;
    uint32_t prime;
};

/* hit 配列 (可変長) [ClaudeCode加筆] */
struct hit_vec {
    struct hit *a;
    size_t n, cap;
};

static void hit_push(struct hit_vec *v, uint32_t cid, uint32_t prime)
{
    if (v->n == v->cap) {
        v->cap = v->cap ? v->cap * 2 : 4096;
        v->a = realloc(v->a, v->cap * sizeof(*v->a));
        if (v->a == NULL) {
            fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
            exit(EXIT_FAILURE);
        }
    }
    v->a[v->n].cid = cid;
    v->a[v->n].prime = prime;
    v->n++;
}

/* 作業領域 [ClaudeCode加筆] */
struct seg_work {
    slot_t *slot;             /* 小型の配列 [SEG_SIZE] */
    uint32_t *next_off;       /* small[k] の第1パス終了位置 (区間先頭からの距離) [ClaudeCode加筆] */
    size_t next_cap;
    uint32_t *cand_pos;       /* 候補の区間内位置 (昇順) [SEG_SIZE] */
    uint32_t *cand_cnt;       /* 候補ごとの素因数の個数 [SEG_SIZE+1] */
    struct hit_vec qhit;      /* QUEUE 由来の当たり (区間内) */
    struct hit_vec hits;      /* 第2パスで集めた当たり */
    struct hit *sorted;       /* 候補番号順に並べ替えた当たり */
    size_t sorted_cap;
    float *logtab;            /* logtab[p] = (float)log(p)  (p <= max_prime) */
    /* 依頼内容3: 初期値パターン [ClaudeCode加筆] */
    slot_t *pat;              /* pat[r] = x≡r (mod period) のときの log 合計。長さ period+SEG_SIZE */
    uint8_t *pat_mask;        /* pat_mask[r] = x^2+1 を割るパターン素数のビット集合 [period] */
    uint64_t period;          /* 2 * (パターン素数の積) */
    uint32_t pat_prime[8];    /* bit j の素数 (bit0 = 2) */
    uint32_t pat_mod[8];      /* bit j の法 (素数またはそのべき 5^k) [ClaudeCode加筆] */
    int npat_bits;
#ifdef SIEVE_SUBTRACT
    uint8_t sub_th;           /* 残りの値がこれ以下なら候補 (SUB_BIAS 込み) [ClaudeCode加筆] */
#endif
};

/* 統計 [ClaudeCode加筆] */
struct stats {
    uint64_t n_seg, n_visit, n_cand, n_out, n_complete;
};

/* 区間内位置 pos の候補番号を2分探索で求める。候補でなければ -1 [ClaudeCode加筆] */
static inline int64_t find_cand(const uint32_t *pos, uint32_t n, uint32_t i)
{
    uint32_t a = 0, b = n;
    while (a < b) {
        uint32_t m = (a + b) / 2;
        if (pos[m] < i)
            a = m + 1;
        else
            b = m;
    }
    return (a < n && pos[a] == i) ? (int64_t)a : -1;
}

/* ---------------- 案3: バケツ方式 (-t2) [ClaudeCode加筆] ---------------- */

/*
 * -t2 の区間の大きさ (2 の SEG2_BITS 乗)。既定 2^15 = 32768 要素 (uint16 で 64KB)。
 * 2^14 (32KB) なら L1 に収まるが、区間ごとの固定費が増え実測では 2^15 が最速。[ClaudeCode加筆]
 * P^n <= SEG2_SIZE のセルは配列側 (-t1 と同じ直接フルイ)、
 * SEG2_SIZE < P^n <= BUCKET_MAX のセルはバケツ、それより大きいセルは QUEUE で扱う。
 */
#ifndef SEG2_BITS
#define SEG2_BITS 15
#endif
#define SEG2_SIZE (1u << SEG2_BITS)
#define SEG2_MASK (SEG2_SIZE - 1u)
#ifndef BUCKET_MAX
#define BUCKET_MAX (1ull << 20)
#endif
#if SEG2_SIZE > SEG_SIZE
#error "SEG2_SIZE must be <= SEG_SIZE"
#endif

/*
 * バケツの要素: 区間内の位置 (下位 SEG2_BITS ビット) とセル番号 (上位ビット) を
 * 32bit に詰めたもの (メモリの読み書きを減らすため) [ClaudeCode加筆]
 */
typedef uint32_t bentry_t;
#define BENTRY(off, idx) ((uint32_t)(off) | ((uint32_t)(idx) << SEG2_BITS))
#define BENTRY_OFF(v)    ((v) & SEG2_MASK)
#define BENTRY_IDX(v)    ((v) >> SEG2_BITS)
#define BUCKET_MAX_CELLS (1ull << (32 - SEG2_BITS))

struct bvec {
    bentry_t *a;
    size_t n, cap;
};

/*
 * バケツ [ClaudeCode加筆]
 * b[(cur + k) % nb] に、k 区間先で当たるセルを入れておく (循環バッファ)。
 * P^n <= BUCKET_MAX なので、次に当たるのは高々 BUCKET_MAX/SEG2_SIZE+1 区間先。
 * セルの情報 (P^n, P, 加算値) はセル番号で引く配列に持つ。
 */
struct buckets {
    uint32_t nb;              /* バケツの個数 (2 の累乗。剰余をビットマスクで求めるため) */
    uint32_t nb_mask;         /* nb - 1 */
    uint32_t cur;             /* 現在の区間のバケツ */
    struct bvec *b;
    uint64_t *step;           /* P^n */
    uint32_t *prime;          /* P */
    slot_t *add;              /* log(P) の加算値 */
    size_t ncell, capcell;
};

static void bvec_push(struct bvec *v, uint32_t off, uint32_t idx)
{
    if (v->n == v->cap) {
        v->cap = v->cap ? v->cap * 2 : 256;
        v->a = realloc(v->a, v->cap * sizeof(*v->a));
        if (v->a == NULL) {
            fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
            exit(EXIT_FAILURE);
        }
    }
    v->a[v->n++] = BENTRY(off, idx);
}

static void buckets_init(struct buckets *bk)
{
    memset(bk, 0, sizeof(*bk));
    /* 必要な個数 BUCKET_MAX/SEG2_SIZE+2 以上の 2 の累乗 [ClaudeCode加筆] */
    uint64_t need = BUCKET_MAX / SEG2_SIZE + 2;
    bk->nb = 1;
    while (bk->nb < need)
        bk->nb <<= 1;
    bk->nb_mask = bk->nb - 1;
    bk->b = calloc(bk->nb, sizeof(*bk->b));
    if (bk->b == NULL) {
        fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
        exit(EXIT_FAILURE);
    }
}

static void buckets_free(struct buckets *bk)
{
    for (uint32_t i = 0; i < bk->nb; i++)
        free(bk->b[i].a);
    free(bk->b);
    free(bk->step);
    free(bk->prime);
    free(bk->add);
}

/* セルをバケツに登録する。pos はブロック先頭 (区間0の先頭) からの距離 [ClaudeCode加筆] */
static void buckets_add_cell(struct buckets *bk, uint64_t step, uint32_t prime, slot_t add,
                             uint64_t pos)
{
    if (bk->ncell >= BUCKET_MAX_CELLS) {         /* SEG2_BITS が大き過ぎる場合 */
        fprintf(stderr, "%s: too many bucket cells (reduce SEG2_BITS)\n", PROGRAM_NAME);
        exit(EXIT_FAILURE);
    }
    if (bk->ncell == bk->capcell) {
        bk->capcell = bk->capcell ? bk->capcell * 2 : 4096;
        bk->step = realloc(bk->step, bk->capcell * sizeof(*bk->step));
        bk->prime = realloc(bk->prime, bk->capcell * sizeof(*bk->prime));
        bk->add = realloc(bk->add, bk->capcell * sizeof(*bk->add));
        if (bk->step == NULL || bk->prime == NULL || bk->add == NULL) {
            fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
            exit(EXIT_FAILURE);
        }
    }
    uint32_t idx = (uint32_t)bk->ncell++;
    bk->step[idx] = step;
    bk->prime[idx] = prime;
    bk->add[idx] = add;
    uint64_t seg = pos >> SEG2_BITS;          /* pos < P^n <= BUCKET_MAX なので seg < nb */
    bvec_push(&bk->b[(bk->cur + seg) & bk->nb_mask], (uint32_t)(pos & SEG2_MASK), idx);
}

/*
 * -t2 用: ブロック [lo, hi] の初期セルを、配列・バケツ・QUEUE に振り分けて登録する [ClaudeCode加筆]
 */
static void place_cells_bucket(struct heap *h, struct heap *small, struct buckets *bk,
                               const struct root *roots, size_t nroots,
                               uint64_t lo, uint64_t hi)
{
    h->n = 0;
    small->n = 0;
    for (uint32_t i = 0; i < bk->nb; i++)
        bk->b[i].n = 0;
    bk->ncell = 0;
    bk->cur = 0;
    for (size_t k = 0; k < nroots; k++) {
        const struct root *r = &roots[k];
        uint64_t m = r->m;
        uint64_t rm = lo % m;
        uint64_t d = (r->t >= rm) ? (r->t - rm) : (r->t + (m - rm));
        if (d > hi - lo)                      /* 最初の位置がブロックの外 */
            continue;
        if (m <= SEG2_SIZE) {
            struct sievel_cell c = { lo + d, m, r->prime, r->add };
            vec_push(small, c);
        } else if (m <= BUCKET_MAX) {
            buckets_add_cell(bk, m, r->prime, r->add, d);
        } else {
            struct sievel_cell c = { lo + d, m, r->prime, r->add };
            heap_push(h, c);
        }
    }
}

/*
 * 区間 [lo, lo+len-1] を処理する [ClaudeCode加筆]
 *  初期化: 素数 2,5^2,13,17,29 の log を含むパターンを memcpy (依頼内容3)。
 *  第1パス: small[] のセルで slot[] に log(P) を加算 (配列を直接フルイにかける)。
 *           QUEUE からは区間内の x のセルだけ pop して加算し、当たりを qhit に記録。
 *  粗い候補判定: 区間先頭の閾値 (少し緩めたもの) を超える x を候補にする。
 *           整数版はバイアスを足して最上位ビットを uint64_t 単位で調べる (依頼内容5)。
 *  第2パス: 候補がある場合のみ、small[] のセルで再度フルイをかけ、
 *           候補位置に当たった素数を集める。QUEUE 由来は qhit から集める。
 *  正確な判定: 集めた素因数の log の合計 (float) > log(x^2+1)*0.9 なら出力。
 *  最後に small[] の次の位置を更新し、e を超えるセルを削除する。
 *  bk != NULL (-t2) のときは、現在の区間のバケツのセルも第1パス・第2パスで加算・照合し、
 *  最後に次に当たる区間のバケツへ移す。[ClaudeCode加筆]
 */
static void process_segment(FILE *out, uint64_t lo, uint64_t len, uint64_t e,
                            struct heap *small, struct heap *h,
                            struct seg_work *w, struct stats *st, struct buckets *bk)
{
    slot_t *slot = w->slot;

#ifdef SIEVE_SUBTRACT
    /*
     * 引いていく実装: 初期値は x の偶奇で決まる2周期の値 [ClaudeCode加筆]
     * (奇数 x の x^2+1 はちょうど1回 2 で割り切れるので log 2 を除いておく)
     */
    {
        double xh = (double)(lo + len - 1);
        double lh = LOG_SCALE * log(xh * xh + 1.0);
        uint8_t ce = (uint8_t)((int)ceil(lh) + SUB_BIAS);
        uint8_t co = (uint8_t)((int)ceil(lh - LOG_SCALE * log(2.0)) + SUB_BIAS);
        uint8_t a0 = (lo & 1) ? co : ce, a1 = (lo & 1) ? ce : co;
        /* 2バイトの組を 64bit 単位で書き込む (SEG_SIZE は 8 の倍数。端数は1バイトずつ) */
        const uint64_t wv = (uint64_t)(a0 | (a1 << 8)) * 0x0001000100010001ull;
        uint64_t i = 0;
#if SCAN_SIMD8 == 512
        const __m512i vw = _mm512_set1_epi64((long long)wv);   /* -O2 では自動ベクトル化されないため */
        for (; i + 64 <= len; i += 64)
            _mm512_storeu_si512((void *)(slot + i), vw);
#elif SCAN_SIMD8 == 256
        const __m256i vw = _mm256_set1_epi64x((long long)wv);
        for (; i + 32 <= len; i += 32)
            _mm256_storeu_si256((__m256i *)(slot + i), vw);
#endif
        for (; i + 8 <= len; i += 8)
            memcpy(slot + i, &wv, 8);
        for (; i < len; i++)
            slot[i] = (i & 1) ? a1 : a0;
    }
#define SIEVE_OP(dst, v) ((dst) -= (v))
#else
    /* 依頼内容3: 素数 2,5,13,... の log を含む初期値パターンをコピー [ClaudeCode加筆] */
    memcpy(slot, w->pat + lo % w->period, len * sizeof(*slot));
#define SIEVE_OP(dst, v) ((dst) += (v))
#endif
    w->qhit.n = 0;

    /* 第1パス: 配列で直接フルイ */
    if (w->next_cap < small->n) {
        free(w->next_off);
        w->next_cap = small->n;
        w->next_off = malloc(w->next_cap * sizeof(*w->next_off));
        if (w->next_off == NULL) {
            fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
            exit(EXIT_FAILURE);
        }
    }
    for (size_t k = 0; k < small->n; k++) {
        const struct sievel_cell *c = &small->a[k];
        uint64_t i = c->x - lo;                /* c->x >= lo は保証されている */
        const uint64_t step = c->step;
        const slot_t add = c->add;
        for (; i < len; i += step)
            SIEVE_OP(slot[i], add);
        /* ループの終了位置 = 次の区間以降で最初に当たる位置 (割り算が不要になる) [ClaudeCode加筆] */
        w->next_off[k] = (uint32_t)i;          /* i < len + step <= 2*SEG_SIZE */
    }
    /*
     * 第1パス: バケツ (-t2) [ClaudeCode加筆]
     * 加算と同時に、次に当たる区間のバケツへ移す (次の位置 = 区間内の位置 + P^n >= SEG2_SIZE
     * なので必ず後の区間。現在のバケツは第2パスで使うので、最後に空にする)。
     * e を超えたら捨てる。最終区間 (len < SEG2_SIZE) では全て e を超えるので捨てられる。
     */
    if (bk != NULL) {
        const struct bvec *bv = &bk->b[bk->cur];
        const slot_t *add = bk->add;
        const uint64_t step_lim = e - lo;
        for (size_t k = 0; k < bv->n; k++) {
            bentry_t v = bv->a[k];
            uint32_t off = BENTRY_OFF(v), idx = BENTRY_IDX(v);
            SIEVE_OP(slot[off], add[idx]);
            uint64_t noff = off + bk->step[idx];
            if (noff <= step_lim)
                bvec_push(&bk->b[(bk->cur + (uint32_t)(noff >> SEG2_BITS)) & bk->nb_mask],
                          (uint32_t)(noff & SEG2_MASK), idx);
        }
    }
    /* 第1パス: QUEUE (P^n > SEG_SIZE) */
    while (h->n > 0 && h->a[0].x - lo < len && h->a[0].x >= lo) {
        struct sievel_cell c = h->a[0];
        uint64_t i = c.x - lo;
        SIEVE_OP(slot[i], c.add);
        hit_push(&w->qhit, (uint32_t)i, c.prime);   /* 一旦 位置 を記録 */
        if (c.step > e - c.x) {
            heap_pop(h);
        } else {
            c.x += c.step;
            heap_replace_top(h, c);
        }
    }

    /* 粗い候補判定 (区間先頭の閾値。区間内で閾値は増加するので取りこぼさない) */
    double xlo = (double)lo;
    const double uu = (double)U_VAL * (double)U_VAL;   /* u^2 (通常版は 1) [ClaudeCode加筆] */
    double thr_lo = log(xlo * xlo + uu) * THRESHOLD_RATIO;
    uint32_t ncand = 0;
#if SLOT_BITS == 32
    const float thr_f = (float)thr_lo * 0.9999f;
#define IS_CAND(v) ((v) > thr_f)
    for (uint32_t i = 0; i < len; i++)
        if (IS_CAND(slot[i]))
            w->cand_pos[ncand++] = i;
#elif SLOT_BITS == 8 && defined(SIEVE_SUBTRACT)
    /*
     * 引いていく実装: 残り v <= sub_th を候補とする [ClaudeCode加筆]
     * (最上位ビットによる判定は、初期値+バイアスが 255 を超えない x < 約5*10^16 でしか
     *  使えないため、AVX-512BW の符号なし比較 (cmple) をそのまま使う)
     */
    (void)thr_lo;
    const uint8_t TH = w->sub_th;
#define IS_CAND(v) ((uint8_t)(v) <= TH)
    {
        uint32_t i = 0;
#if SCAN_SIMD8 == 512
        const __m512i vt = _mm512_set1_epi8((char)TH);
        for (; i + 64 <= len; i += 64) {
            __m512i v = _mm512_loadu_si512((const void *)(slot + i));
            uint64_t m = _mm512_cmple_epu8_mask(v, vt);
            while (m) {
                w->cand_pos[ncand++] = i + (uint32_t)__builtin_ctzll(m);
                m &= m - 1;
            }
        }
#elif SCAN_SIMD8 == 256
        /* v <= TH <=> min(v, TH) == v [ClaudeCode加筆] */
        const __m256i vt = _mm256_set1_epi8((char)TH);
        for (; i + 32 <= len; i += 32) {
            __m256i v = _mm256_loadu_si256((const __m256i *)(slot + i));
            uint32_t m = (uint32_t)_mm256_movemask_epi8(_mm256_cmpeq_epi8(_mm256_min_epu8(v, vt), v));
            while (m) {
                w->cand_pos[ncand++] = i + (uint32_t)__builtin_ctz(m);
                m &= m - 1;
            }
        }
#endif
        for (; i < len; i++)            /* SIMD が無い場合、および端数 */
            if (IS_CAND(slot[i]))
                w->cand_pos[ncand++] = i;
    }
#elif SLOT_BITS == 8
    /*
     * uint8 版: 和は 255 を超えない (折り返さない) ので v >= T8 を直接比較する [ClaudeCode加筆]
     * T8 は丸め誤差を見込んで 2 だけ下げる (uint16 版と同じ)。区間内で閾値は増加するので取りこぼさない。
     */
    int64_t T8i = (int64_t)floor(thr_lo * LOG_SCALE) - 2;
    if (T8i < 0)
        T8i = 0;
    const uint8_t T8 = (uint8_t)T8i;
#define IS_CAND(v) ((uint8_t)(v) >= T8)
    {
        uint32_t i = 0;
#if SCAN_SIMD8 == 512
        /* AVX-512BW: 64要素ずつ符号なし比較 [ClaudeCode加筆] */
        const __m512i vt = _mm512_set1_epi8((char)T8);
        for (; i + 64 <= len; i += 64) {
            __m512i v = _mm512_loadu_si512((const void *)(slot + i));
            uint64_t m = _mm512_cmpge_epu8_mask(v, vt);
            while (m) {
                w->cand_pos[ncand++] = i + (uint32_t)__builtin_ctzll(m);
                m &= m - 1;
            }
        }
#elif SCAN_SIMD8 == 256
        /* AVX2: 32要素ずつ。v >= T8 <=> max(v, T8) == v [ClaudeCode加筆] */
        const __m256i vt = _mm256_set1_epi8((char)T8);
        for (; i + 32 <= len; i += 32) {
            __m256i v = _mm256_loadu_si256((const __m256i *)(slot + i));
            uint32_t m = (uint32_t)_mm256_movemask_epi8(_mm256_cmpeq_epi8(_mm256_max_epu8(v, vt), v));
            while (m) {
                w->cand_pos[ncand++] = i + (uint32_t)__builtin_ctz(m);
                m &= m - 1;
            }
        }
#endif
        for (; i < len; i++)            /* SIMD が無い場合、および端数 */
            if (IS_CAND(slot[i]))
                w->cand_pos[ncand++] = i;
    }
#else
    /*
     * 整数の和 v が T 以上か <=> (v + 2^(b-1) - T) の最上位ビットが立つ [ClaudeCode加筆]
     * (b = SLOT_BITS, mod 2^b)。T は丸め誤差を見込んで 2 だけ下げる。
     */
    const int64_t T = (int64_t)floor(thr_lo * LOG_SCALE) - 2;
    const slot_t bias = (slot_t)((1u << (SLOT_BITS - 1)) - (uint64_t)T);
    const uint64_t bias_w = (uint64_t)bias * LANE_ONE;
    /*
     * 折り返しの検査 [ClaudeCode加筆]
     * 正しく判定できるのは (整数の和 - T) が 0..2^(b-1)-1 に収まる場合。
     * 和 <= LOG_SCALE*log(x^2+1) + (素因数の個数) なので、区間末尾の x で上限を見積もり、
     * 収まらない区間 (x が小さく区間内で閾値が大きく変わる場合。n >= 10^9 では起きない) は
     * 全要素を候補にする (正しいが遅い)。
     */
    double xhi = (double)(lo + len - 1);
    double logn_hi = log(xhi * xhi + uu);
    double over = LOG_SCALE * logn_hi - (double)T + floor(logn_hi / log(5.0)) + 2.0;
    const int all_cand = !(over < (double)(1u << (SLOT_BITS - 1)));
#define IS_CAND(v) (all_cand || ((slot_t)((v) + bias) >> (SLOT_BITS - 1)))
    if (all_cand) {
        for (uint32_t i = 0; i < len; i++)
            w->cand_pos[ncand++] = i;
    } else {
        uint32_t i = 0;
#if SCAN_SIMD == 512
        /*
         * AVX-512BW: 32要素ずつバイアスを足し、最上位ビットをマスクで取り出す [ClaudeCode加筆]
         * (加算は mod 2^16 なので SWAR の lane_add と同じ結果)
         */
        const __m512i vb = _mm512_set1_epi16((short)bias);
        for (; i + 32 <= len; i += 32) {
            __m512i v = _mm512_add_epi16(_mm512_loadu_si512((const void *)(slot + i)), vb);
            uint32_t m = (uint32_t)_mm512_movepi16_mask(v);
            while (m) {
                w->cand_pos[ncand++] = i + (uint32_t)__builtin_ctz(m);
                m &= m - 1;
            }
        }
#elif SCAN_SIMD == 256
        /*
         * AVX2: 16要素ずつ。movemask はバイト単位なので、各要素の上位バイト
         * (奇数番目のビット) だけを取り出す [ClaudeCode加筆]
         */
        const __m256i vb = _mm256_set1_epi16((short)bias);
        for (; i + 16 <= len; i += 16) {
            __m256i v = _mm256_add_epi16(_mm256_loadu_si256((const __m256i *)(slot + i)), vb);
            uint32_t m = (uint32_t)_mm256_movemask_epi8(v) & 0xAAAAAAAAu;
            while (m) {
                w->cand_pos[ncand++] = i + (uint32_t)__builtin_ctz(m) / 2;
                m &= m - 1;
            }
        }
#endif
        /* SWAR (SIMD が無い場合、および SIMD の端数) */
        for (; i < len; i += LANES) {
            uint64_t word;
            memcpy(&word, slot + i, sizeof(word));   /* SEG_SIZE は LANES の倍数 */
            uint64_t hit = lane_add(word, bias_w) & LANE_H;
            if (hit == 0)
                continue;                            /* 4 (8) 要素まとめて候補なし */
            for (uint32_t j = 0; j < LANES && i + j < len; j++)
                if (IS_CAND(slot[i + j]))
                    w->cand_pos[ncand++] = i + j;
        }
    }
#endif
    st->n_cand += ncand;

    /*
     * 既定 (-f なし): 第2パスを省略し、候補をそのまま "x:." と出力する [ClaudeCode加筆]
     * 候補は粗い判定 (区間先頭の閾値、整数化の誤差の余裕込み) によるもので、
     * 取りこぼしは無いが、正確な判定では除かれる x も少し含まれる。
     */
    if (!g_factor_output) {
        for (uint32_t c = 0; c < ncand; c++) {
            uint64_t x = lo + w->cand_pos[c];
            if (!x_wanted(x))               /* sieve4n1u: x > u かつ gcd(x,u)=1 のみ [ClaudeCode加筆] */
                continue;
            print_x(out, x);
            fputs(".\n", out);
            st->n_out++;
        }
    } else if (ncand > 0) {
        /*
         * 配列を候補番号の表に書き換える [ClaudeCode加筆]
         * slot[i] = 候補番号+1 (候補でなければ 0)。slot_t で表せる個数を超える場合
         * (uint8 で 255 個以上など) は書き換えず、2分探索で候補番号を求める。
         */
        const int use_marker = (ncand < MARK_MAX);
        if (use_marker) {
            memset(slot, 0, len * sizeof(*slot));
            for (uint32_t c = 0; c < ncand; c++)
                slot[w->cand_pos[c]] = (slot_t)(c + 1);
        }

        /* 第2パス: 候補に当たる素数を集める */
        w->hits.n = 0;
        for (size_t k = 0; k < small->n; k++) {
            const struct sievel_cell *c = &small->a[k];
            uint64_t i = c->x - lo;
            const uint64_t step = c->step;
            const uint32_t p = c->prime;
            if (use_marker) {
                for (; i < len; i += step) {
                    slot_t v = slot[i];
                    if (v != 0)
                        hit_push(&w->hits, (uint32_t)v - 1, p);
                }
            } else {
                for (; i < len; i += step) {
                    if (IS_CAND(slot[i])) {
                        int64_t cid = find_cand(w->cand_pos, ncand, (uint32_t)i);
                        hit_push(&w->hits, (uint32_t)cid, p);
                    }
                }
            }
        }
        for (size_t k = 0; k < w->qhit.n; k++) {
            uint32_t i = w->qhit.a[k].cid;
            if (use_marker) {
                slot_t v = slot[i];
                if (v != 0)
                    hit_push(&w->hits, (uint32_t)v - 1, w->qhit.a[k].prime);
            } else if (IS_CAND(slot[i])) {
                int64_t cid = find_cand(w->cand_pos, ncand, i);
                hit_push(&w->hits, (uint32_t)cid, w->qhit.a[k].prime);
            }
        }
        /* 第2パス: バケツ (-t2) [ClaudeCode加筆] */
        if (bk != NULL) {
            const struct bvec *bv = &bk->b[bk->cur];
            for (size_t k = 0; k < bv->n; k++) {
                uint32_t i = BENTRY_OFF(bv->a[k]);
                uint32_t p = bk->prime[BENTRY_IDX(bv->a[k])];
                if (use_marker) {
                    slot_t v = slot[i];
                    if (v != 0)
                        hit_push(&w->hits, (uint32_t)v - 1, p);
                } else if (IS_CAND(slot[i])) {
                    int64_t cid = find_cand(w->cand_pos, ncand, i);
                    hit_push(&w->hits, (uint32_t)cid, p);
                }
            }
        }
#undef IS_CAND

        /* 候補番号ごとに数え分け (counting sort) */
        uint32_t *cnt = w->cand_cnt;
        memset(cnt, 0, (ncand + 1) * sizeof(*cnt));
        for (size_t k = 0; k < w->hits.n; k++)
            cnt[w->hits.a[k].cid + 1]++;
        for (uint32_t c = 0; c < ncand; c++)
            cnt[c + 1] += cnt[c];
        if (w->sorted_cap < w->hits.n) {
            free(w->sorted);
            w->sorted_cap = w->hits.n * 2;
            w->sorted = malloc(w->sorted_cap * sizeof(*w->sorted));
            if (w->sorted == NULL) {
                fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
                exit(EXIT_FAILURE);
            }
        }
        for (size_t k = 0; k < w->hits.n; k++)
            w->sorted[cnt[w->hits.a[k].cid]++] = w->hits.a[k];
        /* cnt[c] は候補 c の終端になった。開始は c>0 なら cnt[c-1] */

        uint32_t fac[MAX_FACTORS];
        uint32_t begin = 0;
        for (uint32_t c = 0; c < ncand; c++) {
            uint32_t end = cnt[c];
            int nf = 0;
            for (uint32_t k = begin; k < end && nf < MAX_FACTORS - 8; k++)
                fac[nf++] = w->sorted[k].prime;
            begin = end;
            uint64_t x = lo + w->cand_pos[c];
            /* パターン素数 (2,5,13,...) は x mod period の表から求める [ClaudeCode加筆] */
            uint8_t mk = w->pat_mask[x % w->period];
            for (int b = 0; b < w->npat_bits; b++)
                if (mk & (1u << b))
                    fac[nf++] = w->pat_prime[b];
            /* 正確な判定: 素因数の log の和 > log(x^2+1)*0.9 [ClaudeCode加筆] */
            float sum = 0.0f;
            for (int k = 0; k < nf; k++)
                sum += w->logtab[fac[k]];
            double xd = (double)x;
            if ((double)sum > log(xd * xd + uu) * THRESHOLD_RATIO && x_wanted(x)) {
                st->n_out++;
                st->n_complete += output_candidate(out, x, fac, nf);
            }
        }
    }

    /*
     * small[] の次の位置を更新。e を超えたものは削除 [ClaudeCode加筆]
     * 第1パスで保存した終了位置を使う (従来は 64bit の割り算で求めていた)。
     * lo + off > e の判定は off > e - lo で行う (オーバーフロー回避)。
     */
    for (size_t k = 0; k < small->n; ) {
        uint64_t off = w->next_off[k];
        if (off > e - lo) {
            small->a[k] = small->a[--small->n];       /* 削除 */
            w->next_off[k] = w->next_off[small->n];
            continue;
        }
        small->a[k].x = lo + off;
        k++;
    }

    /* 現在のバケツを空にして次の区間へ (-t2。中身は第1パスで移し済み) [ClaudeCode加筆] */
    if (bk != NULL) {
        bk->b[bk->cur].n = 0;
        bk->cur = (bk->cur + 1) & bk->nb_mask;
    }
    st->n_seg++;
#undef SIEVE_OP
}

/* ---------------- 方式 0: QUEUE のみ (デバッグ用, -t0) [ClaudeCode加筆] ---------------- */

/*
 * 依頼内容1 の方式。全てのセルを優先順位付きQUEUE で管理し、
 * 同一 x のセルを全て pop して log を合計する。[ClaudeCode加筆]
 */
static void run_queue_only(FILE *out, uint64_t e, struct heap *h, struct stats *st,
                           const float *logtab)
{
    const float log2f_ = (float)log(2.0);
    uint32_t fac[MAX_FACTORS];

    while (h->n > 0) {
        uint64_t x = h->a[0].x;
        float sum = 0.0f;
        int nf = 0;

        /* 同一 x のセルを全て pop して log を合計 */
        while (h->n > 0 && h->a[0].x == x) {
            struct sievel_cell c = h->a[0];
            sum += logtab[c.prime];            /* log(P) は表から (構造体は整数値のみ) [ClaudeCode加筆] */
            if (nf < MAX_FACTORS - 1)
                fac[nf++] = c.prime;
            if (c.step > e - c.x) {            /* x+P^n > e (オーバーフロー回避の書き方) */
                heap_pop(h);                   /* 範囲外になるので捨てる */
            } else {
                c.x += c.step;
                heap_replace_top(h, c);        /* P^n を加算して再 push */
            }
        }
        st->n_visit++;

        /* 素数2の調整: x が奇数なら x^2+1 は 2 でちょうど1回割り切れる */
        /* x^2+u^2 では x, u が両方奇数のとき (u=1 なら従来どおり) [ClaudeCode加筆] */
        if ((x & 1) && (U_VAL & 1)) {
            sum += log2f_;
            fac[nf++] = 2;
        }

        double xd = (double)x;
        if ((double)sum > log(xd * xd + (double)U_VAL * (double)U_VAL) * THRESHOLD_RATIO
            && x_wanted(x)) {
            st->n_cand++;
            st->n_out++;
            if (g_factor_output) {
                st->n_complete += output_candidate(out, x, fac, nf);
            } else {
                print_x(out, x);            /* [ClaudeCode加筆] */
                fputs(".\n", out);
            }
        }
    }
}

/* ---------------- 方式 1: Segmented sieve (既定, -t1) [ClaudeCode加筆] ---------------- */

/*
 * 初期値パターンの作成 [ClaudeCode加筆]
 * 素数2 と primes[0..npat-1] (5,13,17,...) について、x mod period ごとの log 合計と
 * 割り切る素数のビット集合を作る。pat は区間の先頭位置から SEG_SIZE 個を
 * 1回の memcpy で取れるよう、長さ period+SEG_SIZE にして周期的に延長しておく。
 */
static void build_pattern(struct seg_work *w, const uint32_t *primes, size_t npat)
{
    uint64_t period = 2;
    int nb = 0;
    w->pat_prime[nb] = 2;
    w->pat_mod[nb++] = 2;
    for (size_t j = 0; j < npat; j++) {
        uint32_t p = primes[j];
        uint32_t m = p;
        int kmax = (p == 5) ? PATTERN_POW5 : 1;   /* 5 は 5^k まで [ClaudeCode加筆] */
        for (int k = 1; k <= kmax; k++, m *= p) {
            w->pat_prime[nb] = p;
            w->pat_mod[nb++] = m;
        }
        period *= m / p;                          /* 最後の法 p^kmax を掛ける */
    }
    w->npat_bits = nb;
    w->period = period;
    w->pat = malloc((period + SEG_SIZE) * sizeof(slot_t));
    w->pat_mask = malloc(period);
    if (w->pat == NULL || w->pat_mask == NULL) {
        fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
        exit(EXIT_FAILURE);
    }
    for (uint64_t r = 0; r < period; r++) {
        slot_t v = 0;
        uint8_t mk = 0;
        for (int b = 0; b < w->npat_bits; b++) {
            uint64_t m = w->pat_mod[b];
            uint64_t rr = r % m;
            /*
             * x^2+u^2 ≡ 0 (mod m) [ClaudeCode加筆] (依頼内容7)
             * 素数2: x, u が両方奇数のときのみ (u 偶数なら x 偶数で gcd != 1)。
             * P | u の素数は印を付けない (gcd != 1 の x にしか当たらないため)。
             */
            int hit;
            if (m == 2)
                hit = (rr == 1) && (U_VAL & 1);
            else
                hit = (U_VAL % w->pat_prime[b] != 0) &&
                      ((rr * rr + (U_VAL % m) * (U_VAL % m)) % m == 0);
            if (hit) {
                v += to_slot((float)log((double)w->pat_prime[b]));
                mk |= (uint8_t)(1u << b);
            }
        }
        w->pat[r] = v;
        w->pat_mask[r] = mk;
    }
    for (uint64_t i = period; i < period + SEG_SIZE; i++)
        w->pat[i] = w->pat[i % period];
}

/*
 * ブロック [lo, hi] を区間 (seglen 個) ごとに処理する [ClaudeCode加筆]
 * -t1: seglen = SEG_SIZE, bk = NULL。-t2: seglen = SEG2_SIZE, bk = バケツ。
 */
static void run_segmented(FILE *out, uint64_t lo, uint64_t hi, uint64_t seglen,
                          struct heap *small, struct heap *h, struct seg_work *w,
                          struct stats *st, struct buckets *bk)
{
    for (;;) {
        uint64_t rest = hi - lo;                /* 残り個数-1 (オーバーフロー回避) */
        uint64_t len = (rest >= seglen - 1) ? seglen : rest + 1;
        process_segment(out, lo, len, hi, small, h, w, st, bk);
        if (rest < seglen)                      /* 最終区間 (lo+len-1 == hi) */
            break;
        lo += len;
    }
}

/* ---------------- マルチスレッド (依頼内容6) [ClaudeCode加筆] ---------------- */

/* 全スレッド共通のデータ [ClaudeCode加筆] */
struct shared_ctx {
    int method;                     /* 0: QUEUE のみ, 1: Segmented sieve, 2: バケツ方式 */
    uint64_t s, e;
    uint64_t block;                 /* 1ブロックの x の個数 (SEG_SIZE の倍数) */
    uint64_t nblocks;
    const struct root *roots;       /* 根 (読み出し専用) */
    size_t nroots;
    uint64_t small_limit;           /* P^n <= small_limit は配列側 */
    struct seg_work tmpl;           /* 初期値パターンと log 表 (読み出し専用で共有) */
    atomic_uint_fast64_t next_block;   /* 次に割り当てるブロック番号 */
    atomic_uint_fast64_t done_blocks;  /* 処理済みのブロック数 */
    pthread_mutex_t mtx;            /* 終了通知用 */
    pthread_cond_t cond;
    uint64_t finished;              /* 終了したスレッド数 (mtx で保護) */
};

/* スレッドごとのデータ [ClaudeCode加筆] */
struct thread_arg {
    int id;                         /* 1 から */
    pthread_t th;
    struct shared_ctx *ctx;
    FILE *out;                      /* outNNN.dat */
    struct stats st;
    uint64_t nblocks;               /* 処理したブロック数 */
    double sec;                     /* 処理時間 */
};

static double now_sec(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void *xmalloc(size_t n)
{
    void *p = malloc(n);
    if (p == NULL) {
        fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
        exit(EXIT_FAILURE);
    }
    return p;
}

/*
 * 子スレッド [ClaudeCode加筆]
 * ブロック番号を atomic に1つずつ取り (動的割り当て)、そのブロックを処理する。
 * ブロック番号は増加順に取るので、各スレッドの出力ファイルの中は x の昇順になる。
 */
static void *worker(void *argp)
{
    struct thread_arg *ta = argp;
    struct shared_ctx *ctx = ta->ctx;
    double t0 = now_sec();

    struct seg_work w = ctx->tmpl;      /* パターン・log 表のポインタを共有 */
    w.slot = xmalloc(SEG_SIZE * sizeof(*w.slot));
    w.cand_pos = xmalloc(SEG_SIZE * sizeof(*w.cand_pos));
    w.cand_cnt = xmalloc((SEG_SIZE + 1) * sizeof(*w.cand_cnt));
    memset(&w.qhit, 0, sizeof(w.qhit));
    memset(&w.hits, 0, sizeof(w.hits));
    w.sorted = NULL;
    w.sorted_cap = 0;
    w.next_off = NULL;
    w.next_cap = 0;

    struct heap h = { NULL, 0, 0 };
    struct heap small = { NULL, 0, 0 };
    struct buckets bk;                  /* -t2 のみ使用 [ClaudeCode加筆] */
    if (ctx->method == 2)
        buckets_init(&bk);

    for (;;) {
        uint64_t b = atomic_fetch_add(&ctx->next_block, 1);
        if (b >= ctx->nblocks)
            break;
        uint64_t lo = ctx->s + b * ctx->block;
        uint64_t hi = (ctx->e - lo < ctx->block - 1) ? ctx->e : lo + ctx->block - 1;
        if (ctx->method == 2) {
            place_cells_bucket(&h, &small, &bk, ctx->roots, ctx->nroots, lo, hi);
            run_segmented(ta->out, lo, hi, SEG2_SIZE, &small, &h, &w, &ta->st, &bk);
        } else {
            place_cells(&h, &small, ctx->small_limit, ctx->roots, ctx->nroots, lo, hi);
            if (ctx->method == 0)
                run_queue_only(ta->out, hi, &h, &ta->st, w.logtab);
            else
                run_segmented(ta->out, lo, hi, SEG_SIZE, &small, &h, &w, &ta->st, NULL);
        }
        ta->nblocks++;
        atomic_fetch_add(&ctx->done_blocks, 1);
    }

    free(w.slot);
    free(w.cand_pos);
    free(w.cand_cnt);
    free(w.qhit.a);
    free(w.hits.a);
    free(w.sorted);
    free(w.next_off);
    if (ctx->method == 2)
        buckets_free(&bk);
    free(small.a);
    free(h.a);
    ta->sec = now_sec() - t0;
    /* 親スレッドに終了を通知 [ClaudeCode加筆] */
    pthread_mutex_lock(&ctx->mtx);
    ctx->finished++;
    pthread_cond_signal(&ctx->cond);
    pthread_mutex_unlock(&ctx->mtx);
    return NULL;
}

/* 現在時刻 (ローカル時刻) の文字列 [ClaudeCode加筆] */
static void time_str(char *buf, size_t n)
{
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    strftime(buf, n, "%Y-%m-%d %H:%M:%S %Z", &tm);
}

/* ---------------- メイン [ClaudeCode加筆] ---------------- */

int main(int argc, char **argv)
{
    /* オプション解析: -h, -t0/-t1 (-t 0 も可)。それ以外は位置引数 [ClaudeCode加筆] */
#ifdef LIMITED_SEARCH
    int method = 2;                 /* sieve4n1lim の既定は -t2 (実測で最速) [ClaudeCode加筆] */
#else
    int method = 1;                 /* 0: QUEUE のみ, 1: Segmented sieve (既定), 2: バケツ方式 */
#endif
#ifdef EXTENDED_SEARCH
#define NPOS 5                      /* sieve4n1u は第5引数 u [ClaudeCode加筆] */
#else
#define NPOS 4
#endif
    char *pos[NPOS];
    int npos = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            print_help(stdout);
            return EXIT_SUCCESS;
        }
    }
    for (int i = 1; i < argc; i++) {
        char *a = argv[i];
        if (strcmp(a, "-f") == 0) {         /* 素因数を出力する [ClaudeCode加筆] */
            g_factor_output = 1;
        } else if (strncmp(a, "-t", 2) == 0) {
            const char *v = a + 2;
            if (*v == '\0') {
                if (i + 1 >= argc)
                    arg_error("-t の値がありません (0, 1, 2)。",
                              "missing value for -t (0, 1 or 2).", NULL);
                v = argv[++i];
            }
            if (strcmp(v, "0") == 0)
                method = 0;
            else if (strcmp(v, "1") == 0)
                method = 1;
            else if (strcmp(v, "2") == 0)
                method = 2;
            else
                arg_error("-t の値は 0, 1, 2 のいずれかで指定してください:",
                          "the value of -t must be 0, 1 or 2:", v);
        } else if (a[0] == '-') {
            arg_error("不明なオプションです:", "unknown option:", a);
        } else {
            if (npos >= NPOS)
                arg_error("引数の個数が正しくありません。", "wrong number of arguments.", NULL);
            pos[npos++] = a;
        }
    }
    if (npos != NPOS)
        arg_error("引数の個数が正しくありません。", "wrong number of arguments.", NULL);

    uint64_t threads, s, e, max_prime;
    if (!parse_u64(pos[0], &threads) || threads < 1 || threads > MAX_THREADS)
        arg_error("スレッド数は 1 以上 999 以下の整数で指定してください:",
                  "threads must be an integer in [1, 999]:", pos[0]);
    if (!parse_num(pos[1], &s) || s < N_MIN)      /* n >= 10^9。第2引数 n (変数 s)、第3引数 m (変数 e)。指数形式も可 [ClaudeCode加筆] */
        arg_error("n は 10^9 以上 2^64-1 以下の整数 (または 1e15 のような指数形式) で指定してください:",
                  "n must be an integer in [10^9, 2^64-1] (or in a form like 1e15):", pos[1]);
    if (!parse_num(pos[2], &e))
        arg_error("m は 2^64-1 以下の整数 (または 1e15 のような指数形式) で指定してください:",
                  "m must be an integer <= 2^64-1 (or in a form like 1e15):", pos[2]);
    if (!(s < e))
        arg_error("n < m となるように指定してください。", "n must be less than m.", NULL);
    /*
     * フルイの範囲は n <= x < m (m は含まない) [ClaudeCode加筆]
     * 他のプログラムの都合による仕様。以降の処理は従来どおり閉区間 [s, e] で行うため、
     * e = m-1 とする (n < m なので s <= e)。m_arg はログ表示用。
     */
    const uint64_t m_arg = e;
    e = m_arg - 1;
    if (!parse_u64(pos[3], &max_prime) || max_prime < MAX_PRIME_MIN || max_prime > MAX_PRIME_LIMIT)
        arg_error("max_prime は 101 以上 65536 以下の整数で指定してください:",
                  "max_prime must be an integer in [101, 65536]:", pos[3]);
#ifdef LIMITED_SEARCH
    if (max_prime != LIM_MAX_PRIME)       /* sieve4n1lim は 3733 のみ [ClaudeCode加筆] */
        arg_error("sieve4n1lim の max_prime は 3733 のみ指定できます:",
                  "sieve4n1lim accepts only max_prime = 3733:", pos[3]);
#endif
#if SLOT_BITS == 8
    /* uint8 版: 和が 255 を超えないことの検査 (LOG_SCALE を -D で変えた場合) [ClaudeCode加筆] */
    if (LOG_SCALE * log(340282366920938463463374607431768211456.0) + 56.0 > 255.0) {
        fprintf(stderr, "%s: LOG_SCALE is too large for uint8 slots (must be <= 2.25)\n", PROGRAM_NAME);
        return EXIT_FAILURE;
    }
#endif
#ifdef EXTENDED_SEARCH
    /* 第5引数 u: 1 < u < 512 [ClaudeCode加筆] (依頼内容7) */
    if (!parse_u64(pos[4], &g_u) || g_u <= 1 || g_u >= U_MAX)
        arg_error("u は 1 < u < 512 の整数で指定してください:",
                  "u must be an integer with 1 < u < 512:", pos[4]);
#endif

    /* 親スレッドのログ out000.txt。既に存在すればエラー (O_EXCL で作成) [ClaudeCode加筆] */
    int fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        if (errno == EEXIST) {
            if (is_japanese())
                fprintf(stderr, "%s: エラー: %s が既に存在します。削除するか別のディレクトリで実行してください。\n",
                        PROGRAM_NAME, LOG_FILE);
            else
                fprintf(stderr, "%s: error: %s already exists. Remove it or run in another directory.\n",
                        PROGRAM_NAME, LOG_FILE);
        } else {
            fprintf(stderr, "%s: %s: %s\n", PROGRAM_NAME, LOG_FILE, strerror(errno));
        }
        return EXIT_FAILURE;
    }
    FILE *logfp = fdopen(fd, "w");
    if (logfp == NULL) {
        fprintf(stderr, "%s: %s: %s\n", PROGRAM_NAME, LOG_FILE, strerror(errno));
        return EXIT_FAILURE;
    }

    /* 子スレッドの出力ファイル out001.dat, out002.dat, ... [ClaudeCode加筆] */
    struct thread_arg *ta = calloc(threads, sizeof(*ta));
    if (ta == NULL) {
        fprintf(stderr, "%s: out of memory\n", PROGRAM_NAME);
        return EXIT_FAILURE;
    }
    for (uint64_t k = 0; k < threads; k++) {
        char name[32];
        snprintf(name, sizeof(name), DAT_FILE_FMT, (int)(k + 1));
        ta[k].id = (int)(k + 1);
        ta[k].out = fopen(name, "w");
        if (ta[k].out == NULL) {
            fprintf(stderr, "%s: %s: %s\n", PROGRAM_NAME, name, strerror(errno));
            return EXIT_FAILURE;
        }
        setvbuf(ta[k].out, NULL, _IOFBF, 1 << 20);
    }

    double t0 = now_sec();
    char tbuf[64];
    time_str(tbuf, sizeof(tbuf));
    fprintf(logfp, "# %s multi thread, method -t%d: %s\n", PROGRAM_NAME, method,
            method == 0 ? "priority queue only (debug)" :
            method == 1 ? "segmented sieve + priority queue"
                        : "segmented sieve + bucket sieve + priority queue");
    fprintf(logfp, "# start: %s\n", tbuf);
#ifdef EXTENDED_SEARCH
    /* [ClaudeCode加筆] (依頼内容7) */
    fprintf(logfp, "# extended search: x^2+u^2 with u=%llu; output only x > u and gcd(x,u)=1; "
            "primes dividing u are not sieved\n", (unsigned long long)g_u);
    fprintf(logfp, "# output: %s\n", g_factor_output
            ? "factors (-f): x/u:p1,...,pn.  or  x/u:.  if a factor > max_prime remains"
            : "candidates only: x/u:.  (factor them later)");
#else
    fprintf(logfp, "# output: %s\n", g_factor_output
            ? "factors (-f): x:p1,...,pn.  or  x:.  if a factor > max_prime remains"
            : "candidates only: x:.  (factor them later)");
#endif
    fprintf(logfp, "# threads=%llu n=%llu m=%llu max_prime=%llu  (sieve range: %llu <= x <= %llu)\n",
            (unsigned long long)threads, (unsigned long long)s,
            (unsigned long long)m_arg, (unsigned long long)max_prime,
            (unsigned long long)s, (unsigned long long)e);

    /* 共通データの準備 */
    size_t np;
    uint32_t *primes = make_primes_1mod4((uint32_t)max_prime, &np);
    /* -t0 では配列側を使わず、全セルを QUEUE に入れる */
    /* -t1 では先頭 npat 個 (5,13,...) の P^1 を初期値パターンで扱う [ClaudeCode加筆] */
    /* max_prime >= 101 なので np >= PATTERN_PRIMES (従来の np < PATTERN_PRIMES の場合の処理は削除) [ClaudeCode加筆] */
    size_t npat = (method == 0) ? 0 : PATTERN_PRIMES;
    uint64_t total_cells;
    size_t nroots;
    struct root *roots = build_roots(primes, np, npat, &nroots, &total_cells);

    struct shared_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.method = method;
    ctx.s = s;
    ctx.e = e;
    ctx.roots = roots;
    ctx.nroots = nroots;
    ctx.small_limit = (method == 0) ? 0 : SEG_SIZE;
    build_pattern(&ctx.tmpl, primes, npat);
    /* 正確な判定用の log 表 [ClaudeCode加筆] */
    ctx.tmpl.logtab = xmalloc((MAX_PRIME_LIMIT + 1) * sizeof(float));
    ctx.tmpl.logtab[0] = ctx.tmpl.logtab[1] = 0.0f;
    for (uint32_t p = 2; p <= MAX_PRIME_LIMIT; p++)
        ctx.tmpl.logtab[p] = (float)log((double)p);
#ifdef SIEVE_SUBTRACT
    /*
     * 引いていく実装の判定値 [ClaudeCode加筆]
     * d = パターン素数 (2 を除く。5 は 5^PATTERN_POW5) の積 = 5^2*13*17*29 = 160225。
     * 残り <= SUB_BIAS + ceil(LOG_SCALE*log d + 1) + SUB_MARGIN を候補とする。
     */
    double sub_logd = 0.0;
    for (int b = 1; b < ctx.tmpl.npat_bits; b++)
        sub_logd += log((double)ctx.tmpl.pat_prime[b]);
    int sub_th = SUB_BIAS + (int)ceil(LOG_SCALE * sub_logd + 1.0) + SUB_MARGIN;
    if (sub_th > 255)
        sub_th = 255;
    ctx.tmpl.sub_th = (uint8_t)sub_th;
#endif

    /*
     * ブロックの大きさ [ClaudeCode加筆]
     * 負荷が均等になるよう 1スレッドあたり約 64 ブロック以上に分ける。
     * ただし SEG_SIZE 以上 BLOCK_MAX 以下、SEG_SIZE の倍数。
     */
    uint64_t total = e - s + 1;                 /* s >= 2 なのでオーバーフローしない */
    uint64_t blk = total / (threads * 64);
    if (blk > BLOCK_MAX)
        blk = BLOCK_MAX;
    if (blk < SEG_SIZE)
        blk = SEG_SIZE;
    blk = (blk + SEG_SIZE - 1) / SEG_SIZE * SEG_SIZE;
    ctx.block = blk;
    ctx.nblocks = total / blk + (total % blk != 0);
    atomic_init(&ctx.next_block, 0);
    atomic_init(&ctx.done_blocks, 0);
    pthread_mutex_init(&ctx.mtx, NULL);
    pthread_cond_init(&ctx.cond, NULL);

    fprintf(logfp, "# primes(p=1 mod 4)=%zu  root cells(p^n<2^64)=%llu  roots used=%zu\n",
            np, (unsigned long long)total_cells, nroots);
    if (method == 2)
        fprintf(logfp, "# bucket sieve: array for p^n <= %u, buckets for p^n <= %llu, queue for larger p^n\n",
                (unsigned)SEG2_SIZE, (unsigned long long)BUCKET_MAX);
    if (method >= 1)
        fprintf(logfp, "# segment size=%u  pattern primes=2%s%s%s%s%s  slot=%s\n",
                (unsigned)(method == 2 ? SEG2_SIZE : SEG_SIZE),
                npat == 0 ? "" : PATTERN_POW5 == 1 ? ",5" : PATTERN_POW5 == 2 ? ",5^2" : ",5^3",
                npat > 1 ? ",13" : "", npat > 2 ? ",17" : "",
                npat > 3 ? ",29" : "", npat > 4 ? ",37" : "",
                SLOT_BITS == 32 ? "float" : SLOT_BITS == 16 ? "uint16" : "uint8");
#ifdef SIEVE_SUBTRACT
    if (method >= 1)
        fprintf(logfp, "# subtract sieve: d=%.0f  remaining <= %d (bias %d, margin %d, %s)\n",
                exp(sub_logd), (int)ctx.tmpl.sub_th, SUB_BIAS, SUB_MARGIN,
#ifdef SUB_FLOOR
                "floor"
#else
                "ceil"
#endif
                );
#endif
    if (method >= 1)
        fprintf(logfp, "# threshold scan=%s\n",
                SLOT_BITS == 8 ? (SCAN_SIMD8 == 512 ? "AVX-512BW (uint8 compare)" :
                                  SCAN_SIMD8 == 256 ? "AVX2 (uint8 compare)" : "scalar (uint8 compare)") :
                SCAN_SIMD == 512 ? "AVX-512BW" : SCAN_SIMD == 256 ? "AVX2" : "SWAR (uint64_t)");
    fprintf(logfp, "# block size=%llu  blocks=%llu  init=%.3fs\n",
            (unsigned long long)ctx.block, (unsigned long long)ctx.nblocks, now_sec() - t0);
    fflush(logfp);

    /* 子スレッドの起動 */
    double t1 = now_sec();
    for (uint64_t k = 0; k < threads; k++) {
        ta[k].ctx = &ctx;
        int rc = pthread_create(&ta[k].th, NULL, worker, &ta[k]);
        if (rc != 0) {
            fprintf(stderr, "%s: pthread_create: %s\n", PROGRAM_NAME, strerror(rc));
            return EXIT_FAILURE;
        }
    }

    /*
     * 全スレッドの終了を待ちながら、PROGRESS_SEC 秒ごとに進捗をログに出す [ClaudeCode加筆]
     * (条件変数で待つので、終了は即座に検知できる)
     */
    pthread_mutex_lock(&ctx.mtx);
    while (ctx.finished < threads) {
        struct timespec dl;
        clock_gettime(CLOCK_REALTIME, &dl);
        dl.tv_sec += (time_t)PROGRESS_SEC;
        int rc = 0;
        while (ctx.finished < threads && rc != ETIMEDOUT)
            rc = pthread_cond_timedwait(&ctx.cond, &ctx.mtx, &dl);
        if (ctx.finished >= threads)
            break;
        uint64_t d = atomic_load(&ctx.done_blocks);
        double el = now_sec() - t1;
        double eta = (d > 0) ? el * (double)(ctx.nblocks - d) / (double)d : 0.0;
        time_str(tbuf, sizeof(tbuf));
        fprintf(logfp, "# progress: %s  blocks %llu/%llu (%.2f%%)  elapsed=%.0fs  remaining=%.0fs\n",
                tbuf, (unsigned long long)d, (unsigned long long)ctx.nblocks,
                100.0 * (double)d / (double)ctx.nblocks, el, eta);
        fflush(logfp);
    }
    pthread_mutex_unlock(&ctx.mtx);

    struct stats tot;
    memset(&tot, 0, sizeof(tot));
    int io_error = 0;               /* 出力ファイルの書き込みエラー [ClaudeCode加筆] */
    for (uint64_t k = 0; k < threads; k++) {
        pthread_join(ta[k].th, NULL);
        if (ferror(ta[k].out) || fclose(ta[k].out) != 0) {
            fprintf(logfp, "# error: writing out%03d.dat failed: %s\n", ta[k].id, strerror(errno));
            io_error = 1;
        }
        if (g_factor_output)
            fprintf(logfp, "# thread %d: blocks=%llu  output=%llu  complete=%llu  with cofactor=%llu  time=%.3fs\n",
                    ta[k].id, (unsigned long long)ta[k].nblocks,
                    (unsigned long long)ta[k].st.n_out, (unsigned long long)ta[k].st.n_complete,
                    (unsigned long long)(ta[k].st.n_out - ta[k].st.n_complete), ta[k].sec);
        else
            fprintf(logfp, "# thread %d: blocks=%llu  output=%llu (" H_X ":., not factored)  time=%.3fs\n",
                    ta[k].id, (unsigned long long)ta[k].nblocks,
                    (unsigned long long)ta[k].st.n_out, ta[k].sec);
        tot.n_seg += ta[k].st.n_seg;
        tot.n_visit += ta[k].st.n_visit;
        tot.n_cand += ta[k].st.n_cand;
        tot.n_out += ta[k].st.n_out;
        tot.n_complete += ta[k].st.n_complete;
    }

    double t2 = now_sec();
    if (method == 0)
        fprintf(logfp, "# total: visited x=%llu", (unsigned long long)tot.n_visit);
    else
        fprintf(logfp, "# total: segments=%llu  coarse candidates=%llu",
                (unsigned long long)tot.n_seg, (unsigned long long)tot.n_cand);
    if (g_factor_output)
        fprintf(logfp, "  output=%llu  complete=%llu  with cofactor=%llu\n",
                (unsigned long long)tot.n_out, (unsigned long long)tot.n_complete,
                (unsigned long long)(tot.n_out - tot.n_complete));
    else
        fprintf(logfp, "  output=%llu (" H_X ":., not factored)\n", (unsigned long long)tot.n_out);
    time_str(tbuf, sizeof(tbuf));
    fprintf(logfp, "# end: %s\n", tbuf);
    fprintf(logfp, "# time: init=%.3fs sieve=%.3fs total=%.3fs\n", t1 - t0, t2 - t1, t2 - t0);
    /*
     * 正常終了の行 (最終行) [ClaudeCode加筆]
     * 出力ファイルの書き込みに失敗していない場合のみ書く。complete_data がこの行を検査する。
     */
    if (!io_error)
        fprintf(logfp, "%s\n", EXIT_STATUS_LINE);
    if (ferror(logfp) | (fclose(logfp) != 0)) {
        fprintf(stderr, "%s: %s: write error\n", PROGRAM_NAME, LOG_FILE);
        return EXIT_FAILURE;
    }
    if (io_error)
        return EXIT_FAILURE;

    free(ctx.tmpl.pat);
    free(ctx.tmpl.pat_mask);
    free(ctx.tmpl.logtab);
    free(roots);
    free(primes);
    free(ta);
    return EXIT_SUCCESS;
}
