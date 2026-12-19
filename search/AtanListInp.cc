/*
  License: GNU General Public License v2.0 or later
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  last updated : 2026年12月19日 (JST)
*/

#include "AtanList.h"
#include <sys/stat.h> // [ClaudeCode加筆] 2026/12/04 素数表ファイルが通常のファイルかの判定 (fstat) 用

/* [ClaudeCode加筆] 2026/12/04 素数表 (4n+1 型の素数 p と、p = a^2 + b^2 (a > b) の a, b)
  以前はヘッダ (plist-64k.h / plist-10m.h, two_squares-64k.h / two_squares-10m.h) を組み込んでいた。
  -p ファイル名 (--prime-table) で、CSV「素数,a,b」のファイルから読み込めるようにした (load_prime_table())。
  -p が無ければ、組み込みの 64k の表を使う (use_builtin_prime_table())。
  (2026/12/04 10m の表を組み込んでいた AtanList-big, AtanList-uint-big は廃止した)
  素数は最大 2^32-1 なので uint32_t で持つ。a, b は 2^16 未満。
*/
static vector<uint32_t> G_plist_vec; // [ClaudeCode加筆] 素数 (昇順)
static vector<uint32_t> G_ts_vec; // [ClaudeCode加筆] [2*i]: a, [2*i+1]: b (素数 g_plist[i] = a^2 + b^2)
const uint32_t *g_plist = NULL; // [ClaudeCode加筆] G_plist_vec の先頭
int g_plist_total = 0; // [ClaudeCode加筆] 素数表の素数の個数
static const uint32_t (*G_ts_list)[2] = NULL; // [ClaudeCode加筆] G_ts_list[i][0] = a, G_ts_list[i][1] = b

// [ClaudeCode加筆] 組み込みの表。ヘッダは Makefile で
// static const uint32_t G_builtin_plist[] / static const uint32_t G_builtin_ts_list[][2] として作る。
#include "plist-64k.h"
#include "two_squares-64k.h"

// [ClaudeCode加筆] G_plist_vec, G_ts_vec を読み終えた後に、g_plist などを設定する
static void prime_table_set_ptr(void)
{
  g_plist = G_plist_vec.data();
  G_ts_list = reinterpret_cast<const uint32_t (*)[2]>(G_ts_vec.data());
  g_plist_total = (int)G_plist_vec.size();
}

// [ClaudeCode加筆] 2026/12/04 組み込みの素数表を使う。
void use_builtin_prime_table(void)
{
  const size_t n = sizeof(G_builtin_plist) / sizeof(G_builtin_plist[0]);
  G_plist_vec.resize(n);
  G_ts_vec.resize(2 * n);
  for(size_t i = 0; i < n; i++)
    {
      G_plist_vec[i] = G_builtin_plist[i];
      G_ts_vec[2*i] = G_builtin_ts_list[i][0];
      G_ts_vec[2*i+1] = G_builtin_ts_list[i][1];
    }
  prime_table_set_ptr();
}

// [ClaudeCode加筆] 2026/12/04 素数表の1行がデータ行か。空行 (空白だけの行を含む) と # で始まるコメント行は読み飛ばす。
static bool prime_table_is_data(const char *line)
{
  while(*line == ' ' || *line == '\t' || *line == '\r')
    line++;
  return *line != '\0' && *line != '\n' && *line != '#';
}

// [ClaudeCode加筆] 2026/12/04 「数,」または行末の「数」を1つ読む。前後の空白は許す。失敗したら false。
static bool prime_table_get_num(const char *&p, uint64_t &v, bool last)
{
  while(*p == ' ' || *p == '\t')
    p++;
  if(*p < '0' || '9' < *p)
    return false;
  char *e = NULL;
  errno = 0;
  unsigned long long t = strtoull(p, &e, 10);
  if(errno != 0 || t > UINT32_MAX)
    return false;
  v = t;
  p = e;
  while(*p == ' ' || *p == '\t')
    p++;
  if(last)
    {
      while(*p == '\r' || *p == ' ' || *p == '\t')
	p++;
      return *p == '\n' || *p == '\0';
    }
  if(*p != ',')
    return false;
  p++;
  return true;
}

