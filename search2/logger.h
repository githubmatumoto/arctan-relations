/*
  search2 : 素因数分解表から円周率の arctan 関係式 (Machin-like formula) を探索する
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  初版作成: 2026年12月18日 (JST)
  last updated : 2026年12月18日 (JST)

  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。

  進行ログ (out000.txt)。各行の先頭に "# " を付け、常に英語で書く。
*/
#ifndef SEARCH2_LOGGER_H
#define SEARCH2_LOGGER_H

#include <cstdarg>
#include <cstdio>
#include <mutex>

class Logger
{
public:
  FILE *fp = nullptr;
  std::mutex mtx;

  void log(const char *fmt, ...) __attribute__((format(printf, 2, 3)))
  {
    if(!fp)
      return;
    std::lock_guard<std::mutex> lk(mtx);
    va_list ap;
    va_start(ap, fmt);
    fputs("# ", fp);
    vfprintf(fp, fmt, ap);
    fputc('\n', fp);
    va_end(ap);
    fflush(fp);
  }
};

#endif
