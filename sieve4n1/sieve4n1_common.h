/*
 * sieve4n1_common.h -- sieve4n1 / sieve4n1u / sieve4n1lim と complete_data で共有する定義
 *
 * last updated : 2026年12月12日 (JST)
 * 記入者 : [ClaudeCode加筆] (新規作成)
 *
 * Copyright (C) 2026  松元隆二 (MATSUMOTO Ryuji)
 *                     <matsumoto.ryuji959(AT)mail.kyutech.jp>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SIEVE4N1_COMMON_H
#define SIEVE4N1_COMMON_H

/* 出力ファイル名 [ClaudeCode加筆] */
#define LOG_FILE "out000.txt"         /* 親スレッドのログ */
#define DAT_FILE_FMT "out%03d.dat"    /* 子スレッド k の出力 (k = 1, 2, ...) */
#define MAX_THREADS 999u              /* 出力ファイル名が3桁のため */

/*
 * 正常終了を示すログの最終行 [ClaudeCode加筆]
 * sieve4n1* は計算が正常に終わった場合のみ、out000.txt の最後にこの行を書く。
 * complete_data は out000.txt の最終行がこの行であることを検査する。
 * ログの他の行と同じく '#' で始める。
 */
#define EXIT_STATUS_LINE "# exit status: normal end"

/* max_prime の範囲 [ClaudeCode加筆] */
#define MAX_PRIME_MIN 101u               /* 小さい素数は小型の配列の初期値パターンで使うため */
#define MAX_PRIME_LIMIT 65536u           /* 2^16 */

#endif /* SIEVE4N1_COMMON_H */
