# Tools for Finding Machin-like Formulas for Pi

by MATSUMOTO Ryuji

First edition: September 2, 2026 (JST)<BR>
Last updated: December 19, 2026 (JST)

Japanese version: [README.md](README.md)

# 1. Introduction
Some of the formulas used to compute pi are built on arctan, an inverse trigonometric function. A famous example is Machin's formula:
```
pi/4 = arctan(1) = 4arctan(1/5) - arctan(1/239)
```
There are infinitely many formulas of this kind. In Japanese we call them "arctan relations"; in English they are usually called Machin-like formulas.

There are two main algorithms for finding Machin-like formulas.

## 1.1. Chain search method
This method uses the addition formula for arctan:

```
arctan(X) + arctan(Y) = arctan((X+Y)/(1-XY))
arctan(1/x) + arctan(1/y) = arctan((x+y)/(xy-1))
```

A program for the chain search method is not included in this release.

## 1.2. Searching by common primes (Størmer's method) <a name="section1-2"></a>
Machin-like formulas have a notable property: when you factor x^2+1 for each term arctan(1/x), the same primes appear in the factorizations.
For details of the algorithm, see the following references.

[1] Kikuo Takano, "In search of arctangent relations for pi" (in Japanese: 「πのarctangent relations を求めて」), bit, April 1983.<BR>
  https://www.amazon.co.jp/dp/B09MLMWP9V

[2] Jörg Arndt, "Arctan relations for Pi", <BR>
   https://www.jjj.de/arctan/arctanpage.html

[3] 円周率.jp, "arctan formulas" (in Japanese: 「arctan系公式」), <BR>
   https://円周率.jp/formula/arctan.html

[4] MATSUMOTO Ryuji (ed.), "A collection of formulas for pi" (in Japanese: 「円周率の公式集」), section 3.5 "How to search for tan<sup>-1</sup> relations", <BR>
   https://www.pluto.ai.kyutech.ac.jp/~matumoto/dvi/pi.pdf

Here is a brief explanation of common primes.

In Machin's formula above, the common prime is 13.

```
pi/4 = 4arctan(1/5)-arctan(1/239).
5^2+1 = 2 * 13
239^2+1 = 2 * 13^4
```
In Gauss's formula, the common primes are 5 and 13.
```
pi/4 = 12arctan(1/18)+8arctan(1/57)-5arctan(1/239).
18^2+1 = 5^2 * 13
57^2+1 = 2 * 5^3 * 13
239^2+1 = 2 * 13^4
```
Of the primes that appear, 5 and 13 are primes of the form 4n+1. The search uses these 4n+1 primes as markers.

The prime 2 appears exactly once when x is odd, and does not appear when x is even.

Some formulas also contain terms of the form arctan(u/x) (1 <= u < x, gcd(x,u)=1). For these, x^2 + u^2 is factored instead.

Euler's formula is a well-known example:

```
pi/4 = 5arctan(1/7)+2arctan(3/79).
7^2+1 = 2 * 5^2
79^2+3^2 = 2 * 5^5
```
In this case, the prime 2 appears exactly once when x and u are both odd.

This release contains the programs used for the "searching by common primes" method.

# 2. Programs for building factorization tables <a name="section2"></a>

