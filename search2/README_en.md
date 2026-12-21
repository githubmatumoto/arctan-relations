# search2: a program that searches arctan relations for pi (Machin-like formulas) from tables of prime factorizations

by MATSUMOTO Ryuji

First version: December 18, 2026 (JST)<BR>
Last updated: December 21, 2026 (JST)

<!-- [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した (README.md の英訳)。 -->

This is the English version of README.md. If the two differ, README.md (Japanese) takes precedence.

# 1. Introduction

This program searches arctan relations for pi (Machin-like formulas)

> k * pi/4 = c1 * arctan(u1/x1) + c2 * arctan(u2/x2) + ... + cN * arctan(uN/xN)

from tables of prime factorizations. It uses the method that takes common primes as landmarks (Størmer's method).

For the details of the algorithm, see the references in the [README_en.md in the parent directory](../README_en.md#stormer).

This program is a rewrite from scratch of the older program AtanList. For the differences, see "6. Differences from the older program AtanList".

# 2. How to compile

The development environment is Ubuntu 26.04 LTS.

## 2.1. Prerequisites

The following packages are needed to compile. PARI/GP and GMP are not needed.

> $ sudo apt install make g++

If you want to make a table of primes of the form 4n+1 (CSV) yourself, also install PARI/GP (see "3.5. Prime table").

> $ sudo apt install pari-gp

## 2.2. Compiling

Download the source code and run make. The executables search2 and search2_re are built. search2_re is the version that can restart an interrupted search (compiled with -DENABLE_RESTART; see "3.8. Interrupting and restarting").

> $ make

A quick self-test is run with:

> $ make test

# 3. Usage

## 3.1. Arguments

> $ ./search2 [options] T max_prime depth

| Argument | Meaning |
|---|---|
| T | number of worker threads (1-999) |
| max_prime | largest prime of the form 4n+1 to use. At most 65521 unless -p is given |
| depth | number of primes of the form 4n+1 to combine (1-32) |

depth is the number of distinct primes of the form 4n+1 (the "common primes") that appear in an arctan relation. The program outputs the relations whose common primes are exactly depth distinct primes. To find all relations with at most depth common primes, run the program with depth = 1, 2, ... in separate directories.

## 3.2. Options

| Option | Meaning | Default |
|---|---|---|
| -i file, `--input-file` file | read the factor table from file. - means standard input | standard input |
| -p file, `--prime-table` file | read the table of primes of the form 4n+1 (CSV) from file (see "3.5. Prime table") | primes up to 65521 are generated internally |
| -l num, `--cost-limit` num | upper limit of the cost of a relation. Relations whose cost is num or more are not output. Terms whose cost is num or more are discarded when reading the input. A num below 100 is taken as 100 (same as -l of the older program) | no limit |
| -z, `--zero` | also output relations with k = 0 (see "3.6.1. Format of a relation") | relations with k = 0 are not output (only their number is written to the progress log) |
| -h, `--help` | show the usage | |
| -v, `--version` | show the version | |

The cost is an estimate of the number of Taylor series terms needed to compute 10,000 digits. The cost of a term arctan(u/x) is 5000*log(10)/log(x/u), and the cost of a relation is the sum over its terms. This is the 2nd value (cost) of the output. It does not depend on the size of the coefficients, and it is not weighted like the 3rd value (wcost). It is compared with the limit before rounding. For example, the cost of Machin's formula is 9256. As with the older program, about 10000 is recommended if you use -l.

```:text
$ cat nC3_64k-64bit-sort.dat nC3-e2-p32-m65536.dat | ./search2 16 65521 4 -l 10000
$ cat out0*.dat | sort -t, -k2 -n | head -2
5, 6707, 7117, 107, 1, +83*a(1/107)+17*a(1/1710)-22*a(1/88272)+22*a(1/593461)-12*a(2/2513489)., [5, 113, 229, 29717].
5, 8172, 8581, 239, 1, +83*a(1/239)+144*a(1/437)+44*a(1/580)+56*a(1/1710)-12*a(2/2513489)., [5, 13, 113, 229].
```

Terms with x/u < 2 (for example 3/2:13.) are always discarded when reading the input (same as the default -f 2 of the older program), because the series of arctan(u/x) converges slowly and is not suited to computing pi.

The help text (-h) and the messages about wrong arguments are in Japanese if the environment variable LC_ALL, LC_MESSAGES or LANG (checked in this order; the first one that is set is used) starts with ja, and in English otherwise.

## 3.3. Example 1: formulas in which every X of arctan(X) is the reciprocal of an integer (numerator 1)

This example uses the bundled factor table nC3_64k-64bit-sort.dat. For the details of the factor tables, see the [README_en.md in the parent directory](../README_en.md#exist_factor_table).

```:text
$ ./search2 4 30 1 -i nC3_64k-64bit-sort.dat
$ cat out0*.dat
2, 27089, 27089, 2, 1, +1*a(1/2)+1*a(1/3)., [5].
2, 22526, 22526, 2, 1, +2*a(1/2)-1*a(1/7)., [5].
2, 16396, 16396, 3, 1, +2*a(1/3)+1*a(1/7)., [5].
2, 9256, 9256, 5, 1, +4*a(1/5)-1*a(1/239)., [13].
```

The last line is Machin's formula pi/4 = 4 arctan(1/5) - arctan(1/239). With two common primes, formulas with three or more terms are found.

```:text
$ ./search2 4 30 2 -i nC3_64k-64bit-sort.dat
$ cat out0*.dat
(snip)
3, 26611, 26611, 2, 2, +3*a(1/2)+1*a(1/5)-1*a(1/57)., [5, 13].
(snip)
```

The meaning of each output line is explained in "3.6. Output files".

## 3.4. Example 2: formulas in which some X of arctan(X) is not the reciprocal of an integer (numerators other than 1)

To search relations that contain terms with numerator 2, arctan(2/x), add nC3-e2-p32-m65536.dat.

```:text
$ cat nC3_64k-64bit-sort.dat nC3-e2-p32-m65536.dat | ./search2 4 30 1
$ cat out0*.dat
(snip)
2, 23363, 26740, 2, 2, +3*a(1/2)+1*a(2/11)., [5].
(snip)
2, 15665, 21947, 3, 1, +2*a(2/5)+1*a(1/41)., [29].
```

## 3.5. Prime table

Without -p, the table of primes of the form 4n+1 up to max_prime is generated internally. In this case max_prime is at most 65521.

To use primes larger than 65521, give a table of primes of the form 4n+1 (CSV) with -p. Each line is "prime,a,b", where prime = a^2+b^2 and a > b > 0. The primes are in ascending order, and the largest allowed prime is 2^32-1.

```:text
5,2,1
13,3,2
17,4,1
29,5,2
```

This table can be made with the bundled two_squares_tb.gp and PARI/GP. For example, the table of primes up to 10000000 is made with:

> $ make two_squares_tb-10m.csv

> $ ./search2 16 10000000 3 -p two_squares_tb-10m.csv -i factor_table

- Only the primes up to max_prime in the table are used (lines with larger primes are not read).
- The program works even if some primes are missing from the table. Terms that have a prime factor missing from the table are not used (their number is recorded as prime_not_in_table in the progress log).
- When reading the table, the program checks that the primes are ascending, of the form 4n+1, prime, and equal to a^2+b^2. On an error it exits with an error message.

## 3.6. Output files

The output files are created in the current directory.

| File | Contents |
|---|---|
| out000.txt | progress log of the main thread. Every line starts with "#", and the log is always in English |
| out001.dat | relations found by worker thread 1 |
| out002.dat | relations found by worker thread 2 (followed by out003.dat, ... up to the number of worker threads) |

- If out000.txt already exists, the program exits with an error (so that the previous results are not overwritten). out001.dat etc. are overwritten. search2_re, however, appends to them (see "3.8. Interrupting and restarting").
- On a normal exit, "# exit status : normal end" is written at the end of out000.txt. On an error exit, "# exit status : error" is written, and when interrupted by kill, "# exit status : interrupted the program". The last line tells whether the search ran to the end.
- The set of relations does not depend on the number of threads, but which file and which line a relation appears in changes from run to run. To view them together, use for example cat out0*.dat | sort.

### 3.6.1. Format of a relation (out001.dat etc.)

Take the following line as an example.

> 3, 26611, 26611, 2, 2, +3*a(1/2)+1*a(1/5)-1*a(1/57)., [5, 13].

- arctan(X) is abbreviated to a(X).
- 1st, "3": the number N of arctan terms in the relation.
- 2nd, "26611": when arctan(X) is computed by its Taylor series, the number of series terms needed for 10,000 digits of precision is 5000/log10(1/X). This value summed over all arctan(X) and rounded. The smaller the value, the faster pi can be computed.
- 3rd, "26611": the same as the 2nd value, except that the terms with a numerator other than 1 (u > 1) are multiplied by 1.5. This is because the Taylor series costs more when the numerator is not 1.
- 4th, "2": the smallest value of x/u (the reciprocal of X) over the terms, rounded.
- 5th, "2": the multiple k of pi/4 on the left side. In this example the identity is "pi/4 * 2 = 3*a(1/2)+a(1/5)-a(1/57)". In most cases k is 1, but occasionally it is 2 or more. k is at least 1. Relations with k = 0 cannot be used to compute pi, so normally they are not output and only their number is recorded as zero_relations in the progress log. With -z, relations with k = 0 are also output. Their signs are chosen so that the coefficient of the first term (the term with the smallest x/u) is positive (same as -z 2 of the older program). Example: `3, 7318, 7318, 70, 0, +1*a(1/70)-1*a(1/99)-1*a(1/239)., [13, 29].`
- 6th, "+3*a(1/2)+1*a(1/5)-1*a(1/57).": the right side of the arctan relation. The terms are in ascending order of x/u.
- 7th, "[5, 13]": the common primes (ascending). For details, see reference [1].

This format is the same as the output of the older program AtanList with -z 3 (except for the order of the terms).

### 3.6.2. Progress log (out000.txt)

An example of the progress log:

```:text
# search2 version 1.2.0
# command line: ./search2 16 65521 4 -i in.dat
# start time: 2026-12-19 11:49:34 JST
# threads=16, max_prime=65521, depth=4
# cost limit=none
# zero relations (k=0): counted only
# terms with x/u < 2 are discarded
# input: in.dat
# prime table: built-in, 3257 primes of the form 4n+1, largest=65521
# input: lines=90818, blank_or_comment=0
# input: skipped: x/u<2=1, cost>=limit=0, prime_factor_above_max_prime=0, prime_not_in_table=0, more_than_depth_primes=0, gcd(x,u)>1=0
# input: terms=90817 (duplicates removed=0), elapsed=0.1 s
# search: job prefix length=2-3, start time: 2026-12-19 11:49:34 JST
# all jobs created: jobs=1993819, elapsed=3 s
# thread 001: jobs=130393, combinations=699, formulas=90079, zero_relations=12808, warnings=0
# thread 002: jobs=133917, combinations=4323, formulas=30257, zero_relations=7322, warnings=0
(snip)
# thread 016: jobs=130037, combinations=4377, formulas=29967, zero_relations=6660, warnings=0
# total: jobs=1993819, states=40988103, combinations=66835, relations=643013, formulas=529382, zero_relations=113631, warnings=0
# end time: 2026-12-19 11:49:37 JST, elapsed=2.8 s
# exit status : normal end
```

If the search takes 60 seconds or more, a progress line like the following is written every 60 seconds.

```:text
# progress: elapsed=60 s, phase=generating, last_job=5,53,73,337, jobs_created=14858, jobs_done=14838, combinations=141523, formulas=19080577
```

- cost limit at the beginning is the value of -l (none means no limit), and zero relations shows whether -z is given (output: output, counted only: only counted).
- input: lines is the number of lines read. skipped is the number of terms that were not used, counted by reason:
  - x/u<2: x/u is less than 2 (always discarded)
  - cost>=limit: the cost of the term is the value of -l or more
  - prime_factor_above_max_prime: has a prime factor larger than max_prime
  - prime_not_in_table: has a prime factor that is not in the prime table
  - more_than_depth_primes: has more than depth distinct prime factors of the form 4n+1 (such a term cannot be in a combination of depth primes)
  - gcd(x,u)>1: x and u are not coprime
- terms is the number of terms used in the search. If the same x/u appears more than once, it is counted once (duplicates removed).
- last_job in a progress line is the JOB (the leading part of a combination of primes) that the main thread made last. Since the combinations are made in lexicographic order, it shows roughly how far the search has gone. jobs_done is the number of JOBs finished by the worker threads, combinations is the number of combinations in which every common prime appears in two or more terms, and formulas is the number of relations output.
- At the end, the totals of each worker thread (thread 001: ...) and the grand total (total: ...) are written. relations is the number of relations found (including k = 0; with -l, only those whose cost is below the limit), formulas is the number of relations with k >= 1, and zero_relations is the number of relations with k = 0 (with -z, the number output). warnings is the number of numerical warnings (integer overflow etc.), normally 0. If it is not 0, the reasons are written in lines starting with WARNING:.

## 3.7. Guide to large searches

The measurements were made on a CPU with 16 threads. The input is nC3_64k-64bit-sort.dat and nC3-e2-p32-m65536.dat together.

| max_prime depth | number of relations | time (T=16) | time (T=1) |
|---|---|---|---|
| 65521 3 | 10237 | 0.07 s | 0.12 s |
| 65521 4 | 529382 | 2.6 s | 22.8 s |
| 300 5 | 8519357 | 3.3 s | 22.3 s |
| 2000 5 | 18130288 | 5.6 s | 57.0 s |
| 60 6 | 5070192 | 9.2 s | 14.8 s |

With the large factor table 3k-all-64k-all.dat (3.7 GB, 58.1 million lines), the arguments "16 3000 5" took 20 seconds (17 seconds of which were for reading), and 8317033 relations were found.

- Combinations that contain many small primes give many relations, and the output files become large. When you increase depth, first try a small max_prime.
- A single combination (for example 5, 13, 17, 29, 37, 41) can give hundreds of thousands of relations, and that combination is processed by one worker thread. Therefore, when max_prime is small and depth is large, adding threads does not help much ("60 6" in the table above).
- Memory is used mainly for the table of terms (about 60 bytes per term; about twice that temporarily while reading, for sorting). Terms with a prime factor larger than max_prime etc. are discarded while reading, so much less memory than the size of the file is needed.

## 3.8. Interrupting and restarting

### 3.8.1. Signals (both search2 and search2_re)

| Action | Behavior |
|---|---|
| kill -USR2 PID | Writes the last combination of primes up to which all the computation is completed (from the beginning, without gaps) to out000.txt and stderr. The computation continues. |
| kill PID (SIGTERM) | Finishes the combinations already started, then exits. The restart point is written to out000.txt and stderr, and "# exit status : interrupted the program" is written at the end of out000.txt. The exit code is 3. Ctrl-C (SIGINT) does the same. |

A "combination" here is the unit of work (JOB) that the main thread passes to the worker threads: the first depth-2 or depth-1 primes of a combination of depth primes (1 prime if depth is 1 or 2). JOBs are made in lexicographic order.

On kill PID, the program stops as follows:

1. The main thread stops making new JOBs and discards the JOBs not yet passed to worker threads.
2. Let M be the last (in lexicographic order) JOB already started at that moment. The worker threads finish every JOB up to M, and do not process any JOB after M.
3. The JOB following M is written as the restart point. All results of the JOBs up to M are in the output files and nothing of the JOBs after M has been output, so continuing from the restart point gives neither duplicated nor missing relations.

Because the JOBs already started are finished, stopping can take some time. Usually it is within a few seconds, but for heavy combinations of only small primes (such as "60 6" in "3.7. Guide to large searches") the program waits until that combination is finished. If all JOBs are completed anyway, "a stop was requested, but all jobs had been completed" is written and the program ends normally. When killed while reading the factor table, the program exits immediately (the restart point is the beginning of the search, or the value of -r).

If the program is stopped by kill -9 (SIGKILL), a power failure, etc., the contents of the output buffers are lost and out000.txt has no record of the interruption, so it cannot be restarted. Start again from the beginning.

An example of the progress log (search2_re 4 300 5, sent kill -USR2 and then kill):

```:text
# search: job prefix length=3-4, start time: 2026-12-19 12:12:42 JST
# SIGUSR2: completed up to: none (jobs completed in order=0), time: 2026-12-19 12:12:43 JST
# SIGTERM received: stopping (jobs already started are finished first), time: 2026-12-19 12:12:44 JST
# job creation stopped: jobs=46, elapsed=3 s
# thread 001: jobs=1, combinations=25, formulas=1076674, zero_relations=121382, warnings=0
(snip)
# total: jobs=29, states=479, combinations=399, relations=4979098, formulas=4452338, zero_relations=526760, warnings=0
# restart point: 5,13,29,73
# end time: 2026-12-19 12:12:44 JST, elapsed=2.9 s
# exit status : interrupted the program
```

"completed up to: none" of SIGUSR2 means that the first JOB (a heavy combination of only small primes) is not finished yet. jobs completed in order is the number of JOBs completed from the beginning without gaps.

### 3.8.2. Restarting (search2_re only)

When the restart point is given to search2_re with -r, the search continues from that combination. Run it in the same directory as the interrupted run, with the same max_prime, depth, -l, -z, factor table and prime table (the number of threads T may be changed).

```:text
$ ./search2_re 4 300 5 -i in.dat
(interrupted by kill PID; stderr shows "interrupted. restart point: 5,13,29,73")
$ ./search2_re 4 300 5 -i in.dat -r 5,13,29,73
```

| Option | Meaning |
|---|---|
| -r prime1,prime2,..., `--restart` prime1,prime2,... | restart point. Combinations before it in lexicographic order are not searched. The primes are ascending, at most depth of them |

- search2_re does not stop with an error even if out000.txt, out001.dat etc. already exist; it appends to them.
- If out000.txt exists, the following are checked, and it is an error if they do not hold:
  - The last line is "# exit status : interrupted the program" (a record of a normal end or of an error is not appended to).
  - max_prime, depth, -l and -z are the same as in the previous run (the last record in out000.txt).
  - -r is given (if not, the previous restart point is shown in the error message).
- If the value of -r differs from the previous restart point, a warning is written and the program continues. Starting before the previous point duplicates relations, and starting after it misses relations.
- If a run of search2_re ends with an error before the search starts (for example, a prime of -r is not in the prime table), nothing has changed, so the previous restart point and "# exit status : interrupted the program" are written again. You can therefore correct the arguments and restart.
- If out000.txt does not exist, it is created without checks. search2_re without -r searches from the beginning, like search2.
- However many times the search is interrupted, if it is resumed each time from the restart point shown, the overall result is the same as that of an uninterrupted run (compare with cat out0*.dat | sort).

# 4. Algorithm

The program follows the method of reference [1] (and "3.5. How to search tan<sup>-1</sup> relations" in reference [4]).

(1) Terms and vectors

Each line x/u (x if u = 1) of the factor table is called a "term". It is factored over the Gaussian integers as

> x + u i = (unit) × (1+i)^τ × Π (π_s)^α(s)

where π_s is the Gaussian prime factor a_s + b_s i of the prime p_s = a_s^2 + b_s^2 of the form 4n+1, and the exponent α(s) is made negative if the conjugate a_s - b_s i divides instead. Which one divides is decided with r such that i ≡ r (mod a_s + b_s i), computed from the prime table, by checking whether x + u r ≡ 0 (mod p_s). In this way each term corresponds to a "signed exponent vector". Σ c_n arctan(u_n/x_n) is an integer multiple of pi/4 if and only if the linear combination of the vectors with the coefficients c_n is 0.

(2) Combinations of primes

The program combines depth primes of the form 4n+1 (in lexicographic order) and collects the terms whose prime factors are a subset of those primes. In a relation, every common prime must appear in two or more terms (if a prime appears in only one term, the coefficient of that term must be 0). This condition is used to prune hopeless combinations while they are being built.

The terms are sorted in lexicographic order of their sequences of prime indices, so that each node of the trie of prime sequences is a contiguous range of terms. The nodes for the subsets of a combination are followed by binary search, and the numbers of terms needed for pruning are obtained from them.

(3) Searching relations (circuits)

Among the vectors of the collected terms, the program finds all "minimal linearly dependent sets" (circuits) whose terms together contain all primes of the combination. Sets of terms are built in ascending order of index: while a set is linearly independent, terms are added; when it becomes linearly dependent, it is checked as a candidate. Linear independence is tested modulo 2^61-1, and the coefficients of a candidate are computed exactly with integers (and finally verified with the original vectors). Each circuit is found exactly once, in the combination that is the union of the primes of its terms, so no relation is output twice.

(4) Computing k

From the coefficients, Σ c_n arctan(u_n/x_n) is computed in long double, divided by pi/4 and rounded to get k. By the theory of (1), the right side is an integer multiple of pi/4. If the sum is negative, the signs of the coefficients are reversed.

(5) Multithreading

The main thread makes the leading parts of the combinations (depth-2 primes; depth-1 primes for the heavy parts that start with small primes) as JOBs and hands them to the worker threads. Each worker thread chooses the remaining primes of its JOB and writes the relations it finds to its own file.

# 5. Factor tables
For the details of the bundled factor tables nC3-e2-p32-m65536.dat and nC3_64k-64bit-sort.dat, their mathematical meaning, and the data format, see the [README_en.md in the parent directory](../README_en.md).

## 5.1. Specifications specific to this program

- The range of x and u is 2^128 > x > u >= 1.
- Prime factors of 2^128 or more may be written (such a term is larger than max_prime and is not used).
- Empty lines and lines starting with "#" are skipped. A CR at the end of a line (Windows line ending) is ignored.
- When reading, the program checks the format, x > u >= 1, that each prime factor divides x^2 + u^2, and that the product of the prime factors equals x^2 + u^2 (compared modulo 2^128 and modulo 2^61-1). On an error it shows the line number and exits with an error.
- Lines in which x and u are not coprime are skipped.

# 6. Differences from the older program AtanList

- Rewritten in C++ only, without PARI/GP and GMP. The coefficients are computed exactly by integer elimination.
- The result (the set of relations) is the same as that of the older program with "-z 3 -c depth -d depth -m max_prime". This was confirmed with the bundled data for depth 1 to 6. It was also confirmed that -z gives the same result as "-z 2" of the older program, and -l num the same as "-l num" of the older program (with -L equal to -l). The terms of a relation, however, are in ascending order of x/u (the older program uses the input order).
- Terms with x/u < 2 are always discarded (equivalent to the default -f 2 of the older program; search2 cannot change this value).
- The older options -c and -d (range of the number of primes) are replaced by depth (exactly depth primes).
- The older options such as -L, -e, -f, -s, -t, -w and -g are not provided.
- Restarting (`--restart` of the older program) is done with -r of search2_re. The restart point is the combination of primes shown when the search was interrupted by kill.
- -z only selects whether relations with k = 0 are output (there is no output corresponding to -z 0 or -z 1 of the older program).
- The output is split into the progress log out000.txt and per-thread results out001.dat, ....

# 7. License

Copyright (C) 2026 MATSUMOTO Ryuji <matsumoto.ryuji959(AT)mail.kyutech.jp>

This program is free software; you can redistribute it and/or modify it under the terms of the
GNU General Public License as published by the Free Software Foundation; either version 2 of the
License, or (at your option) any later version (SPDX-License-Identifier: GPL-2.0-or-later).

This program is distributed in the hope that it will be useful, but **WITHOUT ANY WARRANTY**;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details. The full text of the license is in [COPYING](COPYING).
