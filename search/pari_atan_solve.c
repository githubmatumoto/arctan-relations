/*
  License: GNU General Public License v2.0 or later
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  last updated : 2026年12月19日 (JST)
*/

#include <inttypes.h>
#include <pari/pari.h>
// [ClaudeCode加筆] 未使用のため <stdbool.h> を削除

/*
Ref: http://www.jjj.de/arctan/arctanpage.html
  リンク先にあるpdf参照。

*/

/* ZERO 解の出力制御*/
int g_flag_zero=1;

/* 非整数の逆数の重み */
double g_non_inv_integer_weight=1.5;

static pari_sp mem_start;
static GEN GP_EXP;

#define BUFFER_LEN 2000

void pari_solver_init(void)
{
  pari_init(10000000,500000); // [ClaudeCode加筆] スタックを1000000から拡大 (2026/11/27)
  GP_EXP=gp_read_str("0.00000000000001");
  //pariprintf("EXP=%Z\n", GP_EXP);

  mem_start = avma;

}

// [ClaudeCode加筆] atan_solve_legacy.c は gp2c の生成物で未使用変数の警告が出るため、この include の間だけ警告を抑制 (2026/12/01)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#include "atan_solve_legacy.c"
#pragma GCC diagnostic pop

void init_global_value()
{
  char buffer[BUFFER_LEN];

  flag_zero = stoi(g_flag_zero);

  buffer[0]='\0';
  sprintf(buffer, "%f", g_non_inv_integer_weight);
  if(buffer[0]=='\0')
    {
      printf("ERROR: bad term_list\n");
      exit(1);
    }

  flag_non_inv_integer_weight_log = strtor(buffer, DEFAULTPREC);
}

/* [ClaudeCode加筆] 2026/12/04 素数の配列 a_prime_list を、この関数と atan_solver*() で const int から const uint32_t に変更 */
GEN gen_prime_list(const uint32_t a_prime_list[], int pl_size)
{
  int i;

  GEN prime_list = cgetg(pl_size+1, t_VEC);

  for(i=0; i < pl_size; i++)
    {
      gel(prime_list, i + 1) = utoi(a_prime_list[i]); // [ClaudeCode加筆] 2026/12/04 素数は最大 2^32-1 なので uint32_t と utoi
    }

  return prime_list;
}

GEN gen_term_xu_list(const uint64_t a_term_list[], int tl_size)
{
  int i;
  GEN term_list = cgetg(tl_size+1, t_VEC);
  for(i=0; i < tl_size; i++)
    {
      char buffer_x[BUFFER_LEN];
      char buffer_u[BUFFER_LEN];
      buffer_x[0]='\0';
      buffer_u[0]='\0';
      sprintf(buffer_x, "%"PRIu64, a_term_list[i*2]);
      if(buffer_x[0]=='\0')
	{
	  printf("ERROR: bad term_list\n");
	  exit(1);
	}
      sprintf(buffer_u, "%"PRIu64, a_term_list[i*2+1]);
      if(buffer_u[0]=='\0')
	{
	  printf("ERROR: bad term_list\n");
	  exit(1);
	}
      gel(term_list, i + 1) = gdiv(readseq(buffer_x), readseq(buffer_u));
    }
  return term_list;
}

GEN gen_term_xu_list_str(const char*const a_term_list[], int tl_size)
{
  int i;
  GEN term_list = cgetg(tl_size+1, t_VEC);
  for(i=0; i < tl_size; i++)
    {
      gel(term_list, i + 1) = readseq((char *)a_term_list[i]); // [ClaudeCode加筆] readseq の引数が char* のためキャスト (2026/12/01)
    }
  return term_list;
}

/*
  64bit integerのinterface
*/
int atan_solver0_64bit(const uint32_t a_prime_list[], int pl_size,
		      uint64_t a_term_list[], int tl_size)
{
  int i;

  init_global_value();

  GEN prime_list = gen_prime_list(a_prime_list, pl_size);

  GEN term_list = cgetg(tl_size+1, t_VEC);

  for(i=0; i < tl_size; i++)
    {
      char buffer[BUFFER_LEN];
      buffer[0]='\0';
      sprintf(buffer, "%"PRIu64, a_term_list[i]);
      if(buffer[0]=='\0')
	{
	  printf("ERROR: bad term_list\n");
	  exit(1);
	}
      gel(term_list, i + 1) = readseq(buffer);
    }

  int ret = 0;
  GEN ret0 = atan_solver0(term_list, prime_list, DEFAULTPREC);
  if(gequal1(ret0))
    ret = 1;

  //stackのclear
  avma = mem_start;

  return ret;
}

int atan_solver0_str(const uint32_t a_prime_list[], int pl_size,
		     const char*const a_term_list[], int tl_size)
{
  int i;

  init_global_value();

  GEN prime_list = gen_prime_list(a_prime_list, pl_size);

  GEN term_list = cgetg(tl_size+1, t_VEC);

  for(i=0; i < tl_size; i++)
    {
      gel(term_list, i + 1) = readseq((char *)a_term_list[i]); // [ClaudeCode加筆] readseq の引数が char* のためキャスト (2026/12/01)
    }

  int ret = 0;
  GEN ret0 = atan_solver0(term_list, prime_list, DEFAULTPREC);
  if(gequal1(ret0))
    ret = 1;

  //stackのclear
  avma = mem_start;

  return ret;
}

