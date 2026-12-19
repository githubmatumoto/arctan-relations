\\ -*- gp-script -*-
/*
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  last updated : 2026年11月24日 (JST)

  1. arctan関係式の係数を計算するプログラム
	   - atan_solver()
     使い方は asc_sample.gp, asc_sample_V.gp を参照ください。

  2. 既知の公式のチェックをするプログラム
	   - atan_check()
     使い方は asc_sample.gp を参照ください。

  PARI/GP 2.11以降が必要です。
	http://pari.math.u-bordeaux.fr/

更新履歴:

2014/12/13, atan_check()を追加
2014/12/13, Web掲載版:rev1543
2015/1/5, atan_solver0()を追加
2015/1/5, atan_solver2()を追加
2015/1/5, atan_solver0()の引数は正の整数のみを受け付けていたが、
	  有理数 x/y, x>y を受け付けるよう拡張。

         atan_solver0()でマチンの公式(4*atan(1/5)-atan(1/239))を求める
	 ときは、 atan_solver0([5,239])のように逆数を与える仕様になってます。

	 そのため、旧版で正の整数のみ受け付けていたというのは、
         atan(1/x)という形の整数の逆数のみ可能だったということです。新
         しい版で有理数に拡張したというのは、atan(y/x) (y<x)を受け付け
         るようにしたという話です。

	 注意:今回の改定は自作アルゴリズムを採用しているため、誤る可能
	 性が否定できません。私は整数論はよくわからない。


2015/1/5, collect_prime()の引数は正の整数のみを受け付けていたが、
        正の有理数 x/y, x>y を受け付けるよう拡張。

2015/1/5, collect_prime()を巨大な整数に対して高速化。簡単に素因数
	分解できなかった場合は擬似素数とみなすように変更。
	この変更により、計算を誤る可能性があります。
	特に2重ベクトルの式の判断で誤判定の可能性が否定できない。

2015/1/6, atan_solver0()で、素因数分解で擬似素数を採用した場合は
		  素数リストに[pseudo]を表示するように変更。
2015/1/8, 実行例を別ファイル atan_solve_check_sample.gpに分離。

2015/1/12, Web掲載版:rev1560
2015/1/14, Web掲載版:rev1568
2015/1/18, プログラムの整理
2015/1/18, 旧形式への変換で
	  atan_table_k7ov.txt.gz/atan_table_u-all.txt.gz + atan_check

          の組み合わせでメモリ不足エラーになる修正。原因は複素数乗算の絶対値が
	  大きくなりすぎていたためなので、閾値設置して戦略変更。

2015/1/18, Web掲載版:rev1574

2016/5/5, 一部バグ修正。vecsortを追加。
		   NG: setsearch(XX, 0)
		   Good: setsearch(vecsort(XX), 0)
2016/7/20, Web掲載版:rev1644
	   ヘッダにemacsのgp-script-mode用の記述追加しています。
2016/11/11, 別表のarctan関係式の全リストのリンク先を修正。計算時間を修正。
2017/2/12,  atan_check()の説明文の修正。
2017/2/12,  関数atan_solver0_hint()追加。
2022/6/9,   コメント修正。並んでない場合はvecsort挿入必要
2022/6/9,   関数atan_solver_V()追加。
2026/7/21,  用語の間違いの修正。擬似素数(pseudoprime)と記載している文章は
	   確率的素数(Probable Prime)の間違い。

	   プログラムの中やprint文が表示する文章に「pseudo」という単語
	   が表れるが修正していない。

	   ※擬似素数とは、合成数だけど、素数みたいない性質を示す整数。
	   ※確率的素数とは、素数かもしれないし合成数かもしれない。

2026/7/27, バージョンを示す変数追加。
           atan_solve_check_version = 20260727

2026/7/27, Claude AI デバック版。atan_solve_check_version = 20260808
       下記を修正。

   バグ修正:
	 NG時の返り値が誤り。
	 atan(1)でlogがエラーになる。
	 ゼロ解の出力結果を正規化。
	 concat()からsetunion()に修正

   文法修正：
	local()をmy()に修正。

	説明文のファイル名修正:
	NG: atan_solver_check.gp (rが多い)
	Good:  atan_solve_check.gp

2026/8/3, atan_solver()の返り値の意味が変更になってます。
	  flag_zeroの意味が修正されています。

          2重ベクトル解を展開するフラグ作成
          flag_expand_vector = 1;

2026/8/5,関数の使い方の説明を下記ファイルに移動
         asc_sample.gp, asc_sample_V.gp

2026/8/9: 用語修正。同次連立方程式の用語を正しく修正。
  	 ベクトルが一つの式 -> 単一基底ベクトルの式
         2重ベクトルの式 -> 複数基底ベクトルの式
         2重ベクトルの解 -> 複数基底ベクトルの解

2026/8/9:  Claude AI デバック版。
         flag_zero=1のバグ修正。
         Xのリストに負の数が入ったときのエラー処理追加。
	 print()に未定義変数が含まれていたのを除去。
*/

