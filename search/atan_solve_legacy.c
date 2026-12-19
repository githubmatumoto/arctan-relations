/*-*- compile-command: "cc -c -o stdin.o -g -O3 -Wall -fno-strict-aliasing -ffp-contract=off -fPIC -I\"/usr/include/x86_64-linux-gnu\" stdin.c && cc -o stdin.so -shared -g -O3 -Wall -fno-strict-aliasing -ffp-contract=off -fPIC -Wl,-shared -Wl,-z,relro stdin.o -Wl,-rpath,/usr/lib/x86_64-linux-gnu -lc -lm -L/usr/lib/x86_64-linux-gnu -lpari"; -*-*/
#include <pari/pari.h>
/*
GP;install("init_stdin","vp","init_stdin","./stdin.so");
GP;install("collect_prime","D0,G,","collect_prime","./stdin.so");
GP;install("atan_solver_aux","D0,G,D0,G,D0,G,p","atan_solver_aux","./stdin.so");
GP;install("atan_solver0","D0,G,D0,G,p","atan_solver0","./stdin.so");
GP;install("atan_solver1","D0,G,D0,G,p","atan_solver1","./stdin.so");
GP;install("atan_solver2","D0,G,D0,G,D0,G,p","atan_solver2","./stdin.so");
*/
void init_stdin(long prec);
GEN collect_prime(GEN X);
GEN atan_solver_aux(GEN X, GEN P, GEN M, long prec);
GEN atan_solver0(GEN X, GEN P, long prec);
GEN atan_solver1(GEN X, GEN P, long prec);
GEN atan_solver2(GEN X, GEN P, GEN S, long prec);
/*End of prototype*/

static GEN /* -*- gp-script -*- */
/*
License: GNU General Public License v2.0 or later
作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
last updated : 2026年12月19日 (JST)

Cプログラムへの組み込み用。基本仕様変更しない。

2015/1/5, collect_prime()を整数の逆数以外も可能に拡張
2015/1/5, atan_solver0()を整数の逆数以外も可能に拡張
2026/12/1, ライセンスを記載
2026/12/9, バージョンを宣言する変数追加(atan_solve_gp_version)
ver.20150105
2026/12/9, local()をmy()に変更、未使用変数等を削除 [ClaudeCode加筆]
2026/12/9, バージョン番号を更新
ver.20261209
2026/12/19, ファイル名を atan_solve.gp から atan_solve_legacy.gp に変更 [ClaudeCode加筆]
*/
/* */
atan_solve_gp_version;
static GEN flag_zero;
static GEN flag_non_inv_integer_weight_log;
/*End of global vars*/

void
init_stdin(long prec)	  /* void */
{
  atan_solve_gp_version = pol_x(fetch_user_var("atan_solve_gp_version"));
  flag_zero = pol_x(fetch_user_var("flag_zero"));
  flag_non_inv_integer_weight_log = pol_x(fetch_user_var("flag_non_inv_integer_weight_log"));
  /* -*- gp-script -*- */
  /*
  License: GNU General Public License v2.0 or later
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  last updated : 2026年12月19日 (JST)
  
  Cプログラムへの組み込み用。基本仕様変更しない。
  
  2015/1/5, collect_prime()を整数の逆数以外も可能に拡張
  2015/1/5, atan_solver0()を整数の逆数以外も可能に拡張
  2026/12/1, ライセンスを記載
  2026/12/9, バージョンを宣言する変数追加(atan_solve_gp_version)
  ver.20150105
  2026/12/9, local()をmy()に変更、未使用変数等を削除 [ClaudeCode加筆]
  2026/12/9, バージョン番号を更新
  ver.20261209
  2026/12/19, ファイル名を atan_solve.gp から atan_solve_legacy.gp に変更 [ClaudeCode加筆]
  */
  /* */
  atan_solve_gp_version = stoi(20261209);
  flag_zero = gen_1;
  flag_non_inv_integer_weight_log = strtor("1.5", prec);
  return;
}

/*flag_non_inv_integer_weight_log=1.0; */


GEN
collect_prime(GEN X)
{
  GEN i = gen_0, xlen = gen_0, p = gen_0, ret = gen_0, x2n1 = gen_0;
  xlen = stoi(glength(X));
  ret = cgetg(1, t_VEC);
  {
    GEN i;
    for (i = gen_1; gcmp(i, xlen) <= 0; i = gaddgs(i, 1))
    {
      x2n1 = gadd(gsqr(numerator(gel(X, gtos(i)), NULL)), gsqr(denominator(gel(X, gtos(i)), NULL)));
      /*整数の逆数以外に拡張(2015/1/5) */
      if (gequal0(gmodgs(x2n1, 2)))
        x2n1 = gdivgs(x2n1, 2);
      p = factor(x2n1);
      p = gtrans(gel(p, 1));
      ret = setunion(ret, p);
    }
  }
  return ret;
}