int atan_solver1_64bit(const uint32_t a_prime_list[], int pl_size,
			uint64_t a_term_list[], int tl_size)
{
  init_global_value();

  GEN prime_list = gen_prime_list(a_prime_list, pl_size);
  GEN term_list = gen_term_xu_list(a_term_list, tl_size);

  int ret = 0;
  GEN ret0 = atan_solver1(term_list, prime_list,  DEFAULTPREC);

  if(gequal1(ret0))
    ret = 1;

  //stackのclear
  avma = mem_start;

  return ret;
}

int atan_solver1_str(const uint32_t a_prime_list[], int pl_size,
			const char*const a_term_list[], int tl_size)
{
  init_global_value();

  GEN prime_list = gen_prime_list(a_prime_list, pl_size);
  GEN term_list = gen_term_xu_list_str(a_term_list, tl_size);

  int ret = 0;
  GEN ret0 = atan_solver1(term_list, prime_list,  DEFAULTPREC);

  if(gequal1(ret0))
    ret = 1;

  //stackのclear
  avma = mem_start;

  return ret;
}


// [ClaudeCode加筆] 2026/12/02 未使用 (テスト用 main からも呼ばれない) のためコメントにした
/*
int atan_solver2_64bit(const uint32_t a_prime_list[], int pl_size,
			   const uint64_t a_term_list[], const int8_t a_sign_list[], int tl_size)
{
  int i;

  init_global_value();

  GEN prime_list = gen_prime_list(a_prime_list, pl_size);
  GEN term_list = gen_term_xu_list(a_term_list, tl_size);

  GEN sign_list = cgetg(tl_size*pl_size+1, t_VEC);

  for(i=0; i < tl_size*pl_size; i++){
    gel(sign_list, i+1) = stoi(a_sign_list[i]);
  }

  int ret = 0;
  GEN ret0 = atan_solver2(term_list, prime_list, sign_list, DEFAULTPREC);

  if(gequal1(ret0))
    ret = 1;

  //stackのclear
  avma = mem_start;

  return ret;
}
*/

int atan_solver2_str(const uint32_t a_prime_list[], int pl_size,
			   const char*const a_term_list[], const int8_t a_sign_list[], int tl_size)
{
  int i;

  init_global_value();

  GEN prime_list = gen_prime_list(a_prime_list, pl_size);
  GEN term_list = gen_term_xu_list_str(a_term_list, tl_size);

  GEN sign_list = cgetg(tl_size*pl_size+1, t_VEC);

  for(i=0; i < tl_size*pl_size; i++){
    gel(sign_list, i+1) = stoi(a_sign_list[i]);
  }

  int ret = 0;
  GEN ret0 = atan_solver2(term_list, prime_list, sign_list, DEFAULTPREC);

  if(gequal1(ret0))
    ret = 1;

  //stackのclear
  avma = mem_start;

  return ret;
}

/* [ClaudeCode加筆]
  高速版 atan_solver2 (2026/11/27 追加)

  atan_solver2_str() + atan_solver_aux() と同じ結果を出す。
  項(term)ごとに不変な値
    X        = readseq(str)
    A = atan(1/X)
    L = 5000*log(10)/log(X)
    D = (w-1)*5000*log(10)/log(X)   (Xが整数でない場合のみ, w=flag_non_inv_integer_weight_log)
  を初回だけ同じ式・同じ精度で計算し、gcloneでヒープに保存して再利用する。
  計算式と加算順序はgp2cの生成コードと同一なので、出力はビット単位で一致する。
*/
typedef struct {
  GEN x, a, l, d; /* d は Xが整数の場合 NULL [ClaudeCode加筆] */
  char *inv_str;  /* ginv(X) の文字列 (出力の a(...) 部分) [ClaudeCode加筆] */
} TermCache;

static TermCache *g_term_cache = NULL;  /* 項インデックス -> キャッシュ (1024から倍々に拡張) [ClaudeCode加筆] */
static long g_term_cache_size = 0;      /* g_term_cache の要素数 [ClaudeCode加筆] */
static GEN g_cache_0_01 = NULL;  /* strtor("0.01") [ClaudeCode加筆] */
static GEN g_cache_pi4 = NULL;   /* divrs(mppi(prec), 4) [ClaudeCode加筆] */
static GEN g_cache_flag_zero = NULL;     /* flag_zero のコピー [ClaudeCode加筆] */
static GEN g_cache_flag_non_inv = NULL;  /* flag_non_inv_integer_weight_log のコピー [ClaudeCode加筆] */
static int g_cache_inited = 0;          /* atan_cache_init() 済みか [ClaudeCode加筆] */

/* 定数・フラグをgcloneで保持する [ClaudeCode加筆] */
static void atan_cache_init(void)
{
  if(g_cache_inited)
    return;
  /* g_flag_zero, g_non_inv_integer_weight は pari_solver_init()以降に変化しない [ClaudeCode加筆] */
  init_global_value();
  g_cache_flag_zero = gclone(flag_zero);
  g_cache_flag_non_inv = gclone(flag_non_inv_integer_weight_log);
  g_cache_0_01 = gclone(strtor("0.01", DEFAULTPREC));
  g_cache_pi4 = gclone(divrs(mppi(DEFAULTPREC), 4));
  avma = mem_start;
  g_cache_inited = 1;
}