/* [ClaudeCode加筆] 2026/12/04
  素数表をファイル file から読み込む。1行が「素数,a,b」(CSV)。
  - 素数 = a^2 + b^2, a > b > 0, 素数は 4n+1 型で昇順 (重複なし)、最大 2^32-1。
  - 空行と # で始まる行は読み飛ばす。
  要素数が分からないと配列を確保できないので、1パス目で行数を数えて確保し、2パス目で読み込む。
  2パス目はファイルの先頭に戻る (rewind) ので、file は通常のファイルでなければならない (標準入力は不可)。
  素数かどうかの検査はしない (a^2 + b^2 と 4n+1 型の検査だけ)。
  エラーのときはメッセージを出して exit(1)。
*/
void load_prime_table(const char *file)
{
  FILE *fp = fopen(file, "r");
  if(fp == NULL)
    ERROR_EXIT(format("ERROR: cannot open prime table file: {}: {}\n", file, strerror(errno)));
  struct stat st;
  if(fstat(fileno(fp), &st) != 0 || !S_ISREG(st.st_mode))
    ERROR_EXIT("ERROR: prime table file must be a regular file: " << file << "\n");

  char line[256];
  // 1パス目: データ行を数える
  size_t n = 0;
  uint64_t line_no = 0;
  while(fgets(line, sizeof(line), fp) != NULL)
    {
      line_no++;
      size_t len = strlen(line);
      if(len == sizeof(line) - 1 && line[len - 1] != '\n')
	ERROR_EXIT(format("ERROR: Bad format in prime table: {}:{}: too long line.\n", file, line_no));
      if(prime_table_is_data(line))
	n++;
    }
  if(ferror(fp))
    ERROR_EXIT("ERROR: cannot read prime table file: " << file << "\n");
  if(n == 0)
    ERROR_EXIT(format("ERROR: Bad format in prime table: {}: no data.\n", file));
  if(n > (size_t)INT_MAX)
    ERROR_EXIT(format("ERROR: Bad format in prime table: {}: too many lines.\n", file));

  G_plist_vec.assign(n, 0);
  G_ts_vec.assign(2 * n, 0);

  // 2パス目: 先頭に戻って読み込む
  rewind(fp);
  size_t i = 0;
  line_no = 0;
  uint64_t p_prev = 0;
  while(fgets(line, sizeof(line), fp) != NULL)
    {
      line_no++;
      if(!prime_table_is_data(line))
	continue;
      if(i >= n)
	break; // 1パス目より行が増えた (下でエラーにする)
      const char *q = line;
      uint64_t p, a, b;
      if(!prime_table_get_num(q, p, false) || !prime_table_get_num(q, a, false) || !prime_table_get_num(q, b, true))
	ERROR_EXIT(format("ERROR: Bad format in prime table: {}:{}: the line must be \"prime,a,b\" (prime <= 2^32-1): {}",
			 file, line_no, line));
      if(!(a > b && b > 0) || a * a + b * b != p || (p & 3) != 1)
	ERROR_EXIT(format("ERROR: Bad format in prime table: {}:{}: prime = a^2 + b^2, a > b > 0, prime % 4 == 1 are required: {}",
			 file, line_no, line));
      if(p <= p_prev)
	ERROR_EXIT(format("ERROR: Bad format in prime table: {}:{}: primes must be in ascending order: {}", file, line_no, line));
      p_prev = p;
      G_plist_vec[i] = (uint32_t)p;
      G_ts_vec[2*i] = (uint32_t)a;
      G_ts_vec[2*i+1] = (uint32_t)b;
      i++;
    }
  if(ferror(fp) || i != n || !feof(fp))
    ERROR_EXIT("ERROR: prime table file was changed while reading: " << file << "\n");
  fclose(fp);
  prime_table_set_ptr();
}

/*  関数定義 */