/*
atan_solver() 関係の関数群

*/

GEN
atan_solver_aux(GEN X, GEN P, GEN M, long prec)
{
  GEN K = gen_0, klen = gen_0, xlen = gen_0, stat = gen_0, s = gen_0, k = gen_0, i = gen_0, j = gen_0, logatan = gen_0, logatan_u = gen_0, logatan_org = gen_0, logatan_diff = gen_0, min_x = gen_0, flag_have_zero = gen_0, ret_stat = gen_0, p1;
  ret_stat = gen_0;
  stat = gen_0;
  /* 係数を算出。 */
  K = matkerint0(M, 0);
  klen = stoi(glength(K));
  xlen = stoi(glength(X));
  /* Kが空行列だった場合、ゼロ行列を作る。 */
  if (gequal0(klen))
  {
    GEN p2;	  /* vec */
    if (gcmpgs(flag_zero, 0) > 0)
      return ret_stat;
    {
      long l3, l4;
      p2 = cgetg(2, t_MAT);
      for (l4 = 1; l4 <= 1; ++l4)
      {
        gel(p2, l4) = cgetg(gtos(xlen)+1, t_COL);
        for (l3 = 1; gcmpsg(l3, xlen) <= 0; ++l3)
          gcoeff(p2, l3, l4) = gen_0;
      }
    }
    K = p2;
    stat = gen_1;
  }
  else
    ret_stat = gen_1;
  klen = matsize(K);
  /*二重ベクトルの場合がある */
  if (gcmpgs(gel(klen, 2), 1) > 0)
  {
    stat = gen_2;
    if (gcmpgs(flag_zero, 0) > 0)
      return ret_stat;
  }
  p1 = gcopy(gel(klen, 2));
  {
    GEN i;
    for (i = gen_1; gcmp(i, p1) <= 0; i = gaddgs(i, 1))
    {
      logatan = real_0(prec);
      logatan_diff = real_0(prec);
      min_x = gcopy(gel(X, 1));
      /*級数の収束の速さ */
      /* atanの式をプラスに修正する。 */
      s = gen_0;
      flag_have_zero = gen_0;
      {
        GEN j;
        for (j = gen_1; gcmp(j, xlen) <= 0; j = gaddgs(j, 1))
        {
          if (gequal0(gcoeff(K, gtos(j), gtos(i))))
          {
            flag_have_zero = gen_1;
            continue;
          }
          s = gadd(s, gmul(gatan(ginv(gel(X, gtos(j))), prec), gcoeff(K, gtos(j), gtos(i))));
          logatan = gadd(logatan, gdiv(gmulsg(5000, glog(stoi(10), prec)), glog(gel(X, gtos(j)), prec)));
          if (gcmpgs(denominator(gel(X, gtos(j)), NULL), 1) > 0)
            logatan_diff = gadd(logatan_diff, gdiv(gmul(gmulgs(gsubgs(flag_non_inv_integer_weight_log, 1), 5000), glog(stoi(10), prec)), glog(gel(X, gtos(j)), prec)));
          if (gcmp(min_x, gel(X, gtos(j))) > 0)
            min_x = gcopy(gel(X, gtos(j)));
        }
      }
      logatan_org = ground(gadd(logatan, logatan_diff));
      logatan_u = ground(logatan);
      min_x = ground(min_x);
      if (gcmpgs(s, 0) < 0)
      {
        s = gneg(s);
        K = gneg(K);
      }
      /* Pi/4の何倍か計算する。 */
      k = gdiv(s, divrs(mppi(prec), 4));
      /*表示 */
      if (gcmp(gabs(gsub(k, ground(k)), prec), strtor("0.01", prec)) > 0)
        pari_printf("NG: ");
      else
        k = ground(k);
      /* flag_zero 仕様変更。2014/11/24 */
      if ((gcmpgs(flag_zero, 3) >= 0) && gequal0(k))
        continue;
      /*ゼロ解(0 * PI/4=)の場合は表示しない。 */
      if ((gcmpgs(flag_zero, 2) >= 0) && gequal1(flag_have_zero))
        continue;
      /* atan(1/x)にゼロ倍が含まれる解を表示しない。 */
      
      if (gequal1(stat))
      {
        if (gcmpgs(flag_zero, 1) >= 0)
          continue;
        else
          pari_printf("Z: ");
      }
      /*自明なゼロ解 */
      if (gequalgs(stat, 2))
      {
        if (gcmpgs(flag_zero, 1) >= 0)
          continue;
        else
          pari_printf("V: ");
      }
      /*2重ベクトル */
      if (gequal0(stat) && gequal1(flag_have_zero))
        pari_printf("z: ");
      /* 自明なゼロ解ではないが、atan(1/x)にゼロ倍が含まれる */
      
      /*ゼロ解(0 * PI/4=)の場合は、先頭の符号を+にする。 */
      if (gequal0(k))
      {
        if (gcmpgs(gcoeff(K, 1, gtos(i)), 0) < 0)
        {
          GEN j;
          for (j = gen_1; gcmp(j, xlen) <= 0; j = gaddgs(j, 1))
            gcoeff(K, gtos(j), gtos(i)) = gneg(gcoeff(K, gtos(j), gtos(i)));
        }
      }
      pari_printf("%Ps, %Ps, %Ps, %Ps, %Ps, ", xlen, logatan_u, logatan_org, min_x, k);
      {
        GEN j;
        for (j = gen_1; gcmp(j, xlen) <= 0; j = gaddgs(j, 1))
        {
          if (gcmpgs(gcoeff(K, gtos(j), gtos(i)), 0) >= 0)
            pari_printf("+");
          pari_printf("%Ps*a(%Ps)", gcoeff(K, gtos(j), gtos(i)), ginv(gel(X, gtos(j))));
        }
      }
      if (gequal0(flag_zero))
        pari_printf("., %Ps# %Ps, %Ps.\n", P, M, K);
      else
        pari_printf("., %Ps.\n", vecsort0(P, NULL, 0));
    }
  }
  /* 仕様変更。sortする。2014/11/24 */
  return ret_stat;
}