/* 項idxが登録済みか [ClaudeCode加筆] */
int atan_term_is_registered(int idx)
{
  return idx < g_term_cache_size && g_term_cache[idx].x != NULL;
}

/* 項idx(文字列str)の X, atan(1/X), log等を計算してキャッシュに登録する [ClaudeCode加筆] */
void atan_term_register(int idx, const char *str)
{
  const long prec = DEFAULTPREC;
  pari_sp av = avma;

  atan_cache_init();

  if(idx >= g_term_cache_size)
    {
      long n = g_term_cache_size ? g_term_cache_size : 1024;
      while(n <= idx) n *= 2;
      g_term_cache = (TermCache*)realloc(g_term_cache, sizeof(TermCache)*n);
      if(g_term_cache == NULL)
	{
	  printf("ERROR: out of memory in %s\n", __FUNCTION__);
	  exit(1);
	}
      memset(g_term_cache + g_term_cache_size, 0, sizeof(TermCache)*(n - g_term_cache_size));
      g_term_cache_size = n;
    }
  if(g_term_cache[idx].x != NULL)
    return;

  GEN X = readseq((char*)str);
  TermCache *c = &g_term_cache[idx];
  c->x = gclone(X);
  c->a = gclone(gatan(ginv(X), prec));
  c->l = gclone(gdiv(gmulsg(5000, glog(stoi(10), prec)), glog(X, prec)));
  if (gcmpgs(denominator(X, NULL), 1) > 0)
    c->d = gclone(gdiv(gmul(gmulgs(gsubgs(g_cache_flag_non_inv, 1), 5000), glog(stoi(10), prec)), glog(X, prec)));
  else
    c->d = NULL;
  {
    char *t = GENtostr(ginv(X));
    c->inv_str = strdup(t);
    pari_free(t);
    if(c->inv_str == NULL)
      {
	printf("ERROR: out of memory in %s\n", __FUNCTION__);
	exit(1);
      }
  }
  avma = av;
}

/* [ClaudeCode加筆]
  小さな整数行列の核の次元を厳密に求める (2026/11/27 追加)

  A[i][j] = S[j*plen + i] (plen行 x xlen列, atan_solver2()のMと同じ)。
  __int128 の分数無し消去(Bareiss)で階数を求め、核が1次元なら原始的な
  整数ベクトル v (符号は不定) を返す。
  返り値: 核の次元。オーバーフロー等で判定できない場合は -1。
*/
#define SK_MAX 64        /* 行列サイズの上限 [ClaudeCode加筆] */
typedef __int128 sk_int; /* [ClaudeCode加筆] */

/* __int128 の絶対値・GCD [ClaudeCode加筆] */
static sk_int sk_abs(sk_int a) { return a < 0 ? -a : a; }
static sk_int sk_gcd(sk_int a, sk_int b)
{
  a = sk_abs(a); b = sk_abs(b);
  while (b) { sk_int t = a % b; a = b; b = t; }
  return a;
}
/* |a| が 2^100 を超えたら危険とみなす [ClaudeCode加筆] */
static int sk_big(sk_int a)
{
  const sk_int lim = ((sk_int)1) << 100;
  return a > lim || a < -lim;
}