/*編集作業メモ:

外部公開時、下記のファイルの内容とatan_solve_check.gpの仕様の再確認

     asc_sample.gp, asc_sample_V.gp
     asc_special1.gp, asc_special2.gp

atan_table*.gz更新時は下記ファイルのリンク先や計算時間を更新する。

    atan_table_kXX_history.html
*/

/*PARI/GP実行時間を速くするための補足

(Linux向け)PARI/GPを長時間実行する場合は、gpコマンド実行時に別の端末か
らtopコマンドを実行してgpのCPU占有率を見てみてください。多くの場合は常
時99%になると思います。90%以下の場合はgpが作業ファイルディレクトリ/tmp
に作るファイルの書き込みに時間がかかっている可能性があります。/tmpを
RAM-DISKに変更すると改善する可能性があります。UbuntuではRAM-DISKは
/dev/shmです。以下のコマンドを打ち込んで作業ファイルディレクトリを変更
し、gpを再度実行し、top コマンドでCPU占有率を比較してみてください。

	export GPTMPDIR=/dev/shm

常時設定する場合は ~/.bashrcに加筆すれば良いです。

*/

/**************************************************************************

					以下プログラム本体

**************************************************************************/
/*引数が足りないユーザ定義関数をエラーとする*/
default(strictargs, 1);

/*
	旧版と挙動を変更したため、互換性のため。
	atan_solve_check_version =
*/
atan_solve_check_version = 20260812;

/*
 atan_solver制御パラメーター
 下記の「正常出力+例外出力Z,z,V,Vz,Vn」については
 asc_sample.gp,asc_sample_V.gp参照ください。

 0の場合: すべて(正常出力+例外出力Z,z,V,Vz,Vn)を表示する。
 1の場合: 正常出力+例外出力z,V,Vz,Vnを表示する。(例外出力Zを除外)
 2の場合: 正常出力+例外出力zを表示する。(例外出力Z,V,Vz,Vnを除外)
 3の場合: 正常出力を表示する。
 4の場合: 正常出力(K!=0)を表示する。正常出力(K==0)を表示しない。

 ※2015年版と挙動が変更になってます。

*/
flag_zero=0;

/*複数基底ベクトルの式を
  展開しない=0
  展開する=1

  展開する場合、表示形式が少し変更になります。
  asc_sample_V.gp参照ください。
*/
flag_expand_vector = 0;

/*
  公式の評価値 n の表示形式を制御する変数。
  0: 円周率10000桁を計算するのに必要なテイラー級数の総和。
  1: 1/log(X)の総和。
*/
flag_logsum=0;


/* 2015/1/18, atan_solver_aux()より分離 */
print_logsum(X, K) =
{
	my(i);
	\\print("print_logsum: X= ", X);
	my(num = 0.0);
	my(have_one = 0);
	for(i=1,#X,
		if(K[i]==0, next);
		\\Calude AI デバック
		\\log(1)がエラーになるので修正。
		if(X[i] == 1, have_one=1; next);

		num += 1.0 / log(X[i])
	);

	\\改行無し
	if (flag_logsum==0,
	   num = round(log(10)*5000*num);
	   if(have_one,  num = 10^9);
	   print1(num);
	   return;
	);

   if(have_one,  num = 10^9);
   printf("%.8f", num);
}

/*
	係数行列の符号計算の関数。詳細は後述の説明参照

	返り値:
		printで画面に表示した式の数。
		->	同じ式Xを与えてもflag_zeroの値によって返り値が変わります。

	flag_atan_solver_alg  = 0;
		-> ステルマーのオリジナル+整数の逆数以外に拡張。

	flag_atan_solver_alg = 1;
		-> pari/gpのfactor()を使いガウス素数の素因数分解を行う。

上記いずれの場合も同じ結果(注)になります。0の場合は作者のオリジナルの
拡張が行われてますので、検証時は0と1で同じ結果になるか確認ください。

注: 0の場合は手抜き素因数分解を行いますので、確率的素数が使われる場合
があります。その場合は、素数リストにpseudoという文字が加わります。

*/
flag_atan_solver_alg = 0;