/*
  テイラー級数で1万桁計算するのに必要な項数。
*/
void AtanTerm::calc_cost(void){
  double x, u;
  if(is_gmp()){
    x = get_gmp().get_d();
    u = 1;
  } else if(get_u() == 1){
    // [ClaudeCode加筆] 2026/12/03 読み込みの高速化: 分母1 (整数) は mpq を作らずに下と同じ値を求める。
    // mpq/mpz の get_d() は0方向への切り捨てなので、53ビットに収まらない下位ビットを0にしてから変換する
    // (そうすれば double への変換は丸めが起きず、切り捨てと同じ値になる)。
    uint64_t ix = get_x();
    if(ix >= ((uint64_t)1 << 53))
      {
	int shift = 64 - __builtin_clzll(ix) - 53; // [ClaudeCode加筆] 捨てる下位ビット数
	ix &= ~(((uint64_t)1 << shift) - 1);
      }
    x = (double)ix;
    u = 1;
  } else{
    // [ClaudeCode加筆] 従来の gmp 側と同じ値にする: mpq の get_d() (0方向への切り捨て) を使い、u=1 とする
    // (gmp 側では u=1 なので下の重み付けはされない)。
    mpq_class q(mpz_class((unsigned long)get_x()), mpz_class((unsigned long)get_u()));
    q.canonicalize();
    x = q.get_d();
    u = 1;
  }

  double a = x / u;
  double b = 5000/log10(a);

  /* 整数の逆数でない場合に重みをつける -w の値 (デフォルト1.5) 倍しているが、適切かは不明。*/
  if(fabs(u - 1) > 0.0001)
    b*=g_non_inv_integer_weight;
  cost = b;
}

#ifndef ENABLE_MULTITHREAD // [ClaudeCode加筆] 2026/12/08 AtanList_mt では prime と sign が無い (-s2 は無効)
// [ClaudeCode加筆] 2026/12/08 符号を決めるループと sign/prime に格納するループを1つに統合した。
// expo_l は書き換えずに局所変数 t で符号を反転するので const にした。
void AtanTerm::calc_sign(const PrimeIdxList &prime_l, const PrimeIdxList &expo_l)
{
  if(prime_l.size() >= MAX_DEPTH)
    ERROR_INTERNAL_EXIT(format("ERROR(internal): prime_l.size() >= {}\n", MAX_DEPTH));

  set_size(expo_l.size());

  for(unsigned i = 0; i < expo_l.size(); i++)
    {
      int t = expo_l[i]; // [ClaudeCode加筆] 2026/12/08 符号付きの指数 (以前は expo_l[i] を直接反転していた)
      int p_index = prime_l[i];
      unsigned p = g_plist[p_index];
      uint64_t xd;
      uint64_t ud;

      if(is_gmp()){
	const mpq_class &g = get_gmp();
	mpz_class t2;
	// get_den()は実際は分母を得る関数だが、逆数のため、分子が返る。
	// get_num()は実際は分子を得る関数だが、逆数のため、分母が返る。
	t2 = g.get_num() %p;
	xd = t2.get_ui();
	t2 = g.get_den() %p;
	ud = t2.get_ui();
      }else{
	xd = get_x() % p;
	ud = get_u() % p;
      }

      unsigned q = G_ts_list[p_index][0];
      unsigned r = G_ts_list[p_index][1];

      int flag=0;
      xd*=q;
      ud*=r;
      if((xd + ud)%p==0) // plus
	flag++;

      if(xd > ud)
	{
	  if((xd - ud)%p==0){ // minus
	    t = -t;
	    flag++;
	  }
	}else{
	if((ud - xd)%p==0){ // minus
	  t = -t;
	  flag++;
	}
      }
      if(flag==0 || flag==2)
	{
	  // おそらくバグ。数学的なエラーが起きている。
	  cerr << format("ERROR(internal): Likely a bug. A mathematical error is occurring. ");
	  cerr << "expo_l = " << expo_l;
	  cerr << ", prime_l= " << prime_l;
	  if(is_gmp()){
	    cerr << ", x/u="<< get_gmp() << "\n";
	  } else{
	    cerr << format(", x/u={}/{}\n", get_x(), get_u());
	  }
	  ERROR_INTERNAL_WHERE();
	  exit(1);
	}

      if(t > 120 || -120 > t)
	ERROR_INTERNAL_EXIT(format("ERROR(internal): sign list overflow. sign = {}, prime = {}\n", t, prime_l[i]));
      set_sign(i, t);
      set_prime(i, prime_l[i]);
    }
}
#endif // ENABLE_MULTITHREAD