static int small_kernel128(const int8_t *S, int plen, int xlen, long v[])
{
  sk_int A[SK_MAX][SK_MAX];
  int pivcol[SK_MAX], ispiv[SK_MAX];
  int i, j, k, r = 0;
  sk_int prev = 1;

  if (plen > SK_MAX || xlen > SK_MAX)
    return -1;
  for (i = 0; i < plen; i++)
    for (j = 0; j < xlen; j++)
      A[i][j] = S[j*plen + i];
  for (j = 0; j < xlen; j++)
    ispiv[j] = 0;

  /* Bareiss: 行 r に列 c の非ゼロのピボットを持ってくる [ClaudeCode加筆] */
  for (int c = 0; c < xlen && r < plen; c++)
    {
      int p = -1;
      for (i = r; i < plen; i++)
	if (A[i][c] != 0) { p = i; break; }
      if (p < 0)
	continue;
      if (p != r)
	for (j = 0; j < xlen; j++)
	  { sk_int t = A[p][j]; A[p][j] = A[r][j]; A[r][j] = t; }
      for (i = r + 1; i < plen; i++)
	{
	  for (j = c + 1; j < xlen; j++)
	    {
	      sk_int t = A[r][c] * A[i][j] - A[i][c] * A[r][j];
	      if (t % prev != 0) /* Bareissでは割り切れるはず。念のため検査 [ClaudeCode加筆] */
		return -1;
	      A[i][j] = t / prev;
	      if (sk_big(A[i][j]))
		return -1;
	    }
	  A[i][c] = 0;
	}
      prev = A[r][c];
      pivcol[r] = c;
      ispiv[c] = 1;
      r++;
    }

  int dim = xlen - r;
  if (dim != 1)
    return dim;

  /* 核が1次元: 自由変数 f を1とし、分数 num/den で後退代入 [ClaudeCode加筆] */
  int f = -1;
  for (j = 0; j < xlen; j++)
    if (!ispiv[j]) { f = j; break; }

  sk_int num[SK_MAX], den[SK_MAX];
  for (j = 0; j < xlen; j++) { num[j] = 0; den[j] = 1; }
  num[f] = 1;

  for (k = r - 1; k >= 0; k--)
    {
      int c = pivcol[k];
      /* A[k][c] x_c = - sum_{j>c} A[k][j] x_j [ClaudeCode加筆] */
      sk_int sn = 0, sd = 1;
      for (j = c + 1; j < xlen; j++)
	{
	  if (A[k][j] == 0 || num[j] == 0)
	    continue;
	  /* sn/sd += A[k][j]*num[j]/den[j] [ClaudeCode加筆] */
	  sk_int tn = A[k][j] * num[j], td = den[j];
	  sk_int g = sk_gcd(sd, td);
	  sk_int nn = sn * (td / g) + tn * (sd / g);
	  sk_int nd = sd / g * td;
	  if (sk_big(nn) || sk_big(nd) || sk_big(tn))
	    return -1;
	  g = sk_gcd(nn, nd);
	  if (g > 1) { nn /= g; nd /= g; }
	  sn = nn; sd = nd;
	}
      /* x_c = -sn / (sd * A[k][c]) [ClaudeCode加筆] */
      sk_int xn = -sn, xd = sd * A[k][c];
      if (sk_big(xd))
	return -1;
      if (xd < 0) { xn = -xn; xd = -xd; }
      sk_int g = sk_gcd(xn, xd);
      if (g > 1) { xn /= g; xd /= g; }
      num[c] = xn; den[c] = xd;
    }

  /* 共通分母を掛けて整数化し、原始的にする [ClaudeCode加筆] */
  sk_int L = 1;
  for (j = 0; j < xlen; j++)
    {
      sk_int g = sk_gcd(L, den[j]);
      L = L / g * den[j];
      if (sk_big(L))
	return -1;
    }
  sk_int w[SK_MAX], G = 0;
  for (j = 0; j < xlen; j++)
    {
      w[j] = num[j] * (L / den[j]);
      if (sk_big(w[j]))
	return -1;
      G = sk_gcd(G, w[j]);
    }
  for (j = 0; j < xlen; j++)
    {
      w[j] /= G;
      if (w[j] > LONG_MAX/4 || w[j] < -(LONG_MAX/4))
	return -1;
      v[j] = (long)w[j];
    }
  return 1;
}

/* [ClaudeCode加筆]
  small_kernel128() の int64 版 (高速)。演算はすべてオーバーフロー検査付き。
  オーバーフローしたら -2 を返す (small_kernel() が __int128 版でやり直す)。
*/
typedef long long sk64; /* [ClaudeCode加筆] */
/* オーバーフロー検査付き演算 [ClaudeCode加筆] */
#define SK_MUL(a,b,r) do{ if(__builtin_mul_overflow((a),(b),&(r))) return -2; }while(0)
#define SK_ADD(a,b,r) do{ if(__builtin_add_overflow((a),(b),&(r))) return -2; }while(0)
#define SK_SUB(a,b,r) do{ if(__builtin_sub_overflow((a),(b),&(r))) return -2; }while(0)
/* [ClaudeCode加筆] */
static sk64 sk64_gcd(sk64 a, sk64 b)
{
  if (a < 0) a = -a;
  if (b < 0) b = -b;
  while (b) { sk64 t = a % b; a = b; b = t; }
  return a;
}