/*
- atan_solver0(X,P)

連立方程式の符号確定に、ステルマーのオリジナルの方法を使う。
Pは空でも動くが素因数分解するので効率が悪い。引数で与えるのがベター。
但し、Xに分数が可能なように拡張。Xは約分済みであること。

一部自作アルゴリズムを用いているので、結果が誤っていることを想定してください。
*/
GEN
atan_solver0(GEN X, GEN P, long prec)
{
  GEN xlen = gen_0, plen = gen_0, M = gen_0, i = gen_0, j = gen_0, x2n1 = gen_0, flag = gen_0, flag_non_inv = gen_0, flag_logical_check = gen_0, tmp1 = gen_0, tmp2 = gen_0;
  GEN p1;	  /* vec */
  xlen = stoi(glength(X));
  plen = stoi(glength(P));
  /* 素数表。空でも自動的につくる。 */
  if (gequal0(xlen))
  {
    pari_printf("ERROR: atan_solver0: Bad Input X=%Ps, P=%Ps\n", X, P);
    return gen_0;
  }
  if (gequal0(plen))
  {
    P = collect_prime(X);
    plen = stoi(glength(P));
  }
  {
    long l2, l3;
    p1 = cgetg(gtos(xlen)+1, t_MAT);
    for (l3 = 1; gcmpsg(l3, xlen) <= 0; ++l3)
    {
      gel(p1, l3) = cgetg(gtos(plen)+1, t_COL);
      for (l2 = 1; gcmpsg(l2, plen) <= 0; ++l2)
        gcoeff(p1, l2, l3) = gen_0;
    }
  }
  M = p1;
  /*係数の行列。 */
  flag_non_inv = gen_0;
  /* Xに分数が有るか? */
  /* 行列の作成 */
  {
    GEN i;
    for (i = gen_1; gcmp(i, xlen) <= 0; i = gaddgs(i, 1))
    {
      x2n1 = gaddgs(gsqr(gel(X, gtos(i))), 1);
      /* denominator() : 分母, 但しX[]は逆数のため、実際は分子 */
      if (gcmpgs(denominator(gel(X, gtos(i)), NULL), 1) > 0)
      {
        x2n1 = gmul(x2n1, gsqr(denominator(gel(X, gtos(i)), NULL)));
        flag_non_inv = gaddgs(flag_non_inv, 1);
      }
      {
        GEN j;
        for (j = gen_1; gcmp(j, plen) <= 0; j = gaddgs(j, 1))
          while (gequal0(gmod(x2n1, gel(P, gtos(j)))))
          {
            gcoeff(M, gtos(j), gtos(i)) = gaddgs(gcoeff(M, gtos(j), gtos(i)), 1);
            x2n1 = gdiv(x2n1, gel(P, gtos(j)));
          }
      }
      if (gcmpgs(x2n1, 2) > 0)
      {
        pari_printf("ERROR: atan_solver0: Logical Error: X = %Ps\n", X);
        return gen_0;
      }
    }
  }
  /* 符号の確定 */
  /* */
  if (gequal0(flag_non_inv))
  {
    /* ステルマーのオリジナルの方法。 */
    {
      GEN i;
      for (i = gen_1; gcmp(i, plen) <= 0; i = gaddgs(i, 1))
      {
        flag = gen_0;
        {
          GEN j;
          for (j = gen_1; gcmp(j, xlen) <= 0; j = gaddgs(j, 1))
          {
            if (gequal0(gcoeff(M, gtos(i), gtos(j))))
              continue;
            if (gequal0(flag))
            {
              flag = j;
              continue;
            }
            if (gcmpgs(flag, 0) > 0)
            {
              if (gequal0(gmod(gadd(gel(X, gtos(j)), gel(X, gtos(flag))), gel(P, gtos(i)))))
                gcoeff(M, gtos(i), gtos(j)) = gneg(gcoeff(M, gtos(i), gtos(j)));
            }
          }
        }
      }
    }
    return atan_solver_aux(X, P, M, prec);
  }
  /*print("# using bunsu kakutyou"); */
  /* 分数に拡張 */
  {
    GEN i;
    for (i = gen_1; gcmp(i, plen) <= 0; i = gaddgs(i, 1))
    {
      flag = gen_0;
      {
        GEN j;
        for (j = gen_1; gcmp(j, xlen) <= 0; j = gaddgs(j, 1))
        {
          if (gequal0(gcoeff(M, gtos(i), gtos(j))))
            continue;
          if (gequal0(flag))
          {
            flag = j;
            continue;
          }
          if (gcmpgs(flag, 0) > 0)
          {
            flag_logical_check = gen_0;
            /* アルゴリズムが自作のため、反例が無いか確認 */
            /* numerator()   : 分子, 但しX[]は逆数のため、実際は分母 */
            /* denominator() : 分母, 但しX[]は逆数のため、実際は分子 */
            tmp1 = gmul(numerator(gel(X, gtos(j)), NULL), denominator(gel(X, gtos(flag)), NULL));
            tmp2 = gmul(numerator(gel(X, gtos(flag)), NULL), denominator(gel(X, gtos(j)), NULL));
            if (gequal0(gmod(gadd(tmp1, tmp2), gel(P, gtos(i)))))
            {
              flag_logical_check = gaddgs(flag_logical_check, 1);
              gcoeff(M, gtos(i), gtos(j)) = gneg(gcoeff(M, gtos(i), gtos(j)));
            }
            if (gequal0(gmod(gsub(tmp1, tmp2), gel(P, gtos(i)))))
              flag_logical_check = gaddgs(flag_logical_check, 1);
            if (!gequalgs(flag_logical_check, 1))
            {
              pari_printf("ERROR: atan_solver0: Logical Error: X = %Ps\n", X);
              return gen_0;
            }
          }
        }
      }
    }
  }
  return atan_solver_aux(X, P, M, prec);
}