template <class GMP_TYPE> static inline bool
str_to_gmp(const char buf[], GMP_TYPE &g)
{
  //DEBUG用: 常にgmpとする。
  // [ClaudeCode加筆] メモリ節約のため false に変更 (2026/11/30)。UINT64_MAX以下は uint64 で保持する。
  // uint64 側(set_uint64, calc_cost, to_str, -f/-e の判定)は従来の gmp 側と同じ結果になるよう合わせてある。
  int flag_debug_all_gmp = false;

  // [ClaudeCode加筆] 2026/12/03 読み込みの高速化: 先頭が1〜9で数字だけの19桁以下の文字列は
  // 必ず 1 以上 UINT64_MAX 以下なので、gmp で解析せずに false を返す (呼び出し側が strtoull で読む)。
  // 結果は下の gmp の処理と同じ。それ以外 (20桁以上、先頭が0、数字以外を含む等) は従来どおり gmp で処理する。
  if(!flag_debug_all_gmp && buf[0] >= '1' && buf[0] <= '9')
    {
      int n = 1;
      while(n <= 19 && buf[n] >= '0' && buf[n] <= '9')
	n++;
      if(buf[n] == '\0' && n <= 19)
	return false;
    }

  //エラー処理が無いが、変な値が入ったらcoredumpするみたいなので気にしない。
  g = buf;
  if(g <= 0)
    ERROR_INTERNAL_EXIT("ERROR(internal): Negative Number, buf = " << buf << "\n");
  // [ClaudeCode加筆] 2026/12/04 macOS 対応: macOS では uint64_t (UINT64_MAX) が unsigned long long になり、
  // gmpxx には long long との演算子が無いのでコンパイルエラーになる。unsigned long (64ビット) に変換して比べる。
  if(g > (unsigned long)UINT64_MAX || flag_debug_all_gmp)
    return true;
  else
    return false;
}

/* [ClaudeCode加筆] 2026/12/03
  素数 t の番号 (g_plist での位置) を返す。使用範囲 g_plist[g_plist_offset .. g_plist_size-1]
  (-n と -m で決まる) に無ければ -1。以前の g_pi2n1_map (map<int,int>) と同じ結果。
  g_plist は昇順なので二分探索する。
*/
// [ClaudeCode加筆] 2026/12/03 さらに高速化: g_plist の素数 (5, 13, 17, ...) は4で割ると1余るので、
// 表 G_pi2n1_tbl[t/4] = 素数 t の番号 (無ければ -1) で直接引く。表は pi2n1_build() で作る。
// 4で割って1余らない素数が g_plist の使用範囲にあれば表は使わず、二分探索で求める。
static vector<int32_t> G_pi2n1_tbl; // [ClaudeCode加筆]
static bool G_pi2n1_tbl_ok = false; // [ClaudeCode加筆] 表を使うか

// [ClaudeCode加筆] G_pi2n1_tbl を作る。g_plist_offset と g_plist_size が決まった後 (read_term_table の先頭) で呼ぶ
static void pi2n1_build(void)
{
  G_pi2n1_tbl_ok = false;
  if(g_plist_size <= g_plist_offset)
    return;
  // [ClaudeCode加筆] 2026/12/04 素数表をファイルで与えると素数は最大 2^32-1 になり、表が最大 4GB になる。
  // 表が 2^26 要素 (256MB, 素数が約2.7億以下) を超えるときは表を使わず、二分探索で求める。
  if((g_plist[g_plist_size - 1] >> 2) >= ((uint32_t)1 << 26))
    return;
  for(int i = g_plist_offset; i < g_plist_size; i++)
    if((g_plist[i] & 3) != 1)
      return; // 二分探索を使う
  G_pi2n1_tbl.assign((size_t)(g_plist[g_plist_size - 1] >> 2) + 1, -1);
  for(int i = g_plist_offset; i < g_plist_size; i++)
    G_pi2n1_tbl[g_plist[i] >> 2] = i;
  G_pi2n1_tbl_ok = true;
}

static inline int pi2n1_index(uint64_t t)
{
  if(G_pi2n1_tbl_ok) // [ClaudeCode加筆] 表で直接引く
    {
      if((t & 3) != 1 || (t >> 2) >= G_pi2n1_tbl.size())
	return -1;
      return G_pi2n1_tbl[t >> 2];
    }
  const uint32_t *b = g_plist + g_plist_offset, *e = g_plist + g_plist_size;
  const uint32_t *p = lower_bound(b, e, t, [](uint32_t a, uint64_t v) { return (uint64_t)a < v; });
  if(p == e || (uint64_t)*p != t)
    return -1;
  return p - g_plist;
}

// 読み込みに成功したtermの数
static unsigned g_read_ok_count = 0;