static int small_kernel64(const int8_t *S, int plen, int xlen, long v[])
{
  sk64 A[SK_MAX][SK_MAX];
  int pivcol[SK_MAX], ispiv[SK_MAX];
  int i, j, k, r = 0;
  sk64 prev = 1;

  if (plen > SK_MAX || xlen > SK_MAX)
    return -1;
  for (i = 0; i < plen; i++)
    for (j = 0; j < xlen; j++)
      A[i][j] = S[j*plen + i];
  for (j = 0; j < xlen; j++)
    ispiv[j] = 0;

  for (int c = 0; c < xlen && r < plen; c++)
    {
      int p = -1;
      for (i = r; i < plen; i++)
	if (A[i][c] != 0) { p = i; break; }
      if (p < 0)
	continue;
      if (p != r)
	for (j = 0; j < xlen; j++)
	  { sk64 t = A[p][j]; A[p][j] = A[r][j]; A[r][j] = t; }
      for (i = r + 1; i < plen; i++)
	{
	  if (A[i][c] == 0 && prev == 1 && A[r][c] == 1)
	    continue; /* 行は変わらない [ClaudeCode加筆] */
	  for (j = c + 1; j < xlen; j++)
	    {
	      sk64 t1, t2, t;
	      SK_MUL(A[r][c], A[i][j], t1);
	      SK_MUL(A[i][c], A[r][j], t2);
	      SK_SUB(t1, t2, t);
	      if (t % prev != 0)
		return -1;
	      A[i][j] = t / prev;
	    }
	  A[i][c] = 0;
	}
      prev = A[r][c];
      pivcol[r] = c;
      ispiv[c] = 1;
      r++;
    }

  int dim = xlen - r;
  if (dim != 1)
    return dim;

  int f = -1;
  for (j = 0; j < xlen; j++)
    if (!ispiv[j]) { f = j; break; }

  sk64 num[SK_MAX], den[SK_MAX];
  for (j = 0; j < xlen; j++) { num[j] = 0; den[j] = 1; }
  num[f] = 1;

  for (k = r - 1; k >= 0; k--)
    {
      int c = pivcol[k];
      sk64 sn = 0, sd = 1;
      for (j = c + 1; j < xlen; j++)
	{
	  if (A[k][j] == 0 || num[j] == 0)
	    continue;
	  sk64 tn, td = den[j], g, a1, a2, nn, nd;
	  SK_MUL(A[k][j], num[j], tn);
	  g = sk64_gcd(sd, td);
	  SK_MUL(sn, td / g, a1);
	  SK_MUL(tn, sd / g, a2);
	  SK_ADD(a1, a2, nn);
	  SK_MUL(sd / g, td, nd);
	  g = sk64_gcd(nn, nd);
	  if (g > 1) { nn /= g; nd /= g; }
	  sn = nn; sd = nd;
	}
      sk64 xn, xd, g;
      SK_SUB(0, sn, xn);
      SK_MUL(sd, A[k][c], xd);
      if (xd < 0) { SK_SUB(0, xn, xn); SK_SUB(0, xd, xd); }
      g = sk64_gcd(xn, xd);
      if (g > 1) { xn /= g; xd /= g; }
      num[c] = xn; den[c] = xd;
    }

  sk64 L = 1, G = 0, w[SK_MAX];
  for (j = 0; j < xlen; j++)
    {
      sk64 g = sk64_gcd(L, den[j]);
      SK_MUL(L / g, den[j], L);
    }
  for (j = 0; j < xlen; j++)
    {
      SK_MUL(num[j], L / den[j], w[j]);
      G = sk64_gcd(G, w[j]);
    }
  for (j = 0; j < xlen; j++)
    {
      w[j] /= G;
      if (w[j] > LONG_MAX/4 || w[j] < -(LONG_MAX/4))
	return -1;
      v[j] = (long)w[j];
    }
  return 1;
}

/* int64版で計算し、オーバーフローしたら__int128版でやり直す [ClaudeCode加筆] */
static int small_kernel(const int8_t *S, int plen, int xlen, long v[])
{
  int ret = small_kernel64(S, plen, xlen, v);
  if (ret == -2)
    ret = small_kernel128(S, plen, xlen, v);
  return ret;
}

/* [ClaudeCode加筆]
  出力の高速化 (2026/11/27 追加)
  pari_printf("%Ps, ...") と同じ文字列をCで組み立てる。整数が long に収まらない等、
  組み立てられない場合は 0 を返す (呼び出し側で従来の pari_printf を使う)。
*/
static int fmt_small_int(char *buf, size_t n, GEN x)
{
  if (typ(x) != t_INT)
    return -1;
  if (lgefint(x) > 3)
    return -1;
  if (lgefint(x) == 3 && (ulong)x[2] > (ulong)LONG_MAX)
    return -1;
  return snprintf(buf, n, "%ld", itos(x));
}

#define FAST_LINE_SIZE 8192 /* [ClaudeCode加筆] */
/* 1行分を組み立てて pari_puts で出力する。組み立てられなければ 0 [ClaudeCode加筆] */
static int print_line_fast(GEN xlen_g, GEN logatan_u, GEN logatan_org, GEN min_x, GEN k,
			   GEN K, long i, long xlen, const int term_idx[], GEN P)
{
  char line[FAST_LINE_SIZE];
  size_t pos = 0;
  int n;
  long j;
  GEN vals[5];
  vals[0] = xlen_g; vals[1] = logatan_u; vals[2] = logatan_org; vals[3] = min_x; vals[4] = k;

  for (j = 0; j < 5; j++)
    {
      n = fmt_small_int(line + pos, FAST_LINE_SIZE - pos, vals[j]);
      if (n < 0 || pos + n + 2 >= FAST_LINE_SIZE)
	return 0;
      pos += n;
      line[pos++] = ',';
      line[pos++] = ' ';
    }
  for (j = 1; j <= xlen; j++)
    {
      GEN c = gcoeff(K, j, i);
      if (typ(c) != t_INT)
	return 0;
      if (signe(c) >= 0)
	{
	  if (pos + 1 >= FAST_LINE_SIZE)
	    return 0;
	  line[pos++] = '+';
	}
      n = fmt_small_int(line + pos, FAST_LINE_SIZE - pos, c);
      if (n < 0 || pos + n >= FAST_LINE_SIZE)
	return 0;
      pos += n;
      n = snprintf(line + pos, FAST_LINE_SIZE - pos, "*a(%s)", g_term_cache[term_idx[j-1]].inv_str);
      if (n < 0 || pos + n >= FAST_LINE_SIZE)
	return 0;
      pos += n;
    }
  /* "., " + vecsort(P) + ".\n"。P は t_VEC の t_INT [ClaudeCode加筆] */
  {
    long l = lg(P) - 1, a, b;
    long pv[SK_MAX];
    if (l > SK_MAX)
      return 0;
    for (a = 0; a < l; a++)
      {
	GEN e = gel(P, a+1);
	if (typ(e) != t_INT || lgefint(e) > 3)
	  return 0;
	pv[a] = itos(e);
      }
    for (a = 1; a < l; a++) /* 挿入ソート [ClaudeCode加筆] */
      {
	long t = pv[a];
	for (b = a - 1; b >= 0 && pv[b] > t; b--)
	  pv[b+1] = pv[b];
	pv[b+1] = t;
      }
    n = snprintf(line + pos, FAST_LINE_SIZE - pos, "., [");
    if (n < 0 || pos + n >= FAST_LINE_SIZE)
      return 0;
    pos += n;
    for (a = 0; a < l; a++)
      {
	n = snprintf(line + pos, FAST_LINE_SIZE - pos, a ? ", %ld" : "%ld", pv[a]);
	if (n < 0 || pos + n >= FAST_LINE_SIZE)
	  return 0;
	pos += n;
      }
    n = snprintf(line + pos, FAST_LINE_SIZE - pos, "].\n");
    if (n < 0 || pos + n >= FAST_LINE_SIZE)
      return 0;
    pos += n;
  }
  pari_puts(line);
  return 1;
}