/*
- atan_solver1(X, P)

連立方程式の符号確定にpari/gpのfactor()をもちいてガウス整数の素因数分解
を行なう。Pは空でも、与えても効率には影響しない。常に素因数分解する。X
は分数でも可。但し約分済みであること。

自作のアルゴリズムが混ざってないため、念のための実行時はこれを用いる。

ガウス整数の因数分解を毎回行っているが、高速化を目指すなら、事前に因数
分解を行い、表にし方がよいが、面倒なので省略。

実際に用いているC++言語版のプログラムでは表にしている。
*/
GEN
atan_solver1(GEN X, GEN P, long prec)
{
  GEN xlen = gen_0, plen = gen_0, M = gen_0, i = gen_0, j = gen_0, pp = gen_0, n = gen_0, k = gen_0, flag = gen_0, b = gen_0;
  long l1;
  GEN p2;	  /* vec */
  xlen = stoi(glength(X));
  l1 = glength(P);
  {
    long l3, l4;
    p2 = cgetg(l1+1, t_MAT);
    for (l4 = 1; l4 <= l1; ++l4)
    {
      gel(p2, l4) = cgetg(gtos(xlen)+1, t_COL);
      for (l3 = 1; gcmpsg(l3, xlen) <= 0; ++l3)
        gcoeff(p2, l3, l4) = gen_0;
    }
  }
  M = p2;
  /*係数の行列。プログラムの都合でMは転置行列を作っている。 */
  {
    GEN i;
    for (i = gen_1; gcmp(i, xlen) <= 0; i = gaddgs(i, 1))
    {
      long l5;
      /*ガウス整数の因数分解 */
      b = factor(gadd(numerator(gel(X, gtos(i)), NULL), gmul(denominator(gel(X, gtos(i)), NULL), gen_I())));
      /*行列M作成 */
      l5 = glength(gtrans(b));
      {
        GEN j;
        for (j = gen_1; gcmpgs(j, l5) <= 0; j = gaddgs(j, 1))
        {
          pp = gcopy(gcoeff(b, gtos(j), 1));
          n = gnorm(pp);
          if (gequal1(n) || gequalgs(n, 2))
            continue;
          /* Gauss整数の単数と1+iを無視 */
          plen = stoi(glength(P));
          flag = gen_0;
          {
            GEN k;
            for (k = gen_1; gcmp(k, plen) <= 0; k = gaddgs(k, 1))
            {
              if (gequal(gel(P, gtos(k)), n))
              {
                flag = k;
                break;
              }
            }
          }
          if (gequal0(flag))
          {
            GEN p6, p7;	  /* vec */
            /*素数表Pに無い素数の場合P,Mを拡張する。 */
            flag = gaddgs(plen, 1);
            p6 = cgetg(2, t_VEC);
            gel(p6, 1) = gcopy(n);
            P = gconcat(P, p6);
            {
              long l8, l9;
              p7 = cgetg(2, t_MAT);
              for (l9 = 1; l9 <= 1; ++l9)
              {
                gel(p7, l9) = cgetg(gtos(xlen)+1, t_COL);
                for (l8 = 1; gcmpsg(l8, xlen) <= 0; ++l8)
                  gcoeff(p7, l8, l9) = gen_0;
              }
            }
            M = gconcat(M, p7);
          }
          /*符号判定 */
          if (gcmp(greal(pp), gimag(pp)) < 0)
            gcoeff(b, gtos(j), 1) = gmul(gcoeff(b, gtos(j), 1), gneg(gen_I()));
          gcoeff(M, gtos(i), gtos(flag)) = gmulgs(gcoeff(b, gtos(j), 2), gsigne(gimag(gcoeff(b, gtos(j), 1))));
        }
      }
    }
  }
  M = gtrans(M);
  return atan_solver_aux(X, P, M, prec);
}