static bool str_insert_term(char *src, PrimesTermMap &rev_dst, PrimesTermTrie *tr, int end_depth)
{
  static int error_count=0;
  uint64_t list[MAX_PRIME_LIST_SIZE+2];
  int list_size = 0;
  static mpq_class gmp_x=1; //list[0] =0のときはgmp
  static mpz_class gmp_u=1; //list[1] =0のときはgmp
  char *n_buf, *buf=src;
  int flag_u = 0;

  for(int i = 0;; i++)
    {
      n_buf = strpbrk (buf, ":,./");

      if (n_buf == NULL)
	break;
      if(*n_buf == '/'){
	flag_u = 1;

	if(g_solver_select == 0) {
	  // 整数の逆数のみ受付可能。
	  ERROR_EXIT("ERROR: Bad Number: Reciprocals of integers only.\n");
	}
      }
      *n_buf = '\0';

      bool flag_use_gmp = false;

      if(i == 0){
	flag_use_gmp = str_to_gmp(buf, gmp_x);
      }
      if(i == 1 && flag_u == 1){
	flag_use_gmp = str_to_gmp(buf, gmp_u);
      }

      if(flag_use_gmp){
	list[i] = 0;
      }else{
	char *b = NULL;
	errno = 0;
	list[i] = strtoull(buf, &b, 10);

	if(errno || buf == b || *b == '/' || list[i] == 0)
	  {
	    error_count++;
	    if(error_count < 10){
	      cerr << "ERROR: Bad format: buf = " << buf << "\n";
	    }
	    if(error_count == 10)
	      cerr << "ERROR: Too many ERROR: Disable error print. " << "\n";
	    return false;
	  }
      }

      list_size = i + 1;
      buf = n_buf + 1;

      if(i >= MAX_PRIME_LIST_SIZE)
	{
	  cerr << "ERROR: Bad format: too large. buf = " << buf << "\n";
	  return false;
	}
    }
  if (list_size < (2+flag_u))
    {
      cerr << "ERROR: Bad format: too short. buf = " << buf << "\n";
      return false;
    }

  // [ClaudeCode加筆] 2026/12/03 読み込みの高速化: 行ごとに vector を作り直すと毎回メモリ確保が起きるので、
  // static にして使い回す (clear() は容量を残す)。この関数は1スレッドからしか呼ばれない。
  static PrimeIdxList prime_l;
  static PrimeIdxList expo_l;
  prime_l.clear(); // [ClaudeCode加筆]
  expo_l.clear(); // [ClaudeCode加筆]
  uint64_t t_prev = 0;
  // [ClaudeCode加筆] 2026/12/03 読み込みの高速化: 異なる素数の数が end_depth (-d) を超えたら、この行は
  // 必ず捨てる (下の「検索範囲外」) ので、それ以降の素数の番号の検索 (pi2n1_index) を省く。
  // ただし overflow の検査は従来どおり続ける。overflow の素数が見つかったときは、従来と同じ結果に
  // するため、省いた素数に範囲外のものがあったかを調べる (あれば従来はそこで return true していた)。
  int skip_from = -1; // [ClaudeCode加筆] 番号の検索を省き始めた位置 (-1: 省いていない)
  for(int i = 1+flag_u; i < list_size; i++)
    {
      uint64_t t = list[i];
      if(t >= (uint64_t )UINT_MAX)
	{
	  if(skip_from >= 0) // [ClaudeCode加筆] 省いた素数の検査 (まれにしか通らない)
	    for(int k = skip_from; k < i; k++)
	      if(list[k] != 2 && pi2n1_index(list[k]) < 0)
		return true; // [ClaudeCode加筆] 従来どおり範囲外の素数として捨てる
	  // TODO: 適切なコメントに書き換える。
	  cerr << "ERROR: overflow." << "\n";
	  return false;
	}
      if(t==2)
	continue;

      if(skip_from >= 0) // [ClaudeCode加筆] 番号の検索を省いている
	continue;
      if(prime_l.size() > (unsigned)end_depth) // [ClaudeCode加筆] ここから先は番号の検索を省く
	{
	  skip_from = i;
	  continue;
	}

      int t_index = pi2n1_index(t); // [ClaudeCode加筆] 2026/12/03 map の検索2回を二分探索1回に
      if(t_index < 0) // [ClaudeCode加筆]
	{
	  return true; // 範囲外の素数。
	}

      if(t_prev != t)
	{
	  expo_l.push_back(0);
	  prime_l.push_back(t_index);
	}
      expo_l[expo_l.size()-1]++;
      t_prev=t;
    }

  if(prime_l.size() > (unsigned)end_depth)
    {
      return true; // 検索範囲外
    }

  //メモリの後始末をしないクラスなので注意。
  // set_gmpを実行後、しきい値等で切り捨てたら、メモリリークする。
  AtanTerm at;

  if(flag_u){// 分子が2以上
    if(g_max_u!=0){
      // [ClaudeCode加筆] 2026/12/02 -e の動作を修正: 分子 u (約分前の入力値) が g_max_u より大きい項を捨てる (u > g_max_u)。
      // (旧: 常に return true で u>=2 の項をすべて捨てていた。さらに元の判定は g_max_u >= u で向きが逆だった)
      if(list[1] == 0)//GMPを使ってる。 [ClaudeCode加筆] u > UINT64_MAX >= g_max_u なので必ず捨てる
	return true;//本来はfalseだが、 falseを返すとエラー表示になるので、trueを返す。

      if(list[1] > g_max_u) // [ClaudeCode加筆] 2026/12/02 比較の向きを修正 (u > num で捨てる)
	return true;//本来はfalseだが、 falseを返すとエラー表示になるので、trueを返す。
    }
    if(list[0] !=0 && list[1] != 0){
      // [ClaudeCode加筆] gmp(mpq)と同じく約分してから保持する
      uint64_t gx = list[0], gu = list[1];
      while(gu != 0) { uint64_t r = gx % gu; gx = gu; gu = r; }
      at.set_uint64(list[0]/gx,list[1]/gx);
    }else if(list[0] ==0 && list[1] !=0){
      at.set_gmp(gmp_x/(unsigned long)list[1]); // [ClaudeCode加筆] 2026/12/04 macOS 対応: 上の str_to_gmp() と同じ理由で unsigned long に変換
    }else if(list[0] ==0 && list[1] ==0){
      at.set_gmp(gmp_x/gmp_u);
    }else {
      //想定外
      cerr << "ERROR: may be bug." << "\n";
      return true;// 本来はfalseだが、 falseを返すとエラー表示になるので、trueを返す。
    }
    if(at.is_gmp()) { // [ClaudeCode加筆] uint64 のときは下の整数比較
    if(g_min_x_over_u > at.get_gmp())
      return true; // 本来はfalseだが、 falseを返すとエラー表示になるので、trueを返す。
    } else if((unsigned __int128)g_min_x_over_u * at.get_u() > at.get_x()) // [ClaudeCode加筆] g_min_x_over_u > x/u と同値
      return true; // [ClaudeCode加筆] 上と同じ
  } else {// 分子が1.
    if(list[0] !=0) {
      at.set_uint64(list[0],1);
    }else{
      at.set_gmp(gmp_x);
    }
  }
  at.calc_cost();
  if(at.get_cost() >= g_term_cost_limit){
    // atがメモリリークしてるので注意。
    return true; // logが悪いの切り捨て
  }

#ifndef ENABLE_MULTITHREAD // [ClaudeCode加筆] 2026/12/08 AtanList_mt では -s2 は無効
  if(g_solver_select == 2) {
    at.calc_sign(prime_l, expo_l);
  }
#endif

  // [ClaudeCode加筆] 2026/12/04 term の番号 ux_index は int (IndexType)。2^31-1 を超えると負の値になるのでエラーにする。
  if(g_atan_terms.size() > (size_t)INT_MAX)
    ERROR_EXIT(format("ERROR: Too many terms. The maximum number of terms is {}.\n", INT_MAX));
  g_atan_terms.push_back(at);
  IndexType ux_index = g_atan_terms.size() -1;


  if(g_search_mode == 0 || g_search_mode==1 || g_search_mode==2 || g_search_mode==3 || g_search_mode==10) { // [ClaudeCode加筆] 2026/12/03 -t10 を追加 (-t1 と同じく g_primes_term_map を作る)、2026/12/07 -t2, -t3 (g_subset_trie) を追加
    // [ClaudeCode加筆] -t0/-t2/-t3 (g_subset_trie あり) では rev_dst(g_primes_term_map) を使わないので作らない (メモリ節約 2026/11/30)
    if(g_subset_trie == NULL) {
    vector<IndexType> lis;
    PrimesTermMap::iterator itr = rev_dst.find(prime_l);
    if(itr != rev_dst.end())
    {
      /*これ直接push_backしたらダメなのかな?*/
      lis = itr->second;
    }
    lis.push_back(ux_index);
    rev_dst[prime_l] = lis;
    } // [ClaudeCode加筆] if(g_subset_trie == NULL) の終わり
    // [ClaudeCode加筆] -t0 高速化用のtrieと素数<->termの対応表も作る
    // (2026/11/30) ここでは素数列を貯めるだけ。trie等は読み込み後に SubsetTrie::build() で作る
    if(g_subset_trie != NULL)
      g_subset_trie->add_term(ux_index, prime_l);
  }else if (g_search_mode==12 || g_search_mode==13) { // [ClaudeCode加筆] 2026/12/07 -t2, -t3 は g_subset_trie に変更、-t12, -t13 (元の -t2, -t3) を追加
    tr->insert(prime_l,ux_index);
  }else {
    // TODO: 適切なコメントにする。
    ERROR_INTERNAL_EXIT("ERROR(internal): maybe bug.\n");
  }

  g_read_ok_count++;
  return true;
}