/* [ClaudeCode加筆]
  atan_solver_aux() (gp2c生成コード) と同じ処理をキャッシュを使って行う

  Kpre != NULL のとき、matkerint0(M,0)の代わりに Kpre (1列, 原始的な核ベクトル,
  符号不定) を使う。核が1次元のとき matkerint の結果は ±Kpre であり、
  符号は s<0 の正規化で打ち消されるので出力は同じになる。
  ただし s が厳密に0 かつ K[1]==0 の場合は符号が出力に残るので、
  何も出力せずに -1 を返す (呼び出し側で matkerint を使ってやり直す)。
*/
static int atan_solver_aux_cached(const int term_idx[], long xlen, GEN P, GEN M, GEN Kpre)
{
  const long prec = DEFAULTPREC;
  GEN K, xlen_g = stoi(xlen);
  int ret_stat = 0, stat = 0;
  long i, j, ncol;

  K = (Kpre != NULL) ? Kpre : matkerint0(M, 0);
  if (lg(K) == 1)
    {
      if (gcmpgs(flag_zero, 0) > 0)
	return ret_stat;
      K = cgetg(2, t_MAT);
      gel(K, 1) = cgetg(xlen+1, t_COL);
      for (j = 1; j <= xlen; j++)
	gcoeff(K, j, 1) = gen_0;
      stat = 1;
    }
  else
    ret_stat = 1;

  ncol = lg(K) - 1;
  if (ncol > 1)
    {
      stat = 2;
      if (gcmpgs(flag_zero, 0) > 0)
	return ret_stat;
    }

  for (i = 1; i <= ncol; i++)
    {
      GEN logatan = real_0(prec), logatan_diff = real_0(prec);
      GEN min_x = g_term_cache[term_idx[0]].x;
      GEN s = gen_0, k, logatan_org, logatan_u;
      int flag_have_zero = 0;

      for (j = 1; j <= xlen; j++)
	{
	  const TermCache *c = &g_term_cache[term_idx[j-1]];
	  if (gequal0(gcoeff(K, j, i)))
	    {
	      flag_have_zero = 1;
	      continue;
	    }
	  s = gadd(s, gmul(c->a, gcoeff(K, j, i)));
	  logatan = gadd(logatan, c->l);
	  if (c->d != NULL)
	    logatan_diff = gadd(logatan_diff, c->d);
	  if (gcmp(min_x, c->x) > 0)
	    min_x = c->x;
	}
      if (Kpre != NULL && gequal0(s) && gequal0(gcoeff(K, 1, i)))
	return -1; /* 符号が出力に残るケース。matkerintでやり直す [ClaudeCode加筆] */
      logatan_org = ground(gadd(logatan, logatan_diff));
      logatan_u = ground(logatan);
      min_x = ground(min_x);
      if (gcmpgs(s, 0) < 0)
	{
	  s = gneg(s);
	  K = gneg(K);
	}
      k = gdiv(s, g_cache_pi4);
      if (gcmp(gabs(gsub(k, ground(k)), prec), g_cache_0_01) > 0)
	pari_printf("NG: ");
      else
	k = ground(k);

      if ((gcmpgs(flag_zero, 3) >= 0) && gequal0(k))
	continue;
      if ((gcmpgs(flag_zero, 2) >= 0) && flag_have_zero)
	continue;
      if (stat == 1)
	{
	  if (gcmpgs(flag_zero, 1) >= 0)
	    continue;
	  else
	    pari_printf("Z: ");
	}
      if (stat == 2)
	{
	  if (gcmpgs(flag_zero, 1) >= 0)
	    continue;
	  else
	    pari_printf("V: ");
	}
      if (stat == 0 && flag_have_zero)
	pari_printf("z: ");

      if (gequal0(k))
	{
	  if (gcmpgs(gcoeff(K, 1, i), 0) < 0)
	    for (j = 1; j <= xlen; j++)
	      gcoeff(K, j, i) = gneg(gcoeff(K, j, i));
	}
      if (!gequal0(flag_zero) &&
	  print_line_fast(xlen_g, logatan_u, logatan_org, min_x, k, K, i, xlen, term_idx, P))
	continue;
      pari_printf("%Ps, %Ps, %Ps, %Ps, %Ps, ", xlen_g, logatan_u, logatan_org, min_x, k);
      for (j = 1; j <= xlen; j++)
	{
	  if (gcmpgs(gcoeff(K, j, i), 0) >= 0)
	    pari_printf("+");
	  pari_printf("%Ps*a(%Ps)", gcoeff(K, j, i), ginv(g_term_cache[term_idx[j-1]].x));
	}
      if (gequal0(flag_zero))
	pari_printf("., %Ps# %Ps, %Ps.\n", P, M, K);
      else
	pari_printf("., %Ps.\n", vecsort0(P, NULL, 0));
    }
  return ret_stat;
}