Searching by common primes (Størmer's method) uses a table of factorizations of integers of the form x^2+1.

There are several ways to build such a table; four programs are provided here.

The factorization tables produced by these programs have the following format.

A factorization table is a text file with the data for one term per line. The factorization data for arctan(u/x) has the form

```text
x/u:primeA,primeB,...,primeN.
```
Note that it is x/u, the reciprocal of u/x. What follows ":" are the prime factors of x^2 + u^2, separated by "," and terminated by ".". A prime factor is repeated as many times as its exponent.

If u is 1 (for arctan(1/x)), the form is

```text
x:primeA,primeB,...,primeN.
```
For example:

```text
2:5.
3/2:13.
3:2,5.
4:17.
5/2:29.
7:2,5,5.
```

"2:5." is the data for arctan(1/2) and represents the factorization "2^2 + 1^2 = 5".

"3:2,5." is the data for arctan(1/3) and represents the factorization "3^2 + 1^2 = 2*5".

"5/2:29." is the data for arctan(2/5) and represents the factorization "5^2 + 2^2 = 29".

## 2.1. Simple factorization ([factor4n1](./factor4n1/README_en.md))

Factors every integer of the form x^2+1 in a given range, for example 2 <= x < 10^10.

Many 4n+1 primes appear as factors, and some primes appear only once.

When there are many 4n+1 primes, the number of combinations grows very large and the search becomes difficult, so the range of primes has to be restricted.

## 2.2. Combinations with repetition ([comb4n1](./comb4n1/README_en.md))

Because a large number of 4n+1 primes makes the number of combinations very large and the search difficult, it is more efficient to restrict the range of primes.

This program generates combinations with repetition of the prime 2 and the 4n+1 primes in a given range, and finds integers of the form x^2+1. At the same time, it also searches for integers of the form x^2 + u^2 with 1 <= u < 512.

Because x^2 + u^2 easily becomes very large with this method, it is limited to x^2 + u^2 <= 2^133.

## 2.3. Sieve ([sieve4n1](./sieve4n1/README_en.md)) <a name="section2-3"></a>

Using an algorithm similar to the sieve of Eratosthenes, this program finds integers of the form x^2+1 whose prime factors are only 4n+1 primes in a given range.

For details of the algorithm, see the following references.

[5] MATSUMOTO Ryuji, "An attempt to search for computationally efficient arctan relations" (in Japanese: 「計算効率の良い arctan 関係式の探索の試み」), section 4.1 "Speeding up with a sieve", <BR>
   https://www.pluto.ai.kyutech.ac.jp/~matumoto/atan-factor-x21.pdf

[2] Jörg Arndt, "Arctan relations for Pi", <BR>
   https://www.jjj.de/arctan/arctanpage.html

An experimental CUDA version is also provided.

## 2.4. Pell equation ([pell4n1](./pell4n1/README_en.md)) <a name="section2-4"></a>

Using the Pell equation, this program finds integers of the form x^2+1 whose prime factors are only 4n+1 primes in a given range.

For details of the algorithm, see the following reference.

[6] tsujimotter, "Machin-like formulas and Pell equations" (in Japanese: 「マチン型公式とペル方程式」), <BR>
  https://tsujimotter.hatenablog.com/entry/Machin-like-formula-and-pell-equations

# 3. Programs for finding Machin-like formulas

## 3.1. Computing coefficients ([atan_solver](pari-gp/README_en.md))
This is the core of the programs for searching by common primes (Størmer's method).

It is written in PARI/GP.

Given the values of x for the terms arctan(1/x), it produces a Machin-like formula if one can be formed. For example, given [18,57,239] from Gauss's formula above, it computes the arctan coefficients [12, 8, -5].

```
$ gp -q atan_solve_check.gp
? atan_solver([18,57,239]);
8933, 1, +12a(1/18)+8a(1/57)-5a(1/239)., [5,13].
? quit
```

## 3.2. Searching by common primes ([AtanList](search/README_en.md))
Based on the factorization tables, this program generates combinations of terms arctan(1/x) that share common primes. It is written in C++.

Because it has been extended and modified over many years, it has many options and lacks consistency. search2, described below, has only the minimum set of options. Unless you need to search with detailed conditions, we recommend using search2.

The single-threaded version outputs the Machin-like formulas it finds.

```
$ ./AtanList -z 3 -m 30 -i nC3_64k-64bit-sort.dat
```
The results are written to out001.dat, and the log to out000.txt.
```
$ head out001.dat
# AtanList results (log file: out000.txt)
2, 27089, 27089, 2, 1, +1*a(1/2)+1*a(1/3)., [5].
2, 22526, 22526, 2, 1, +2*a(1/2)-1*a(1/7)., [5].
2, 16396, 16396, 3, 1, +2*a(1/3)+1*a(1/7)., [5].
2, 9256, 9256, 5, 1, +4*a(1/5)-1*a(1/239)., [13].
(snip)
```

If out000.txt already exists the program exits with an error, so delete the output files before running it again.

```
$ rm -i out000.txt out???.dat
```

With the option -g, it outputs PARI/GP function calls instead.

```
$ ./AtanList -g -z 3 -m 30 -i nC3_64k-64bit-sort.dat
```
"3.1. Computing coefficients" above used the function atan_solver(); here the program outputs calls to atan_solver2(), which is slightly more efficient.

```
$ head out001.dat
\\ AtanList results (log file: out000.txt)
atan_solver2([2,3], [5], [1,-1]);
atan_solver2([2,7], [5], [1,2]);
atan_solver2([3,7], [5], [-1,2]);
atan_solver2([5,239], [13], [-1,-4]);
(snip)
```

Processing this data with PARI/GP outputs the Machin-like formulas.

```
$ head out001.dat | gp -q ./atan_solve_legacy.gp
2, 27089, 27089, 2, 1, +1*a(1/2)+1*a(1/3)., [5].
2, 22526, 22526, 2, 1, +2*a(1/2)-1*a(1/7)., [5].
2, 16396, 16396, 3, 1, +2*a(1/3)+1*a(1/7)., [5].
2, 9256, 9256, 5, 1, +4*a(1/5)-1*a(1/239)., [13].
(snip)
```

To allow comparison with past data, the PARI/GP program used here is atan_solve_legacy.gp rather than atan_solve_check.gp. Its output format is slightly different.

## 3.3. Searching by common primes ([search2](search2/README_en.md))
A new program with the same functions as AtanList above, written with Claude Code. It is written in C++.

It does not use PARI/GP or GMP, and implements only the minimum set of options. The output format is the same as that of AtanList.

Only a multithreaded version is provided. The output file names are fixed: out000.txt is the log and outNNN.dat are the results.

# 4. Available factorization tables <a name="section4"></a>

## 4.1. Small factorization tables
Small factorization tables are bundled as samples.

Note: The naming convention of the factorization table files differs depending on when each file was created. The differences in naming have no special meaning.

- nC3_64k-64bit-sort.dat<BR>
  A factorization table for u = 1, that is, for arctan(1/x). The range of x is 1 < x < 2^64. Excluding the prime 2, there are at most 3 distinct prime factors, and the prime factors of x^2 + 1 are at most 65536.

- nC3-e2-p32-m65536.dat<BR>
  A factorization table for u = 2, that is, for arctan(2/x). The range of x is 1 < x/2 < 10^32, that is, 2 < x < 2*10^32. Excluding the prime 2, there are at most 3 distinct prime factors, and the prime factors of x^2 + 2^2 are at most 65536.

## 4.2. Large factorization tables
Large factorization tables are available on [the author's website](https://www.pluto.ai.kyutech.ac.jp/~matumoto/syumi.html#pi) (in Japanese).

- 3k-all-64k-all.dat<BR>
  The data used for the performance measurements in the READMEs of AtanList and search2. Download it from [here](http://ftp.ai.kyutech.ac.jp/Numbers/atan/github-sample/). It is 3.7 GB after decompression.

You can also generate this file as follows. First, download all of the following files.

```
http://ftp.ai.kyutech.ac.jp/Numbers/atan/e18-3k/
  3k-2-e14.dat.gz, 3k-e14-e15.dat.gz, 3k-e15-e16.dat.gz
  3k-e16-e17.dat.gz, 3k-e17-e18.dat.gz, 3k-e18-11e17.dat.gz

http://ftp.ai.kyutech.ac.jp/Numbers/atan/relation-3k/
  3k-11e17over-rel.dat.gz

http://ftp.ai.kyutech.ac.jp/Numbers/atan/e14-64k/
  64k-e14-un5.dat.gz
```

Then generate it with the following command.

```
$ gzip -dc 3k-* 64k-* | sort -n | uniq > 3k-all-64k-all.dat
```

# 5. Official Distribution
This is the official repository for this project. Please download the latest version from the official URLs below.

https://github.com/githubmatumoto/arctan-relations

# 6. License

Copyright (C) 2026 MATSUMOTO Ryuji <matsumoto.ryuji959(AT)mail.kyutech.jp>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version (SPDX-License-Identifier: GPL-2.0-or-later).

This program is distributed in the hope that it will be useful,
but **WITHOUT ANY WARRANTY**; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details. The full text of the license is in [COPYING](COPYING).