/*
- atan_solver2(X, P, S)

連立方程式の符号を引数Sで与える。Pは必ず与えること。この関数のみ引数の
数が違う。

gp2cでC言語に変換して使うためのインターフェース用。

面倒な素因数分解等は、C言語側 (AtanList) で表を用いて行っている。
[ClaudeCode加筆] 2026/12/9「検索用の本体プログラムは非公開です。」を削除 (GPLで公開したため)

Sは本来行列であるがC言語のインターフェースで用いているため、引数を渡すのが
面倒なのでベクトルにしている。
*/
GEN
atan_solver2(GEN X, GEN P, GEN S, long prec)
{
  GEN xlen = gen_0, plen = gen_0, slen = gen_0, M = gen_0, i = gen_0, j = gen_0;
  GEN p1;	  /* vec */
  long l2;
  xlen = stoi(glength(X));
  plen = stoi(glength(P));
  slen = stoi(glength(S));
  if ((!gequal(gmul(xlen, plen), slen) || gequal0(xlen)) || gequal0(plen))
  {
    pari_printf("ERROR: atan_solver2: Bad Input X=%Ps, P=%Ps, S=%Ps\n", X, P, S);
    return gen_0;
  }
  {
    long l3, l4;
    p1 = cgetg(gtos(xlen)+1, t_MAT);
    for (l4 = 1; gcmpsg(l4, xlen) <= 0; ++l4)
    {
      gel(p1, l4) = cgetg(gtos(plen)+1, t_COL);
      for (l3 = 1; gcmpsg(l3, plen) <= 0; ++l3)
        gcoeff(p1, l3, l4) = gen_0;
    }
  }
  M = p1;
  /*係数の行列。 */
  
  /* Sは本来行列だが、面倒なので、ベクトルで渡して、行列に読み替え。 */
  l2 = glength(P);
  {
    GEN i;
    for (i = gen_1; gcmpgs(i, l2) <= 0; i = gaddgs(i, 1))
    {
      GEN j;
      for (j = gen_1; gcmp(j, xlen) <= 0; j = gaddgs(j, 1))
        gcoeff(M, gtos(i), gtos(j)) = gcopy(gel(S, gtos(gadd(gmul(gsubgs(j, 1), plen), i))));
    }
  }
  return atan_solver_aux(X, P, M, prec);
}