/* [ClaudeCode加筆]
  atan_solver2_str()の高速版。項は文字列ではなく、atan_term_register()で
  登録済みのインデックスで渡す。
*/
int atan_solver2_idx(const uint32_t a_prime_list[], int pl_size,
		     const int term_idx[], const int8_t a_sign_list[], int tl_size)
{
  long i, j;

  atan_cache_init();
  flag_zero = g_cache_flag_zero;

  if (tl_size == 0 || pl_size == 0)
    {
      printf("ERROR: atan_solver2_idx: Bad Input\n");
      exit(1);
    }

  GEN prime_list = gen_prime_list(a_prime_list, pl_size);


  /* [ClaudeCode加筆]
    flag_zero > 0 のとき、atan_solver_aux は核が1次元の場合しか出力しない
    (0次元: 0を返す, 2次元以上: 1を返す)。核の次元と1次元の場合の核ベクトルを
    Cで厳密に求めて matkerint (LLL) を省く。判定できない場合は従来どおり。
  */
  GEN Kpre = NULL;
  if (g_flag_zero > 0)
    {
      long v[SK_MAX];
      int dim = small_kernel(a_sign_list, pl_size, tl_size, v);
      if (dim == 0)
	{
	  avma = mem_start;
	  return 0;
	}
      if (dim >= 2)
	{
	  avma = mem_start;
	  return 1;
	}
      if (dim == 1)
	{
	  Kpre = cgetg(2, t_MAT);
	  gel(Kpre, 1) = cgetg(tl_size+1, t_COL);
	  for (i = 1; i <= tl_size; i++)
	    gcoeff(Kpre, i, 1) = stoi(v[i-1]);
	}
    }

  int ret = -1;
  if (Kpre != NULL) /* flag_zero > 0 なので M は使われない [ClaudeCode加筆] */
    ret = atan_solver_aux_cached(term_idx, tl_size, prime_list, NULL, Kpre);
  if (ret == -1)
    {
      /* atan_solver2(): M[i,j] = S[(j-1)*plen + i] [ClaudeCode加筆] */
      GEN M = cgetg(tl_size+1, t_MAT);
      for (j = 1; j <= tl_size; j++)
	{
	  gel(M, j) = cgetg(pl_size+1, t_COL);
	  for (i = 1; i <= pl_size; i++)
	    gcoeff(M, i, j) = stoi(a_sign_list[(j-1)*pl_size + (i-1)]);
	}
      ret = atan_solver_aux_cached(term_idx, tl_size, prime_list, M, NULL);
    }

  //stackのclear
  avma = mem_start;

  return ret;
}

/*
  pari_gpとのインターフェス用。

  conver_type==1
  uint64(list[i])をchar*(str[i])に変換。
  str[]とlist[]の配列のサイズはlen

  conver_type==2
  uint64(list[i])をchar*(str[i])に変換。
  str[]とlist[]の配列のサイズはlen*2

  conver_type==3
  uint64(list[i])をchar*(str[i])に変換。
  str[]のサイズはlen
  list[]のサイズはlen*2

  str[i] = list[i*2]/list[i*2+1]の形で変換する。
ただし、list[i*2+1]が整数1の場合は、分母が1の場合は、
  str[i] = list[i*2]の形で変換する。
*/

#define CONVERT_BUFFER 50 // だいたい, 2*log10(2^64) + '/' + '\0' ぐらいの長さ

static inline void uint64_to_string(char *conv_str[], uint64_t list[], int len, int convert_type){
  int s = len;
  int ret;
  if(convert_type == 2 || convert_type == 3)
    s = s*2;

  const int buff_size = CONVERT_BUFFER/2;
  char buffer[s][buff_size+1];

  for(int i =0; i < s; i++){
    buffer[i][0]='\0';
    ret = snprintf(buffer[i], buff_size, "%" PRIu64, list[i]);
    if(buffer[i][0]=='\0' || ret < 1)
      {
	printf("ERROR: bad term_list in %s\n", __FUNCTION__);
	exit(1);
      }
  }

  switch(convert_type){
  case 1:
  case 2:
    for(int i = 0; i < s; i++){
      strncpy(conv_str[i], buffer[i], CONVERT_BUFFER/2);
    }
    return;
  case 3:
    for(int i = 0; i < len; i++) {
      strncpy(conv_str[i], buffer[i*2], buff_size);
      if(strcmp(buffer[i*2+1], "1")==0)
	continue;
      strncat(conv_str[i], "/", 2);
      strncat(conv_str[i], buffer[i*2+1], buff_size);
    }
    return;

  default:
    printf("ERROR: bad convert_type in %s\n", __FUNCTION__);
    exit(1);
  }
}

