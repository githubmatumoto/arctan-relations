# Makefile -- pell4n1-gmp / pell4n1-pari (と再スタート版 pell4n1-gmp_re / pell4n1-pari_re)
#
# [ClaudeCode加筆] このファイルは全体を ClaudeCode が作成した。
#
# last updated : 2026年12月17日 (JST)
#
# Copyright (C) 2026 The pell4n1 authors
# License: GNU GPL version 2 or (at your option) any later version.
#
# 必要パッケージ (Ubuntu 26.04): gcc make libgmp-dev libpari-dev

CC      ?= gcc
CFLAGS  ?= -O2 -g
CFLAGS  += -std=gnu11 -Wall -Wextra -pthread
LDLIBS_GMP  = -lgmp
LDLIBS_PARI = -lpari -lgmp -lm

PROGS = pell4n1-gmp pell4n1-pari
# [ClaudeCode加筆] -DENABLE_RESTART 付きの再スタート版
PROGS_RE = pell4n1-gmp_re pell4n1-pari_re

all: $(PROGS) $(PROGS_RE)

# [ClaudeCode加筆] driver.o: マルチスレッド駆動部 (両版で共通)
OBJS = common.o driver.o

common.o: common.c common.h
	$(CC) $(CFLAGS) -c -o $@ common.c

driver.o: driver.c common.h
	$(CC) $(CFLAGS) -c -o $@ driver.c

pell4n1-gmp: pell4n1-gmp.c $(OBJS) common.h
	$(CC) $(CFLAGS) -o $@ pell4n1-gmp.c $(OBJS) $(LDLIBS_GMP) -lm

pell4n1-pari: pell4n1-pari.c $(OBJS) common.h
	$(CC) $(CFLAGS) -o $@ pell4n1-pari.c $(OBJS) $(LDLIBS_PARI)

# [ClaudeCode加筆] 再スタート版: 同じソースを -DENABLE_RESTART 付きでビルドする
OBJS_RE = common_re.o driver_re.o

common_re.o: common.c common.h
	$(CC) $(CFLAGS) -DENABLE_RESTART -c -o $@ common.c

driver_re.o: driver.c common.h
	$(CC) $(CFLAGS) -DENABLE_RESTART -c -o $@ driver.c

pell4n1-gmp_re: pell4n1-gmp.c $(OBJS_RE) common.h
	$(CC) $(CFLAGS) -DENABLE_RESTART -o $@ pell4n1-gmp.c $(OBJS_RE) $(LDLIBS_GMP) -lm

pell4n1-pari_re: pell4n1-pari.c $(OBJS_RE) common.h
	$(CC) $(CFLAGS) -DENABLE_RESTART -o $@ pell4n1-pari.c $(OBJS_RE) $(LDLIBS_PARI)

test: all
	./tests/run_tests.sh

clean:
	rm -f $(PROGS) $(PROGS_RE) *.o

.PHONY: all test clean
