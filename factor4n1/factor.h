/*
 * factor.h : 素因数分解バックエンド共通インタフェース
 *            [ClaudeCode加筆]
 *
 * 実装は factor_pari.c (PARI/GP) と factor_gmp.c (GMP) の2種類。
 * main.c はこのインタフェースのみを使用する。
 *
 * Copyright (C) 2026 松元隆二 (MATSUMOTO Ryuji) <matsumoto.ryuji959(AT)mail.kyutech.jp>
 * SPDX-License-Identifier: GPL-2.0-or-later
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
 * with this program; if not, see <https://www.gnu.org/licenses/>.
 *
 * last updated : 2026年12月09日 (JST)
 */
#ifndef FACTOR_H
#define FACTOR_H

#include <stdio.h>
#include <gmp.h>

/* スレッドごとのバックエンド状態 (不透明型) [ClaudeCode加筆] */
typedef struct fb_thread fb_thread_t;

/* バックエンド名を返す [ClaudeCode加筆] */
const char *fb_name(void);

/*
 * 引数 m の上限を lim に設定して 1 を返す。上限が無ければ 0 を返す。
 * 上限は max_prime によって変わる。
 * (gmp版は m <= 2^64-1。ただし max_prime が 1〜2^20 なら上限なし)
 * [ClaudeCode加筆]
 */
int fb_max_m(mpz_t lim, unsigned long max_prime);

/*
 * プロセス全体の初期化/終了 (親スレッドで1回だけ呼ぶ)
 * max_prime : 出力する数の素因数の上限 (0 は制限なし)。
 *             gmp版は試し割り用の素数表をこの値に合わせて作る。
 * [ClaudeCode加筆]
 */
int  fb_global_init(unsigned long max_prime);
void fb_global_end(void);

/*
 * fb_global_init で指定した max_prime について、試し割りだけで判定する
 * モードなら 1 を返す (ログ表示用) [ClaudeCode加筆]
 */
int  fb_trial_only(void);

/*
 * スレッド用状態の確保/解放 (親スレッドで呼ぶ)
 * 子スレッド内では fb_thread_start / fb_thread_close を呼ぶ。
 * [ClaudeCode加筆]
 */
fb_thread_t *fb_thread_alloc(void);
void fb_thread_free(fb_thread_t *th);
void fb_thread_start(fb_thread_t *th);
void fb_thread_close(fb_thread_t *th);

/*
 * N (= x^2 + u^2, gcd(x,u) = 1) を素因数分解し、素因数を昇順・重複込みで
 * "p1,p2,...,pk" の形式の文字列 (malloc で確保、呼び出し側で free) で返す。
 * max_prime != 0 で、max_prime より大きい素因数を持つ場合は NULL を返す
 * (その数は出力しない)。max_prime は fb_global_init と同じ値を渡すこと。
 *
 * gcd(x,u) = 1 なので N の素因数は 2 (高々1個) と 4 で割って 1 余る
 * 素数だけである。gmp版の試し割りはこの性質を使う。
 * 2^64 以上の n, m に対応するため N は多倍長整数で受け取る。
 * [ClaudeCode加筆]
 */
char *fb_factor_str(const mpz_t N, unsigned long max_prime);

#endif /* FACTOR_H */
