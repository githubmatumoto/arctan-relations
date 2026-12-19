#  License: GNU General Public License v2.0 or later
#  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
#  last updated : 2026年12月19日 (JST)

# 別のコンパイラを使うときは make CC=gcc-15 CXX=g++-15 のように上書きする
CC=gcc
CXX=g++
CFLAGS=-O3 -Wall # -Wpadded
CXXFLAGS=$(CFLAGS) -std=c++20
LDFLAGS=
# [ClaudeCode加筆] 2026/12/04 macOS 対応: -lstdc++ を削除 (macOS の clang には libstdc++ が無い)。
# C++ の標準ライブラリは $(CXX) (g++, clang++) が自動でリンクする。
LDLIBS=-lgmp -lgmpxx -lm -lpari
# [ClaudeCode加筆] 2026/12/04 macOS 対応: Homebrew の gmp, pari のヘッダとライブラリの場所を追加する。
# (Apple Silicon では /opt/homebrew、Intel では /usr/local。brew が無ければ何もしない)
CPPFLAGS=
ifeq ($(shell uname -s),Darwin)
BREW_PREFIX := $(shell brew --prefix 2>/dev/null)
ifneq ($(BREW_PREFIX),)
CPPFLAGS += -I$(BREW_PREFIX)/include
LDFLAGS += -L$(BREW_PREFIX)/lib
endif
endif
GCC=$(CC)
GXX=$(CXX)
GCC_FLAGS=$(CFLAGS)
GXX_FLAGS=$(CXXFLAGS)

# [ClaudeCode加筆] 2026/12/04 AtanList-big, AtanList-uint-big を廃止 (-p で大きな素数表を読めるため)
# [ClaudeCode加筆] 2026/12/05 AtanList-uint (-DUINT_BUNKAI_PRIME) を廃止
# [ClaudeCode加筆] 2026/12/06 AtanList_re (-DENABLE_RESTART, --restart で途中から再開できる版) を追加
# [ClaudeCode加筆] 2026/12/07 AtanList_restart を AtanList_re に、AtanList_mt_restart を AtanList_mt_re に改名
ALL = AtanList AtanList_re AtanList_mt AtanList_mt_re two_squares_tb-10m.csv two_squares_tb-64k.csv

# 同名のファイルがあっても常に実行されるように
.PHONY: all clean

all: $(ALL)

PARI_DEPS = pari_atan_solve.c atan_solve_legacy.c
ATAN_SRCS = AtanList.cc AtanListInp.cc AtanListOut.cc pari_atan_solve.o
# [ClaudeCode加筆] 2026/12/04 組み込みの素数表は 64k だけ。大きな表は -p (--prime-table) で
# two_squares_tb-10m.csv などを読む。two_squares-10m.h と plist-10m.h は廃止した。
ATAN_HDRS = AtanList.h two_squares-64k.h plist-64k.h
# [ClaudeCode加筆] 2026/12/04 組み込みの素数表のヘッダは、配列名を G_builtin_plist / G_builtin_ts_list、
# 型を static const uint32_t にして作る (AtanListInp.cc でマクロによる名前の置き換えをしなくてよいように)。
# [ClaudeCode加筆] 2026/12/04 macOS 対応: macOS (BSD) の sed は -i の書き方が違うので、
# sed -i をやめて一時ファイルに書いてから置き換える。

two_squares-64k.h: two_squares.gp
	echo "static const uint32_t G_builtin_ts_list[][2] = {" > $@
	(echo "MAXP=65536;"; cat two_squares.gp) | gp -q  >> $@
	sed '$$ s/,$$//' $@ > $@.tmp && mv $@.tmp $@
	echo "};" >> $@

# [ClaudeCode加筆] 2026/12/04 >> だと作り直すたびに追記されるので > に変更
two_squares_tb-64k.csv: two_squares_tb.gp
	(echo "MAXP=65536;"; cat two_squares_tb.gp) | gp -q  > $@

two_squares_tb-10m.csv: two_squares_tb.gp
	(echo "MAXP=10000000;"; cat two_squares_tb.gp) | gp -q  > $@

plist-64k.h:
	echo "static const uint32_t G_builtin_plist[] = {" > $@
	(echo "MAXP=65536;"; echo "forprime(P=5, MAXP, if(P%4==1, print(P,\",\")));") | gp -q  >> $@
	sed '$$ s/,$$//' $@ > $@.tmp && mv $@.tmp $@
	echo "};" >> $@

# [ClaudeCode加筆] 2026/12/04 macOS (Homebrew) には gp2c が無いので、変換ルールを無効にして
# svn にある atan_solve_legacy.c をそのまま使う。
ifeq ($(BREW_PREFIX),)
atan_solve_legacy.c : atan_solve_legacy.gp
	gp2c < atan_solve_legacy.gp > $@
endif

pari_atan_solve.o: $(PARI_DEPS)
	$(GCC) -c $< -o $@ $(CPPFLAGS) $(GCC_FLAGS)

pari_atan_solve: $(PARI_DEPS)
	$(GCC) $< -o $@ $(CPPFLAGS) $(GCC_FLAGS) $(LDFLAGS) $(LDLIBS) -g -DMAIN

pari_atan_solve_u: $(PARI_DEPS)
	$(GCC) $< -o $@ $(CPPFLAGS) $(GCC_FLAGS) $(LDFLAGS) $(LDLIBS) -g -DMAIN_EXT

AtanList: $(ATAN_SRCS) $(ATAN_HDRS)
	$(CXX) $(ATAN_SRCS) -o $@ $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(LDLIBS)

# [ClaudeCode加筆] 2026/12/06 --restart で中断した探索を再開できる版
AtanList_re: $(ATAN_SRCS) $(ATAN_HDRS)
	$(CXX) $(ATAN_SRCS) -o $@ $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(LDLIBS) -DENABLE_RESTART

# [ClaudeCode加筆] 2026/12/07 --threads で組み合わせの生成をマルチスレッドで行う版
AtanList_mt: $(ATAN_SRCS) $(ATAN_HDRS)
	$(CXX) $(ATAN_SRCS) -o $@ $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(LDLIBS) -DENABLE_MULTITHREAD -pthread

# [ClaudeCode加筆] 2026/12/07 AtanList_mt に --restart を加えた版
AtanList_mt_re: $(ATAN_SRCS) $(ATAN_HDRS)
	$(CXX) $(ATAN_SRCS) -o $@ $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(LDLIBS) -DENABLE_MULTITHREAD -DENABLE_RESTART -pthread

# [ClaudeCode加筆] 2026/12/04 make で作るファイルを md5sum で確認する。
# MD5SUMS は正しいと確認したファイルから make md5sums で作り、svn にコミットしておく。
# atan_solve_legacy.c は gp2c の出力に環境ごとのパスが入るので対象外。
CHECK_FILES = plist-64k.h two_squares-64k.h two_squares_tb-64k.csv two_squares_tb-10m.csv
.PHONY: check md5sums
check:
	rm -f $(CHECK_FILES)
	$(MAKE) $(CHECK_FILES)
	md5sum -c MD5SUMS

md5sums: $(CHECK_FILES)
	md5sum $(CHECK_FILES) > MD5SUMS

clean:
	rm -f $(ALL) *~ *.o pari_atan_solve pari_atan_solve_u
