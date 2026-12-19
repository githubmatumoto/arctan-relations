# Makefile : x^2+u^2 素因数分解 (スレッド対応)
#            [ClaudeCode加筆]
#
# make        : 両方のバイナリを作成
# make pari   : factor4n1-pari のみ
# make gmp    : factor4n1-gmp のみ
# make test   : 簡単な動作確認 (仕様の出力例と比較)
# make clean  : 生成物を削除
#
# Copyright (C) 2026 松元隆二 (MATSUMOTO Ryuji) <matsumoto.ryuji959(AT)mail.kyutech.jp>
# SPDX-License-Identifier: GPL-2.0-or-later
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License along
# with this program; if not, see <https://www.gnu.org/licenses/>.
#
# last updated : 2026年12月11日 (JST)

CC      ?= gcc
CFLAGS  ?= -O2 -Wall -Wextra
CFLAGS  += -pthread

PARI_BIN = factor4n1-pari
GMP_BIN  = factor4n1-gmp

# 親スレッドのログ (main.c の LOG_FILE と同じ) [ClaudeCode加筆]
LOG_FILE = out000.txt

PARI_LIBS = -lpari -lgmp -lm
GMP_LIBS  = -lgmp

.PHONY: all pari gmp test clean

all: $(PARI_BIN) $(GMP_BIN)

pari: $(PARI_BIN)

gmp: $(GMP_BIN)

main.o: main.c factor.h
	$(CC) $(CFLAGS) -c -o $@ main.c

factor_pari.o: factor_pari.c factor.h
	$(CC) $(CFLAGS) -c -o $@ factor_pari.c

factor_gmp.o: factor_gmp.c factor.h
	$(CC) $(CFLAGS) -c -o $@ factor_gmp.c

$(PARI_BIN): main.o factor_pari.o
	$(CC) $(CFLAGS) -o $@ $^ $(PARI_LIBS)

$(GMP_BIN): main.o factor_gmp.o
	$(CC) $(CFLAGS) -o $@ $^ $(GMP_LIBS)

# 仕様の出力例 (test/expect_u*.txt) との比較 [ClaudeCode加筆]
test: all
	@for b in $(PARI_BIN) $(GMP_BIN); do \
	  for t in 1 3; do \
	    rm -f out*.dat $(LOG_FILE); ./$$b $$t 2 10 1 0 > /dev/null; \
	    sort -n -m -t: -k1,1 out*.dat | diff -q - test/expect_u1.txt > /dev/null \
	      && echo "OK : $$b T=$$t u=1" || { echo "NG : $$b T=$$t u=1"; exit 1; }; \
	    rm -f out*.dat $(LOG_FILE); ./$$b $$t 2 22 2 0 > /dev/null; \
	    sort -n -m -t/ -k1,1 out*.dat | diff -q - test/expect_u2.txt > /dev/null \
	      && echo "OK : $$b T=$$t u=2" || { echo "NG : $$b T=$$t u=2"; exit 1; }; \
	    rm -f out*.dat $(LOG_FILE); ./$$b $$t 2 10 1 13 > /dev/null; \
	    sort -n -m -t: -k1,1 out*.dat | diff -q - test/expect_u1_p13.txt > /dev/null \
	      && echo "OK : $$b T=$$t u=1 max_prime=13" || { echo "NG : $$b T=$$t u=1 max_prime=13"; exit 1; }; \
	    rm -f out*.dat $(LOG_FILE); ./$$b $$t 2 22 2 17 > /dev/null; \
	    sort -n -m -t/ -k1,1 out*.dat | diff -q - test/expect_u2_p17.txt > /dev/null \
	      && echo "OK : $$b T=$$t u=2 max_prime=17" || { echo "NG : $$b T=$$t u=2 max_prime=17"; exit 1; }; \
	  done; \
	done
	@rm -f out*.dat $(LOG_FILE)

clean:
	rm -f *.o $(PARI_BIN) $(GMP_BIN) out*.dat $(LOG_FILE)