#ifdef MAIN
#define TEIKEIBUN  do{int pl_size = sizeof(prime_list)/sizeof(prime_list[0]);int tl_size = sizeof(term_list)/sizeof(uint64_t);uint64_to_string(buff, term_list, tl_size, 1); printf("ORG:UINT64\n"); atan_solver0_64bit(prime_list, pl_size, term_list, tl_size); printf("NEW:STR\n");atan_solver0_str(prime_list, pl_size, (const char*const*)buff /* [ClaudeCode加筆] gcc-15 の型エラー回避 */, tl_size);}while(0)
int main()
{
  const int MAX_TERM_LIST=10;
  g_flag_zero = 0;
  pari_solver_init();

  char *buff[MAX_TERM_LIST];
  for(int i = 0; i < MAX_TERM_LIST;i++) {
    buff[i] = malloc(sizeof(char)*CONVERT_BUFFER);
  }

  {
    uint32_t prime_list[]={ /* [ClaudeCode加筆] 2026/12/04 int から変更 */5,13,73,101};
    uint64_t term_list[] = {192, 239, 515, 1068, 173932};
    TEIKEIBUN;
  }
  {
    uint32_t prime_list[]={ /* [ClaudeCode加筆] 2026/12/04 int から変更 */5, 281};
    uint64_t term_list[] = {7, 53, 4443};
    TEIKEIBUN;
  }
  {
    //ゼロ解(0/pi))
    uint32_t prime_list[]={ /* [ClaudeCode加筆] 2026/12/04 int から変更 */5, 29, 269, 33461,};
    uint64_t term_list[] = {47321, 80782, 275807};
    TEIKEIBUN;
  }
  {
    //ベクトル二つ
    uint32_t prime_list[]={ /* [ClaudeCode加筆] 2026/12/04 int から変更 */5, 13, 17};
    uint64_t term_list[] = {2, 3, 4, 5, 47};
    TEIKEIBUN;
  }
  {
    uint32_t prime_list[]={ /* [ClaudeCode加筆] 2026/12/04 int から変更 */5, 13, 41,137};
    uint64_t term_list[] = {5, 237, 28322};
    TEIKEIBUN;
  }

  return 0;
}
#endif


#ifdef MAIN_EXT
/*
  有理数に拡張。

  atan(1/x) + atan(1/y)
  　 -> term_list[x,1,y,1]
  但し、tl_size は 2倍にしない。
とする。

*/
#define TEIKEIBUN  do{int pl_size = sizeof(prime_list)/sizeof(prime_list[0]);int tl_size = sizeof(term_list)/(2*sizeof(uint64_t));uint64_to_string(buff, term_list, tl_size, 3); printf("ORG:UINT64\n"); atan_solver1_64bit(prime_list, pl_size, term_list, tl_size); printf("NEW:STR\n");atan_solver1_str(prime_list, pl_size, (const char*const*)buff /* [ClaudeCode加筆] gcc-15 の型エラー回避 */, tl_size);}while(0)
int main()
{
  const int MAX_TERM_LIST=10*2;
  g_flag_zero = 0;
  pari_solver_init();

  char *buff[MAX_TERM_LIST];
  for(int i = 0; i < MAX_TERM_LIST;i++) {
    buff[i] = malloc(sizeof(char)*CONVERT_BUFFER);
  }

  {
    uint32_t prime_list[]={ /* [ClaudeCode加筆] 2026/12/04 int から変更 */5,13,73,101};
    uint64_t term_list[] = {192,1, 239,1, 515,1, 1068,1, 173932,1};
    TEIKEIBUN;
  }
  {
    uint32_t prime_list[]={ /* [ClaudeCode加筆] 2026/12/04 int から変更 */5, 281};
    uint64_t term_list[] = {7,1, 53,1, 4443,1};
    TEIKEIBUN;
  }
  {
    //ゼロ解(0/pi))
    uint32_t prime_list[]={ /* [ClaudeCode加筆] 2026/12/04 int から変更 */5, 29, 269, 33461,};
    uint64_t term_list[] = {47321,1, 80782,1, 275807,1};
    TEIKEIBUN;
  }
  {
    uint32_t prime_list[]={ /* [ClaudeCode加筆] 2026/12/04 int から変更 */5, 13, 17};
    uint64_t term_list[] = {2,1, 3,1, 4,1, 5,1, 47,1};
    TEIKEIBUN;
  }
  {
    uint32_t prime_list[]={ /* [ClaudeCode加筆] 2026/12/04 int から変更 */5, 13, 41, 137};
    uint64_t term_list[] = {5,1, 237,1, 28322,1};
    TEIKEIBUN;
  }
  {
    uint32_t prime_list[]={ /* [ClaudeCode加筆] 2026/12/04 int から変更 */13, 17};
    uint64_t term_list[] = {14,5, 21,1, 53,8};
    TEIKEIBUN;
  }
  return 0;
}
#endif
