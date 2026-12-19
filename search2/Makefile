#  search2 : 素因数分解表から円周率の arctan 関係式 (Machin-like formula) を探索する
#  License: GNU General Public License v2.0 or later
#  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
#  初版作成: 2026年12月18日 (JST)
#  last updated : 2026年12月19日 (JST)
#
#  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。
#  別のコンパイラを使うときは make CXX=g++-15 のように上書きする。

CXX      = g++
CXXFLAGS = -O3 -Wall -Wextra -std=c++17
LDFLAGS  =
LDLIBS   = -lpthread -lm

PROG = search2
# [ClaudeCode加筆] 2026/12/19 search2_re: 再スタート機能付き (-DENABLE_RESTART)。main.cc だけマクロで変わる
PROG_RE = search2_re
SRCS = main.cc common.cc prime_table.cc term_table.cc search.cc
OBJS = $(SRCS:.cc=.o)
COMMON_OBJS = $(filter-out main.o,$(OBJS))
HDRS = common.h logger.h prime_table.h term_table.h search.h

.PHONY: all clean test

all: $(PROG) $(PROG_RE)

$(PROG): $(OBJS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

$(PROG_RE): main_re.o $(COMMON_OBJS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ main_re.o $(COMMON_OBJS) $(LDLIBS)

main_re.o: main.cc $(HDRS)
	$(CXX) $(CXXFLAGS) -DENABLE_RESTART -c -o $@ main.cc

%.o: %.cc $(HDRS)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# 素数表 (CSV) を PARI/GP で作る例: 10000000 以下の 4n+1 型素数
two_squares_tb-10m.csv: two_squares_tb.gp
	echo 'MAXP=10000000; read("two_squares_tb.gp")' | gp -q > $@

# 簡単な動作確認 (一時ディレクトリで実行する)
test: $(PROG) $(PROG_RE)
	sh ./test.sh

clean:
	rm -f $(PROG) $(PROG_RE) $(OBJS) main_re.o
