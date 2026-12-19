\\ -*- gp-script -*-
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
\\
atan_solve_gp_version = 20261209;
flag_zero=1;
flag_non_inv_integer_weight_log=1.5;
\\flag_non_inv_integer_weight_log=1.0;


collect_prime(X) =
{
    my(i, xlen, p, ret, x2n1);
    xlen = length(X);
    ret = [];
    for(i = 1, xlen,
	x2n1= numerator(X[i])^2 + denominator(X[i])^2;\\整数の逆数以外に拡張(2015/1/5)
	if(x2n1%2==0, x2n1=x2n1/2);
	p = factor(x2n1);
	p = p[,1]~;
	ret = setunion(ret, p)
    );
    return(ret);
}


/*
  atan_solver() 関係の関数群

*/

atan_solver_aux(X, P, M) =
{
    my(K, klen, xlen, stat, s, k, i, j, logatan, logatan_u, logatan_org, logatan_diff, min_x, flag_have_zero, ret_stat);
    ret_stat = 0;
    stat = 0;
    \\ 係数を算出。
    K=matkerint(M);
    klen = length(K);
    xlen = length(X);
    \\ Kが空行列だった場合、ゼロ行列を作る。
    if(klen == 0,
	    if(flag_zero > 0, return(ret_stat));K=matrix(xlen,1); stat = 1,
	    ret_stat = 1;

    );
    klen= matsize(K);\\二重ベクトルの場合がある
    if(klen[2] > 1, stat=2; if(flag_zero > 0,  return(ret_stat)));

    for(i=1, klen[2],
	logatan=0.0; logatan_diff=0.0; min_x=X[1];\\級数の収束の速さ
	\\ atanの式をプラスに修正する。
	s=0;
	flag_have_zero=0;
	for(j=1,xlen,
	    if(K[j,i]==0, flag_have_zero=1; next);
	    s+=atan(1/X[j])*K[j,i];
	    logatan += 5000 * log(10) / log(X[j]);
	    if(denominator(X[j]) > 1, logatan_diff += (flag_non_inv_integer_weight_log-1)*5000 * log(10) / log(X[j]));
	    if(min_x > X[j], min_x = X[j]);
	);
	logatan_org = round(logatan + logatan_diff);
	logatan_u = round(logatan);
	min_x = round(min_x);
	if(s<0, s = -s; K=-K);
	\\ Pi/4の何倍か計算する。
	k = s / (Pi/4);
	\\表示
	if(abs(k-round(k)) > 0.01 , print1("NG: "), k=round(k));

	\\ flag_zero 仕様変更。2014/11/24
	if(flag_zero >= 3 && k==0, next);\\ゼロ解(0 * PI/4=)の場合は表示しない。
	if(flag_zero >= 2 && flag_have_zero==1, next);\\ atan(1/x)にゼロ倍が含まれる解を表示しない。

	if(stat == 1, if(flag_zero >= 1, next, print1("Z: ")));\\自明なゼロ解
	if(stat == 2, if(flag_zero >= 1, next, print1("V: ")));\\2重ベクトル
	if(stat == 0 && flag_have_zero == 1, print1("z: "));\\ 自明なゼロ解ではないが、atan(1/x)にゼロ倍が含まれる

	\\ゼロ解(0 * PI/4=)の場合は、先頭の符号を+にする。
	if(k==0, if(K[1,i]<0, for(j=1,xlen,K[j,i]=-K[j,i])));

	print1(xlen,", ",logatan_u,", ",logatan_org,", ",min_x,", ",k,", ");
	for(j=1,xlen,if(K[j,i]>=0,print1("+"));print1(K[j,i],"*a(",1/X[j],")"));
	if(flag_zero == 0,
	    print("., ",P,"# ",M,", ",K,"."),
	    print("., ",vecsort(P),".")); \\ 仕様変更。sortする。2014/11/24
     );
     return(ret_stat);
}

