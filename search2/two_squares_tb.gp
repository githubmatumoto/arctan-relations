/*
  License: GNU General Public License v2.0 or later
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  last updated : 2026年12月4日 (JST)

two_squares.gpのファイルをcsv形式で出力する。

*/
\\MAXP=65536;
\\MAXP=10000000;
forprime(P=5, MAXP, if(P%4==1, f=factor(P*I); print(P, ",",real(f[1,1]),",",imag(f[1,1]),"")));