atan_solver(X) =
{
	if(#X == 0 || vecmin(X) <= 0, print("ERROR: atan_solver: Bad Input X=",X); return(0));
	if(flag_atan_solver_alg == 0,
		return(atan_solver0(X, [])), \\ ステルマーのオリジナル+整数の逆数以外に拡張。
		return(atan_solver1(X)) \\ pari/gpのfactor()を使う。
	);
}

/*
 2017/2/12追加
 atan_solver0_hint(X, HintP)

 atan_solver0()で「 flag_tenuki_factor=1;」として、素数リストを空にした
 場合は確率的素数が使われる場合があるが、確率的素数をHintPとして与えて、
 完全な素因数分解を試みる。

 注意: 計算時間がとてもかかる可能性あり。
*/
atan_solver0_hint(X, HintP) =
{
	my(i);
	my(P=[]);
   	for(i = 1, #HintP,
		  \\Calude AI デバック, concat()からsetunion()に修正
	  	  if(HintP[i] <= Normal_factor_limit, P = setunion(P, [HintP[i]]); next);
	  	  my(p = factor(HintP[i]));
	  	  P= setunion(P, p[,1]~);
   );

   return (atan_solver0(X, P));
}


/* 2015/1/18追加
   この関数はatan_solver_aux()が使っている。

flag_print_plist

	  1: 素数リストを表示する
	  0: 素数リストを表示しない
*/
flag_print_plist=1;

print_plist(P) =
{
	my(i, plen, s_p);
	if(flag_print_plist==0, return());
	plen = length(P);
	s_p =vecsort(P);
	print1("., [");
	for(i =1,  plen,
	if(s_p[i] == -1, print1("pseudo"), print1(s_p[i]));
		if(i < plen, print1(",")););
	print1("]");
}


/***************************************************

	  以下の変数、 prime_collect()の制御に使う変数。
	  この関数はatan_solver0()が使っている。

****************************************************/

/*
  素数収集の時に極端に大きいX[i]に対して
   0: 常にpari/gpのfactor()を使う。
   1: 手抜き素因数分解を行う。確率的素数が含まれる可能性が有る。

注意事項: 0 にすると手抜き素因数分解を行いませんが、非常に遅くなります。
2015年1月以降の6項式全リスト(atan_table_k6.txt.gz)に対して0で処理すると
数ヶ月かかると思います。

制限事項: 手抜き素因数分解は、整数の逆数以外の関係式の場合、早々にあき
らめて確率的素数と評価する可能性有り。atan(y/x)の第一項の(y^2+x^2)があ
る程度小さい値である事を想定してプログラムしているが、整数の逆数以外の
関係式の場合、第一項から大きい値の場合がある。


*/
flag_tenuki_factor=1;

/*
  手抜き素因数分解の閾値。flag_tenuki_factor=1の場合、以下の数値
  より大きい時は確率的素数が含まれる可能性が有る方法を取る。

  atan(y/x)で、 (x^2 + y^2) > Normal_factor_limit  のときに手抜き。
*/
Normal_factor_limit = 10^12;
\\Normal_factor_limit = 10^4;
\\Normal_factor_limit = 100;

/*
 確率的素数と評価する時は、factor()の第二引数で素数の範囲を制限して評価する。
 制限された素数の範囲内で割れなければ確率的素数の評価する。
 Ref: http://pari.math.u-bordeaux.fr/dochtml/html.stable/Arithmetic_functions.html

 第二引数で渡す素数の範囲

 通常gpを起動した時に表示されるprimelimitの値を書いておけばよいと思います。
*/
Factor_Arg2_lim = 500000;

\\default(primelimit, Factor_Arg2_lim);
\\if(Factor_Arg2_lim > default(primelimit), Factor_Arg2_lim = default(primelimit));
\\print(default(primelimit));

/*
  手抜き素因数分解flag_tenuki_factor=1を使う時、

   0: 正常に素因数分解を行った。手抜き素因数分解を実施しなかった。
   1: 手抜き素因数分解が行われた。確率的素数が含まれる可能性がある。

  この変数はprime_collect()が呼ばれるたびに0にリセットされ、
  手抜き素因数分解が実施されると1になる。
*/
flag_have_pseudo_prime=0;


/*********************************************************************

					関数定義部

*********************************************************************/

/*
  atanのk概算
  2015/1/18, atan_solver_aux()より分離
*/

calc_atan_k(X, K) =
{
   my(i);
   my(s = sum(i=1,#X, atan( 1 / X[i]) * K[i]));

   \\ Pi/4の何倍か計算する。
   return(s / (Pi/4));
}

/*
  atanの公式表示
  2015/1/18, atan_solver_aux()より分離
*/
flag_HideZeroTerms = 0; \\ 0*a(x)を表示する。
\\flag_HideZeroTerms = 1; \\ 0*a(x)を表示しない。

print_alist(X, K) =
{
	my(i);

	my(flag=flag_HideZeroTerms);

	\\Kがゼロベクトルなら何も表示しなくなるので、0a(x)を表示に変更。
	if(K==0, flag=0);

	for(i=1, #X,
	    if(K[i] > 0, print1("+"));
		if(K[i] == 0,
			if(flag == 0,
				print1("+"),
				\\ else
				next)
		);
	    if(K[i] < 0, print1("-"));
	    if(abs(K[i]) == 1,
			print1("a(",1/X[i],")"),
			print1(abs(K[i]),"a(",1/X[i],")")
		);
	);
}

/*
  素数収集
*/
flag_collect_prime_debug=0;
flag_collect_prime_tenuki_debug=0;
collect_prime(X) =
{
	my(i, j);
    flag_have_pseudo_prime=0; \\ global 変数

	my(P = []); \\ 素数が入る
	if(#X == 0, return (P));
	my(Y = []); \\ 合成数が入る


	for(i = 1, #X,
		my(x2n1= numerator(X[i])^2 + denominator(X[i])^2);\\整数の逆数以外に拡張(2015/1/5)
	    if(x2n1%2==0, x2n1=x2n1/2);\\素数2で割る。

		\\既知の素数で割る。
		for(j = 1, #P, while(x2n1%P[j]==0, x2n1/=P[j]));
		if(flag_tenuki_factor==1 && x2n1 > Normal_factor_limit,
			Y = concat(Y, x2n1); next);
		\\factor()に対して素因数分解の制限は指示していないが、
		\\ごくまれにfactor()が素因数分解に失敗し、確率的素数と
		\\なる場合があります。
		my(p = factor(x2n1));
		P = setunion(P, p[,1]~);
	);

	if(#Y > 0,
		if(flag_collect_prime_debug==1,
			print("# in collect_prime()");
			print("# using tenuki, X=",X);
			print("#			   Y=",Y);
			print("#			   P=",P);
		);
		return(collect_prime_tenuki(Y, P))
	);
	return(P);
}

/*
  素数収集, 手抜き版

  X: ベクトル。合成数が入ってる。
  P: ベクトル。素数が入ってる。
*/

collect_prime_tenuki(X,P) =
{
	my(i, j);

	if(#X == 0, return (P));

	my(Y=X);
	for(i = 1, #X,
		for(j = 1, #P,
			while(Y[i]%P[j] == 0,
				Y[i] /= P[j]
			)
		)
	);

	\\割り切れた値を除去
	Y=setminus(Set(Y), [1]);
	if(#Y == 0, return (P));

	my(y1 = Y[1]);

	\\ 制限値以下は通常の素因数分解
	if(y1 <= Normal_factor_limit,
	 	my(p = factor(y1));
		P = setunion(P, p[,1]~);
		return (collect_prime_tenuki(Y[2..#Y], P));
	);

	\\ GCDなどする素因数分解
	my(Z=[]);
	my(flag = 0);
	for(i=2, #Y,
		my(g=gcd(Y[i],y1));
		if(g == 1, Z=setunion(Z, [Y[i]]); next);
		flag++;
		Z = setunion(Z, [g]);
		Z = setunion(Z, [Y[i]/g]);
		Z = setunion(Z, [y1/g]);
	);

	if(flag > 0, return (collect_prime_tenuki(Z,P)));

	\\ すなおに素因数分解すると時間かかるので制限付き

	if(flag_collect_prime_tenuki_debug==1,
		print1("# In collect_prime_tenuki(): factor of a very large number : ",y1));

	my(p = factor(y1, Factor_Arg2_lim));
	p = p[,1]~;

	\\ 因数分解失敗。確率的素数のフラグを立てる。
	if(p[1] == y1,
		flag_have_pseudo_prime=1;
		if(flag_collect_prime_tenuki_debug==1,
			print(" : fail, using pseudo prime."));
		P = setunion(P, [y1]);
		return(collect_prime_tenuki(Z,P))
	);

	\\ [制限付き]の素因数分解成功。

	flag = 0;
	for(i=1, #p,
	    if(p[i] < Factor_Arg2_lim,
			P = setunion(P, [p[i]]), \\ 制限値以下は素数として登録
			Z = setunion(Z, [p[i]]);flag=1 \\制限値より大きいのは再度試す。
		)
	);
	if(flag_collect_prime_tenuki_debug==1,
		if(flag==0, print(" : ok."), print(" : retry.")));
	return(collect_prime_tenuki(Z,P));
}

/*
  atan_solver() 関係の関数群

  Ref: http://www.jjj.de/arctan/arctanpage.html
  Ref: http://cm.hit-u.ac.jp/~kobayashi/topics/arctan.pdf
*/

/*
	K=0の式で同一の式の符号違いが出ないように
    符号調整
*/
atan_zero_team_serialize(K) = {
	my(i);
	for(i=1, #K,
		if(K[i] == 0,
			next);
	 	if(K[i] < 0,
			\\print("NEG K, K=",K);
			K=-K;);
	 	break
	);
	return(K);
}

atan_solver_print(X, P, K, pstr) =
{
	my(k_count_zero, k);
	k_count_zero = #select(x -> x == 0, K);\\ Kにゼロが入ってる0の数

    if(k_count_zero == #X && flag_zero >= 1,
		return(0));

	\\ 組み込み関数atan()を使った調査
	k = calc_atan_k(X, K);
	if(k < 0, k = -k; K=-K);\\ atanの式をプラスに修正する。
	\\表示
	\\ 結果に"BUG"と表示された場合は数学的な誤りがある。作者に指摘してほしい。
	if(abs(k-round(k)) > 0.01, print1("BUG: "), k=round(k));

	\\k>0だけどatan(1/x)にゼロ倍が含まれるの出力抑制
	if(flag_zero >= 3 && k_count_zero > 0, return(0));

    if(flag_zero >= 4 && k==0, return(0));

	\\ゼロ解(0 * PI/4=)の場合は、先頭の符号を+にする。
	\\Calude AI デバック
	if(k==0,
		K=atan_zero_team_serialize(K));

	my(pstr2 = "");
	\\print("pstr (2) = ",pstr);

	\\atan(1/x)にゼロ倍が含まれる
	if(0< k_count_zero && k_count_zero < #X, pstr2 = "z");

	\\atan(1/x)がすべてゼロ倍
	if(k_count_zero == #X,pstr2 = "Z");

	if(flag_expand_vector == 0,
		if(length(pstr)>0,
			pstr2=pstr
	));
	if(flag_expand_vector != 0,
		pstr2=concat(pstr,pstr2);
		if(pstr2 == "V", pstr2 = "Vn");
	);

	if(length(pstr2) > 0, print1(pstr2, ": "));

	print_logsum(X, K);
	print1(", ",k,", ");
	print_alist(X, K);
	print_plist(P);
	print(".");
	return(1);
}

atan_solver_aux(X, P, M, {pstr=""}) =
{
	\\print("pstr (1) = ",pstr);
	\\ 係数を算出。
	my(K = matkerint(M));
	\\print("M= ", M);
	\\print("K= ", K);

	my(klen= matsize(K));
	my(mlen = matsize(M));

	\\ 解なし。ゼロベクトルを作る。
	if(klen[2] == 0, return(atan_solver_print(X, P, vector(#X), pstr)));

	\\ 単一基底ベクトルの式
	if(klen[2] == 1, return(atan_solver_print(X, P, K[,1]~, pstr)));

	\\複数基底ベクトルの式

	if(flag_zero >= 2, return(0));

    	pstr = concat(pstr,"V");
	my(ret_stat = 0);
	for(i=1, klen[2],
		ret_stat += atan_solver_print(X, P, K[,i]~, pstr);
	);

	\\複数基底ベクトルの式を展開するか否か。
	if(flag_expand_vector == 0, return(ret_stat));

	\\複数基底ベクトルの式を展開

	my(i,j,k);

	\\ Kを正規化.
	my(Kunion=[]);
	for(i=1, klen[2],
		my(tmp = K[,i]~);
		tmp = atan_zero_team_serialize(tmp);
		\\print("tmp = ", tmp);
		Kunion = setunion(Kunion, [tmp~]);
	);

	K = Kunion; \\ 後処理で集合演算している。
	\\

	\\print("K     = ", K);
	\\print("Kunion= ", Kunion);
	\\for(i=1, klen[2]-1, \\ こっちでも良い気がするが
	for(i=1, #X-1, \\ 念のためこっち。
		my(flag=0);
		forsubset([#X, i], j,
			my(M1 = M);
			\\print("j = ", j);
			for(k=1, #j,
	    		\\print("i[j] = ", j[k]);
				\\matidは単位行列。
				my(tmp = matid(#X)[j[k],]);
				M1 = matconcat([M1; tmp]);
			);
			\\print("M1= ", M1);
			my(K1 = matkerint(M1));
			\\print("K1= ", K1);
			if(#K1 == 0, next);

			for(k=1, #K1,
				my(tmp = K1[,k]~);
				tmp = atan_zero_team_serialize(tmp);
				Kunion = setunion(Kunion, [tmp~]);
			);
			flag+=1;
	  	);
		\\print("flag=", flag);
	  	if(flag==0,
			\\print("SKIP");
			break);
	);
	\\print("K= ", K);
	\\print("Kunion0 = ", Kunion);
	Kunion = setminus(Kunion, K);
	\\print("Kunion1 = ", Kunion);
	for(i=1, #Kunion,
		ret_stat += atan_solver_print(X, P, Kunion[i]~, pstr));

	return(ret_stat);
}

/*
  atan_solver0_sign(X,P)
  2015/1/18, atan_solver_aux()より符号確定部分離
 */
atan_solver0_sign(X,P) =
{
	my(i, j);

	my(M = matrix(#P, #X)); \\係数の行列。

	\\ 行列の作成
	for(i=1, #X,
		\\ numerator()	 : 分子, 但しX[]は逆数のため、実際は分母
		\\ denominator() : 分母, 但しX[]は逆数のため、実際は分子
		my(x2n1=denominator(X[i])^2 + numerator(X[i])^2);
		for(j=1, #P,
			while(x2n1%P[j]==0,
				M[j,i]=M[j,i]+1;
				x2n1=x2n1/P[j]
			);
		);
		if(x2n1 > 2, print("ERROR: atan_solver0_sign: Logical Error: X = ", X); return([]));
	);
	for(i=1, #P,
		my(flag=0);
		for(j=1, #X,
			if(M[i,j] == 0, next);
			if(flag==0, flag=j; next);
			if(flag > 0,
				my(flag_logical_check=0); \\ 作者のオリジナルの拡張のため、反例が無いか確認
				\\ numerator()	 : 分子, 但しX[]は逆数のため、実際は分母
				\\ denominator() : 分母, 但しX[]は逆数のため、実際は分子
				my(tmp1 = numerator(X[j])*denominator(X[flag]));
				my(tmp2 = numerator(X[flag])*denominator(X[j]));
				if((tmp1+tmp2)%P[i] == 0, flag_logical_check++; M[i,j]=-M[i,j]);
				if((tmp1-tmp2)%P[i] == 0, flag_logical_check++);
				if(flag_logical_check != 1, print("ERROR: atan_solver0_sign: Logical Error: X = ", X); return([]))
			)
		)
	);
	return (M);
}

/*
- atan_solver0(X, {P=[]})

 連立方程式の符号確定に、ステルマーのオリジナルの方法を使う。
 Pは空でも動くが素因数分解するので効率が悪い。引数で与えるのがベター。
 但し、Xに分数が可能なように拡張。Xは約分済みであること。

 作者のオリジナルの拡張が行われてますので、検証時はatan_solver1()
 の結果と比較して確認ください。
*/

atan_solver0(X, {P=[]}) =
{
	\\ 素数表。空でも自動的につくる。
	if(#P == 0,
	    P = collect_prime(X)
	);

	my(M = atan_solver0_sign(X, P));

	if(#M==0, return(0));\\プログラムのバグ

	if(flag_have_pseudo_prime==1,
		P=concat(-1, P));\\確率的素数が有る場合は素数リストに[1-1]を追加。
	return (atan_solver_aux(X, P, M));
}

/*
- atan_solver1(X)

連立方程式の符号確定にpari/gpのfactor()をもちいてガウス整数の素因数分解
を行なう。Xは分数でも可。但し約分済みであること。

自作のアルゴリズムが混ざってないため、念のための実行時はこれを用いる。

ガウス整数の因数分解を毎回行っている。高速化を目指すなら、事前に因数分
解を行い、表にし方がよいが、面倒なので省略。

第二引数のdummy_arg_Pは過去との互換のため。
*/
atan_solver1(X, {dummy_arg_P=[]}) =
{
	my(i, j, k);

	my(P = []); \\ この関数はPを作成するので引数で渡す必要はない。

	my(M = matrix(#X,0)); \\係数の行列。プログラムの都合でMは転置行列を作っている。

	for(i=1, #X,
		\\ガウス整数の因数分解
		\\factor()に対して素因数分解の制限は指示していないが、
		\\ごくまれにfactor()が素因数分解に失敗し、ノルムが確率的素数と
		\\なる場合があります。

		my(b = factor(numerator(X[i])+denominator(X[i])*I));
		\\行列M作成
		for(j=1,length(b~),
			my(pp = b[j,1]);
		    my(n = norm(pp));
			if(n==1 || n==2, next); \\ Gauss整数の単数と1+iを無視
			my(p_index=0);
		    for(k=1, #P, if(P[k] == n, p_index = k; break));
            if(p_index==0, \\素数表Pに無い素数の場合P,Mを拡張する。
				\\素数表Pに無い素数nの場合P,Mを拡張する。
				P = concat(P, [n]);
				M = concat(M, matrix(#X, 1));
				p_index = #P
			);
			\\符号判定
			if(real(pp) < imag(pp), b[j,1] *= -I);
			M[i,p_index]=b[j,2] * sign(imag(b[j,1]));
		);
	);
	M = M~;
	return (atan_solver_aux(X, P, M));
}

/*
- atan_solver2(X, P, S)
gp2cでC言語に変換して使うためのインターフェース用。

連立方程式の符号を引数Sで与える。Pは必ず与えること。この関数のみ引数の
数が違う。

検索用の本体プログラムは非公開です。面倒な素因数分解等は、C言語側で表を
用いて行っている。

Sは本来行列であるがC言語のインターフェースで用いているため、引数を渡すのが
面倒なのでベクトルにしている。
*/
atan_solver2(X, P, S) =
{
	my(i, j);

	if(#X * #P != #S || #X ==0 || #P == 0,
	    print("ERROR: atan_solver2: Bad Input X=",X, ", P=", P, ", S=", S);
		return(0)
	);

	my(M = matrix(#P, #X)); \\係数の行列。

	\\ Sは本来行列だが、面倒なので、ベクトルで渡して、行列に読み替え。
	for(i=1, #P,
  	    for(j=1, #X,
		  M[i,j] = S[(j-1)*#P + i]
		)
	);
	return(atan_solver_aux(X, P, M));
}

/* 2重ベクトルの式を分解する。 add 2022/6/9
 あまり賢いことしてないので、遅いです。
*/

atan_solver_V(X, {flag=4}) =
{
	my(save_flag_zero,i,s, ret_stat);
	save_flag_zero = flag_zero;
	flag_zero = flag;
	ret_stat = 0;
	for(i=2,#X,
		forsubset([#X,i], s,
			ret_stat += atan_solver(vecextract(X, s))
		)
	);
	flag_zero = save_flag_zero;
	return(ret_stat);
}

/**************************************************************************
既知の公式のチェックをするプログラム

 Ref: http://mathworld.wolfram.com/Machin-LikeFormulas.html
 https://www.pluto.ai.kyutech.ac.jp/~matumoto/dvi/pi.pdf, page 33.

 2重ベクトルの式でも正常と判断されるので注意。
**************************************************************************/

/*
 2015/1/18追加。 (実質的な)約分関数
 絶対値は変わっても問題なく、偏角のみ情報が必要なため。
*/
my_gcd(mul_g) =
{
	\\return(mul_g);\\ debug;

	my(g = gcd(abs(real(mul_g)), abs(imag(mul_g))));
	if(g > 1, return(mul_g / g), return(mul_g));
}

/*
  atan_check_aux_mul()
  複素数を使った調査。 atan_check(X, K) より分離

*/
atan_check_aux_mul(X, K, k) =
{
	my(i);
	my(mul = 1);
	for(i=1, #X,
		my(tmp = numerator(X[i])-denominator(X[i])*I);
		my(mul0 = tmp^abs(K[i]));
		mul0 = my_gcd(mul0);
		\\ mul = mul * conj(mul0)は, mul = mul / mul0 と同じ
		if(K[i] > 0,
			mul = mul*mul0,
			\\ else
			mul = mul*conj(mul0));
		mul = my_gcd(mul);
	);

	\\print("mul_log=",log(abs(mul))/log(10));
	my(flag_ok = 0);
	if(k % 4 == 1 && real(mul) == -imag(mul), flag_ok=1);
	if(k % 4 == 2 && real(mul) == 0, flag_ok=1);
	if(k % 4 == 3 && real(mul) == imag(mul), flag_ok=1);
	if(k % 4 == 0 && imag(mul) == 0, flag_ok=1);

	if(flag_ok == 0,return(1)); \\ NG
	return(0); \\ GOOD
}

/*
 2015/1/18追加。
 ばかでっかい式は複素数で計算すると巨大になりメモリ不足を起こすので閾値以上は
 atan_solver0()のエンジンを呼び出して演算行列を作り
 それを連立方程式として解くのではなく、Kを代入して0になる事を確認。
*/
atan_check_aux_stoermers_sign(X, K) =
{
	my(i, j, s);

	my(P = collect_prime(X));
	my(M = atan_solver0_sign(X, P));

	if(#M == 0,	return(1));

	if(flag_logsum2_debug==1,
		print("K=",K);
		print("M1=",M));

	M *= K~;

	if(flag_logsum2_debug==1,
		print("M2=",M));

	\\ Mがゼロ行列なら正常。0を返す。
	\\ pari/gpのif文ではゼロ行列はFALSEという判断になる。

	if(!M, return(0)); \\ GOOD

	return(1); \\ NG
}

atan_check(X, K) =
{
	\\ ばかでっかい式の評価変更のdebug. 呼び出し先で使うのでlocal宣言で正しい。
	local(flag_logsum2_debug =0); \\ disable
	\\local(flag_logsum2_debug =1); \\ enable

	\\ ばかでっかい式の評価変更のしきい値。10^BigNum_limitをしきい値とする。
	\\ しきい値を超えると別戦略になります。
	my(BigNum_limit = 10000);
	\\my(BigNum_limit = 1); \\ デバッグ

	my(i);

	my(ret_stat = 0);
	\\K[#K]=1; \\ noize

	if(#X != #K || vecmin(X) <= 0,
		print("ERROR: atan_check: Bad Input X=",X, ", K=", K); return (1)
	);

	\\ 最大公約数で割る。多くの場合不要ですが。
	my(g = abs(gcd(K)));
	if(g > 1,K = K/g);

	\\ 事前にパラメータ計算
	my(flag_have_zero=0); \\ Kにゼロが入っているか否か
	if(setsearch(vecsort(K), 0) > 0, flag_have_zero=1);

	\\ 組み込み関数atan()を使った調査
	my(k = calc_atan_k(X, K));
	if(k < 0, k = -k; K = -K);\\ atanの式をプラスに修正する。
	if(abs(k-round(k)) > 0.01, print1("NG: "); ret_stat=1, k=round(k));

	\\この計算式で大体atan_check_aux_mul()の内部計算で使う複素数の絶対値になります。
	\\なお、実際はmy_gcd()でしつこく通分しているので、もうちょっと小さい値になってます。
	my(logsum2 = 0); \\ あまりにでかい式はあきらめる。
	for(i=1,#X,logsum2 += log(X[i]) * abs(K[i]));
	logsum2 /= log(10);

   	if(flag_logsum2_debug==1,
		printf("%.3f, ", logsum2);
		print(X,K));

	\\ すでにNGの式も再度評価させる。
   	if(flag_logsum2_debug==1,
		ret_stat =0);

   	\\ 複素数を使った調査
   	my(flag_bignum=0);
   	if(ret_stat == 0,
	    if(BigNum_limit < logsum2, \\ あまりにでかい式はあきらめて、別の評価関数を使う
	   		if(flag_logsum2_debug==1,
				print("big num, call atan_solver(): num = ",logsum2));
			flag_bignum=1;
			ret_stat = atan_check_aux_stoermers_sign(X, K),
			\\ else
			ret_stat = atan_check_aux_mul(X, K, k)
		);
		if(ret_stat == 1, print1("NG: "));
   	);

   	\\ k>0だけどatan(1/x)にゼロ倍が含まれる
   	if(flag_have_zero == 1 && ret_stat == 0,
		print1("z: "); ret_stat=1);

   	print_logsum(X, K);
    print1(", ",k,", ");
   	print_alist(X, K);
   	print(".");
    \\if(flag_bignum==1, print("# big"));
    return (ret_stat);
}

/* EOF */
