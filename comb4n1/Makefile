# Makefile for comb4n1
# [ClaudeCode加筆] 初期作成
# [ClaudeCode加筆] 2026-12-10: プログラム名を comb4n1 に変更
# [ClaudeCode加筆] 2026-12-10: GMP をオプション (USE_GMP=1) に変更
# [ClaudeCode加筆] 2026-12-10: マルチスレッド化のため -pthread を追加
# [ClaudeCode加筆] 2026-12-10: make RESTART=1 で中断・再スタート機能 (-DENABLE_RESTART) を有効化
# [ClaudeCode加筆] 2026-12-10: make で comb4n1 (通常版) と comb4n1_re (-DENABLE_RESTART 版)
#                  の両方を生成するように変更 (RESTART=1 指定は廃止)
# [ClaudeCode加筆] 2026-12-11: make clean でログ out000.txt も削除
# last updated : 2026年12月11日 (JST)
#
# This file is part of comb4n1, licensed under GPLv2 or later.

PROG    = comb4n1
# [ClaudeCode加筆] 再スタート版 (-DENABLE_RESTART)
PROG_RE = comb4n1_re
CC      = gcc
CFLAGS  = -O2 -Wall -Wextra -std=gnu11 -pthread
LDLIBS  = -lm

# [ClaudeCode加筆] make USE_GMP=1 で 128bit 超の経路を GMP にする (検証用)
ifdef USE_GMP
CFLAGS += -DUSE_GMP
LDLIBS += -lgmp
endif

all: $(PROG) $(PROG_RE)

$(PROG): $(PROG).c
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

# [ClaudeCode加筆] 中断・再スタート機能付き (依頼5)
$(PROG_RE): $(PROG).c
	$(CC) $(CFLAGS) -DENABLE_RESTART -o $@ $< $(LDLIBS)

clean:
	rm -f $(PROG) $(PROG_RE) out*.dat out000.txt

.PHONY: all clean