void read_term_table(PrimesTermMap &mr, PrimesTermTrie *tr,int end_depth, int psize)
{
  int ts_list_size = g_plist_total; // [ClaudeCode加筆] 2026/12/04 素数表をファイルで与えるようにしたので個数は g_plist_total
  if(psize > ts_list_size)
    ERROR_INTERNAL_EXIT(format("ERROR(internal): too short G_ts_list. psize = {}, ts_list_size = {}\n",psize,ts_list_size));

  uint64_t line_count = 0;
  static int error_count=0;

  // [ClaudeCode加筆] 2026/12/03 読み込みの高速化: 入力のバッファを 1MB にする (既定は 4KB 程度)。
  // stdin からまだ何も読んでいないので setvbuf を呼べる。失敗しても既定のバッファで動くので無視する。
  setvbuf(stdin, NULL, _IOFBF, 1 << 20);
  pi2n1_build(); // [ClaudeCode加筆] 2026/12/03 素数 -> 番号 の表

  // [ClaudeCode加筆] 2026/12/03 読み込みの高速化: 1行ごとに buf 全体 (10KB) を0で埋めるのをやめた。
  // fgets は読んだ行の後に '\0' を付けるので不要。読めなかった場合の判定用に先頭だけ '\0' にする。
  static char buf[LINE_BUFFER_SIZE + 1]; // [ClaudeCode加筆] 関数内 static に変更
  while(1)
    {
      buf[0] = '\0'; // [ClaudeCode加筆] 以前の「= ""」の代わり
      if(fgets (buf, LINE_BUFFER_SIZE, stdin) != buf)
	{
	  if(feof(stdin))
	     break;
	  if(ferror(stdin) || buf[0] == '\0')
	    ERROR_INTERNAL_EXIT("ERROR(internal): Stream Error\n");
	}
      //空行
      if (buf[0] == '\n')
	continue;

      //最後が改行ではない。読み込み失敗。
      int len = strnlen(buf,LINE_BUFFER_SIZE+1);
      if(buf[len-1] != '\n')
	ERROR_EXIT("ERROR: Bad format: too long line.\n");

      //コメント行
      if (buf[0] == '#')
	continue;

      // [ClaudeCode加筆] 2026/12/06 --exclude235: 行頭が "2:", "3:", "5:" の行を読み飛ばす
      if (g_exclude235 && buf[1] == ':' && (buf[0] == '2' || buf[0] == '3' || buf[0] == '5'))
	{
	  cerr << format("SKIP: {} (option --exclude235)\n", buf[0]);
	  continue;
	}

      //以下読み込み成功の処理
      line_count++;

      bool stat = str_insert_term(buf, mr, tr, end_depth);

      if(!stat)
	{
	  error_count++;
	  if(error_count < 10)
	    cerr << "SKIP: " << buf << "\n";
	  if(error_count == 10)
	    cerr << "Too many SKIP: disable error print.\n";
	}
    }

  g_log << "# Total reading term = " << g_read_ok_count << endl;
}