/*
- atan_solver0(X,P)

 連立方程式の符号確定に、ステルマーのオリジナルの方法を使う。
 Pは空でも動くが素因数分解するので効率が悪い。引数で与えるのがベター。
 但し、Xに分数が可能なように拡張。Xは約分済みであること。

 一部自作アルゴリズムを用いているので、結果が誤っていることを想定してください。
*/
atan_solver0(X,P) =
{
    my(xlen, plen, M, i, j, x2n1, flag, flag_non_inv, flag_logical_check, tmp1, tmp2);

    xlen = length(X);
    plen = length(P);\\ 素数表。空でも自動的につくる。
    if(xlen == 0, print("ERROR: atan_solver0: Bad Input X=",X, ", P=", P); return(0));
    if(plen == 0, P = collect_prime(X); plen = length(P));

    M = matrix(plen, xlen); \\係数の行列。
    flag_non_inv = 0; \\ Xに分数が有るか?
    \\ 行列の作成
    for(i=1,xlen,
	x2n1=X[i]^2+1;
        \\ denominator() : 分母, 但しX[]は逆数のため、実際は分子
	if(denominator(X[i])>1, x2n1*=(denominator(X[i])^2);flag_non_inv++);
	for(j=1,plen,
	    while(x2n1%P[j]==0,
		M[j,i]=M[j,i]+1;
		x2n1=x2n1/P[j]
	    );
	);
	if(x2n1 > 2, print("ERROR: atan_solver0: Logical Error: X = ", X); return(0));
	);

    \\ 符号の確定
    \\
    if(flag_non_inv == 0,
	    \\ ステルマーのオリジナルの方法。
	    for(i=1, plen,
		flag=0;
		for(j=1, xlen,
		    if(M[i,j] == 0, next);
		    if(flag==0, flag=j; next);
		    if(flag > 0,
			    if((X[j]+X[flag])%P[i] == 0, M[i,j]=-M[i,j]));
		)
	    );
	    return (atan_solver_aux(X, P, M));
    );

    \\print("# using bunsu kakutyou");
    \\ 分数に拡張
    for(i=1, plen,
	flag=0;
	for(j=1, xlen,
	    if(M[i,j] == 0, next);
	    if(flag==0, flag=j; next);
	    if(flag > 0,
		    flag_logical_check=0; \\ アルゴリズムが自作のため、反例が無いか確認
		    \\ numerator()   : 分子, 但しX[]は逆数のため、実際は分母
                    \\ denominator() : 分母, 但しX[]は逆数のため、実際は分子
		    tmp1 = numerator(X[j])*denominator(X[flag]);
		    tmp2 = numerator(X[flag])*denominator(X[j]);
		    if((tmp1+tmp2)%P[i] == 0, flag_logical_check++; M[i,j]=-M[i,j]);
		    if((tmp1-tmp2)%P[i] == 0, flag_logical_check++);
	            if(flag_logical_check != 1, print("ERROR: atan_solver0: Logical Error: X = ", X); return(0))
 	    )
       )
    );
    return (atan_solver_aux(X, P, M));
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
atan_solver1(X, P) =
{
    my(xlen, plen, M, i, j, pp, n, k, flag, b);

    xlen = length(X);
    M = matrix(xlen,length(P)); \\係数の行列。プログラムの都合でMは転置行列を作っている。
    for(i=1,xlen,
	\\ガウス整数の因数分解
	b = factor(numerator(X[i])+denominator(X[i])*I);
	\\行列M作成
	for(j=1,length(b~),
            pp = b[j,1];
	    n = norm(pp);
	    if(n==1 || n==2, next); \\ Gauss整数の単数と1+iを無視
	    plen = length(P);
	    flag=0;
	    for(k=1, plen, if(P[k] == n, flag=k; break));
            if(flag==0, \\素数表Pに無い素数の場合P,Mを拡張する。
		flag = plen + 1;
		P = concat(P, [n]);
		M = concat(M, matrix(xlen,1));
	    );
            \\符号判定
	    if(real(pp) < imag(pp), b[j,1] *= -I);
	    M[i,flag]=b[j,2] * sign(imag(b[j,1]));
    ););
    M = M~;
    return (atan_solver_aux(X, P, M));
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
atan_solver2(X, P, S) =
{
    my(xlen, plen, slen, M, i, j);

    xlen = length(X);
    plen = length(P);
    slen = length(S);
    if(xlen * plen != slen || xlen ==0 || plen == 0,
	print("ERROR: atan_solver2: Bad Input X=",X, ", P=", P, ", S=", S); return(0));

    M = matrix(plen, xlen); \\係数の行列。

    \\ Sは本来行列だが、面倒なので、ベクトルで渡して、行列に読み替え。
    for(i=1, length(P),
	for(j=1, xlen,
	    M[i,j] = S[(j-1)*plen + i]
	)
    );
    return(atan_solver_aux(X, P, M));
}
/*
\\atanの係数を求める。
atan_solver1([5,239],[]); \\マチンの公式
atan_solver1([8,18],[]);
atan_solver1([2,3],[]);
atan_solver1([8,18/5],[]);
atan_solver2([2,5,23/11], [5,13],[1,0,0,-1,-2,1]);
atan_solver1([2,3,7],[]);
atan_solver1([5,122,229,239,1252,246303],[]);
atan_solver1([7,79/3],[]); \\ オイラーの公式
*/
