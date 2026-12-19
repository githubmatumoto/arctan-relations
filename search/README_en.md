# AtanList: a program to search for arctan relations for pi (Machin-like formulas) using factorization tables

by MATSUMOTO Ryuji

First release: December 1, 2026 (JST)<BR>
Last updated: December 19, 2026 (JST)

# 1. Introduction

This program searches for arctan relations for pi (Machin-like formulas) based on factorization tables. It uses common prime factors as markers for the search. For details of the algorithm, please refer to the references in the [README_en.md in the parent directory](../README_en.md#section1-2).

# 2. How to compile

The development environment is Ubuntu 26.04 LTS. For macOS, see "2.3. macOS".

## 2.1. Prerequisites

The following packages are required to compile (on Ubuntu).

> $ sudo apt install make gcc g++ pari-gp pari-gp2c libgmp-dev libpari-dev

This README is written in Markdown. To view it in a browser, install the following package.

> $ sudo snap install mdview

After installing it, run

> $ mdview README_en.md

## 2.2. Compiling

Download the source code from

https://github.com/githubmatumoto/arctan-relations/search

and run the make command.

> $ make

The following files will be generated.

> AtanList  AtanList_re  AtanList_mt  AtanList_mt_re

## 2.3. macOS

The supported machines are Apple Silicon (arm64) Macs with macOS 27 or later. Intel Macs are not supported.

(1) Install the Xcode Command Line Tools. They include make and clang (which can also be started as gcc/g++).

> $ xcode-select `--install`

The program uses std::format from C++20. Use the clang of the Xcode Command Line Tools for macOS 27.

(2) Install Homebrew (https://brew.sh/), then install the following packages.

> $ brew install gmp pari

The packages are used as follows.

- gmp: multiple-precision integer library (libgmp, libgmpxx)
- pari: PARI/GP library (libpari) and the gp command

(3) Run the make command.

> $ make

On macOS (when uname -s is Darwin), the Makefile finds the Homebrew location with `brew --prefix` (usually /opt/homebrew on Apple Silicon) and adds its include and lib directories automatically.

To view README_en.md in a browser, use an editor or a browser extension that can display Markdown.

# 3. Usage

## 3.1. Bundled factorization tables

The program takes a factorization table as input data. Small factorization tables are bundled with the source code as samples. For the contents of the bundled tables and how to obtain large factorization tables, see "4. Available factorization tables" in the [README_en.md in the parent directory](../README_en.md#section4); for the data format, see "2. Programs for building factorization tables" in the [README_en.md in the parent directory](../README_en.md#section2). For the mathematical meaning of the factorization tables, see reference [1] in the [README_en.md in the parent directory](../README_en.md#section1-2).

## 3.2. Example 1: formulas in which every X in arctan(X) is the reciprocal of an integer (numerator 1)

Run the program as follows, and arctan relations for pi will be displayed. `--stdout` is an option that shows the results on the screen (stdout) instead of writing them to the file out001.dat.

```:text
$ cat nC3_64k-64bit-sort.dat | ./AtanList -z 3 -m 30 --stdout
(snip)
2, 27089, 27089, 2, 1, +1*a(1/2)+1*a(1/3)., [5].
2, 22526, 22526, 2, 1, +2*a(1/2)-1*a(1/7)., [5].
2, 16396, 16396, 3, 1, +2*a(1/3)+1*a(1/7)., [5].
2, 9256, 9256, 5, 1, +4*a(1/5)-1*a(1/239)., [13].
3, 29300, 29300, 2, 1, +1*a(1/2)+1*a(1/5)+1*a(1/8)., [5, 13].
3, 27746, 27746, 2, 1, +2*a(1/2)-1*a(1/5)+1*a(1/18)., [5, 13].
3, 26611, 26611, 2, 2, +3*a(1/2)+1*a(1/5)-1*a(1/57)., [5, 13].
(snip)
```
The following line is used as an example.

> 3, 26611, 26611, 2, 2, +3*a(1/2)+1*a(1/5)-1*a(1/57)., [5, 13].

- arctan(X) is abbreviated as a(X).
- 1st field "3": the number of arctan terms in the relation.
- 2nd field "26611": when arctan(X) is computed with its Taylor series, the number of terms needed for 10,000-digit precision is 5000/log10(1/X). This value is the sum over all arctan(X) terms, rounded to the nearest integer. The smaller the value, the faster pi can be computed.
- 3rd field "26611": explained in Example 2.
- 4th field "2": the smallest value of 1/X among the terms.
- 5th field "2": the multiple of pi/4 on the left-hand side. In this example the equation is "pi/4 * 2 = +3*a(1/2)+1*a(1/5)-1*a(1/57)". In most cases this value is 1, but occasionally it is 2 or more.
- 6th field "+3*a(1/2)+1*a(1/5)-1*a(1/57).": the right-hand side of the arctan relation.
- 7th field "[5, 13]": the common prime factors. For details, see reference [1] in the [README_en.md in the parent directory](../README_en.md#section1-2).

The program makes the log file out000.txt in the current directory. If out000.txt exists, the next run is an error, so delete it before the next run (see "3.6. Output files").

> $ rm out000.txt

## 3.3. Example 2: formulas in which some X in arctan(X) is not the reciprocal of an integer (numerator not limited to 1)

In the output of Example 1, every X was the reciprocal of an integer; in other words, every numerator was 1. To search for arctan relations that include terms with numerator 2, add nC3-e2-p32-m65536.dat.

```:text
$ cat nC3_64k-64bit-sort.dat nC3-e2-p32-m65536.dat | ./AtanList -z 3 -m 30 --stdout
(snip)
2, 27089, 27089, 2, 1, +1*a(1/2)+1*a(1/3)., [5].
2, 22526, 22526, 2, 1, +2*a(1/2)-1*a(1/7)., [5].
2, 23363, 26740, 2, 2, +3*a(1/2)+1*a(2/11)., [5].
2, 16396, 16396, 3, 1, +2*a(1/3)+1*a(1/7)., [5].
2, 17233, 20610, 3, 1, +3*a(1/3)-1*a(2/11)., [5].
(snip)
```
Using the following line as an example, here is the explanation of the 3rd field, which was deferred in Example 1.

> 2, 23363, 26740, 2, 2, +3*a(1/2)+1*a(2/11)., [5].

- 3rd field "26740": when the numerator is not 1, computing the Taylor series costs more. This value is the sum over all arctan terms with each term whose numerator is not 1 multiplied by 1.5, rounded to the nearest integer.

## 3.4. Example 3: widening the search range

Examples 1 and 2 used the argument "-m 30", which limits the largest prime factor to 30 or less. Running with -m set to 65536 widens the search range.

"-z 3" is an option that displays only formulas usable for computing pi. If "-z 3" is removed, formulas that cannot be used for the computation are also displayed. Formulas that cannot be used for the computation are those with K = 0 in "K * pi/4 = ..." and those containing 0*arctan(x). For details of each option, run the program with "-h".

```:text
$ cat nC3_64k-64bit-sort.dat nC3-e2-p32-m65536.dat | ./AtanList -z 3 -m 65536
```

Without `--stdout`, the results are written to out001.dat.

## 3.5. Main options

Run with "-h" for the details of each option.

| Option | Meaning | Default |
|---|---|---|
| -i file, `--input-file` file | Read the factorization table from the file. - is stdin | stdin |
| -p file, `--prime-table` file | Prime table file (see "3.9. Details of the executables") | built-in table (largest prime 65521) |
| `--exclude235` | Skip the lines beginning with 2:, 3:, 5: (arctan(1/2), arctan(1/3), arctan(1/5)). Cannot be used with -z3 | |
| -c num | Minimum number of primes in a combination (max 15) | 1 |
| -d num | Maximum number of primes in a combination (max 15) | 4 |
| -m num | Largest prime | 30 |
| -n num | Smallest prime | 5 |
| -l num | Upper limit of the formula's cost (total number of terms needed to compute 10000 digits) | unlimited (about 10000 is recommended) |
| -L num | Upper limit of the cost of one term. Terms above it are dropped when read | same as -l |
| -e num | Drop terms whose numerator u of arctan(u/x) is larger than num when read. 0 means no check | no check |
| -f num | Keep terms with u of 2 or more only if x/u >= num | 2 |
| -s num | How to compute the arctan coefficients. 0: Størmer's original (reciprocals of integers only), 1: factorize x+iu with PARI, 2: use a precomputed table | 2 (1 for AtanList_mt) |
| -w num | Weight of the cost of terms whose numerator is not 1 (the third value in Example 2) | 1.5 |
| -z num | Solutions to show. 0: all, including invalid ones, 1: exclude Z (trivial zero solutions) and V (solutions with several basis vectors), 2: valid solutions only, 3: valid solutions with K of K*pi/4 being 1 or more only | 1 |
| -t num | Search method (see "3.7. Search methods (-t)") | 0 |
| -T num | Size of the internal table used by -t13 | 100000 |
| -g | Write PARI/GP code instead of calling PARI/GP. Run it with gp together with atan_solve_legacy.gp | |
| -h | Show the usage | |
| -v, `--version` | Show "program-name version" | |
| `--stdout` | Write the results to stdout instead of out001.dat (result lines only). AtanList and AtanList_re only | |

AtanList_re and AtanList_mt_re have -r (`--restart`), and AtanList_mt and AtanList_mt_re have `--threads` (see "3.9. Details of the executables"). There is no -o (output file) option. For the output files, see "3.6. Output files".

## 3.6. Output files

The output is written to the following files in the current directory.

| File | Contents |
|---|---|
| out000.txt | Log. The header (option values etc.), progress lines and the #EOF line, with the exit status on the last line. Comment lines always start with # |
| out001.dat | Results (arctan relation lines). With `--threads` 2 or more of AtanList_mt and AtanList_mt_re, the results of child thread n are written to outNNN.dat (NNN: 3-digit n; out001.dat, out002.dat, ...) |

- With AtanList and AtanList_re, `--stdout` writes the results to stdout instead of out001.dat (result lines only, no comment lines). It cannot be used with AtanList_mt and AtanList_mt_re.
- With -g, comment lines in the result files start with \\ (gp comment) instead of #. out000.txt keeps #.
- It is an error if out000.txt already exists (except when restarting with -r of the restart version). Delete the old files before running if you do not need them. out001.dat etc. are overwritten.
- The output file names are fixed, so two searches cannot run in the same directory at the same time. Use another directory.
- If you run with fewer child threads than the previous run, the old outNNN.dat files with larger numbers than this run are not deleted and stay as they are. Be careful when you handle out0*.dat together.

The last line of out000.txt and the exit code are as follows.

| Last line of out000.txt | Meaning | Exit code |
|---|---|---|
| # exit status : normal end | The program ended normally | 0 |
| # exit status : interrupted the program | The search was interrupted by kill PID or Ctrl-C. It can be restarted with -r of the restart version | 3 |
| (no exit status line) | The program ended with an error, or was interrupted by kill PID / Ctrl-C before the search started (e.g. while reading the factorization table) | 1 for an error, 3 for an interruption |

If there is no exit status line, the search cannot be restarted. Delete out000.txt and run again. Error messages are written to stderr.

## 3.7. Search methods (-t)

The program makes combinations of primes, collects the terms consisting only of those primes, and computes the arctan relations. -t selects how the combinations are made and how the terms are collected.

| -t | Method |
|---|---|
| 0 | Make the combinations for each number of primes (from -c to -d) and collect the terms. Uses a trie of the terms and pruning (default) |
| 1 | Collect the terms while making the combinations in lexicographic depth-first order (5 / 5,13 / 5,13,17 / ... / 5,17 / ...) |
| 2 | Same order as 1. Uses a trie of the terms and the same pruning as 0 |
| 3 | Same as 2, but chooses the next prime differently (by walking the children of the trie) |
| 10 | Same as 0, without the trie of the terms and pruning |
| 12 | Same as 2, without pruning |
| 13 | Same as 3, without pruning. Uses an internal table (-T) |

- All methods show the same set of arctan relations. The order is by the number of primes for 0 and 10, and lexicographic depth-first for the others.
- 0, 2 and 3 are the fast methods. 10, 12 and 13 are implementations without pruning, for checking the results. In an example (3k-all-64k-all.dat -m 3000 -c5 -d5 -l 9000 -g), 0, 2 and 3 took about 36 seconds, 13 about 116 seconds, and 1, 10 and 12 more than 150 seconds.
- AtanList_mt supports 0 and 3.

## 3.8. Search progress (progress line)

A search can take a long time. Sending a signal shows the progress of the search in one line (progress line).

> $ kill -USR2 PID # show a progress line and continue the search<BR>
> $ kill PID # show a progress line and exit (exits at once if the search has not started)

Ctrl-C is the same as kill PID. The progress line is written to out000.txt. On exit by kill PID or Ctrl-C, "# terminated by SIGTERM" and "# exit status : interrupted the program" are written after it. The format of the progress line depends on -t.

-t0, -t10:

```:text
# progress, primes=41,6037,17497,65521, total=36219170267, bitmap_skip=36219149802, pass=20465
```

- primes=: the combination of primes being processed
- total: number of combinations examined so far (including those skipped by pruning)
- bitmap_skip: number of combinations for which no arctan relation was computed, because they do not satisfy "every prime of the combination appears in two or more terms"
- pass: number of combinations for which arctan relations were computed (total - bitmap_skip)

-t1, -t2, -t3:

```:text
# progress, primes=13,29,257,269,421, depth=5, term_count=8
```

- depth: number of primes in the combination
- term_count: number of terms collected for the combination

-t12, -t13:

```:text
# progress, primes=5,137,173,281,353, comb_counter=81386, trie_skip_counter=232, depth=5, term_count=8, trie_count=23, trie_next_count=2438
```

- comb_counter: number of combinations for which arctan relations were computed
- trie_skip_counter: number of primes skipped because there are no terms (approximate; counted differently by -t12 and -t13)
- trie_count: number of trie nodes for the subsets of the combination
- trie_next_count: usage of the internal table of -T (-t13 only)

With AtanList_re, giving the primes after primes= to -r (`--restart`) restarts the search from that combination (see "3.9.1. Restarting an interrupted search"). For the progress line of AtanList_mt, see "3.9.2. Multithreaded version".

## 3.9. Details of the executables

Running make generates AtanList. It can search with a largest prime of 65536 or less using the built-in prime table.

To search with larger primes, give a prime table file with the option -p (`--prime-table`).
The prime table two_squares_tb-10m.csv (largest prime 10000000 or less) can be made with make two_squares_tb-10m.csv (PARI/GP is required).
A prime table is a CSV file with "prime,a,b" (prime = a^2+b^2, a > b) on each line. Primes are in ascending order, up to 2^32-1.

> $ ./AtanList -p two_squares_tb-10m.csv -m 10000000 < factorization-table

### 3.9.1. Restarting an interrupted search (AtanList_re)

AtanList_re is AtanList with the option -r (`--restart`), which restarts an interrupted search (compiled with the macro ENABLE_RESTART defined). Otherwise it behaves the same as AtanList and gives the same output.

If you send kill PID (SIGTERM) or press Ctrl-C during the search, the program shows the search progress (a progress line) and exits.

> $ ./AtanList_re -m 65536 < factorization-table &<BR>
> $ kill PID

Lines like the following appear at the end of out000.txt.

```:text
# progress, primes=41,6037,17497,65521, total=36219170267, bitmap_skip=36219149802, pass=20465
# terminated by SIGTERM
# exit status : interrupted the program
```

Give the primes after primes= to -r to restart the search from that combination. Use the same options as the interrupted run.

> $ ./AtanList_re -m 65536 -r 41,6037,17497,65521, < factorization-table

- Combinations are made in a fixed (lexicographic) order, so the combinations before the given one are skipped and the search starts with the given combination itself. When the progress line is shown, that combination has not been processed yet.
- On restart, out000.txt and out001.dat are appended to. The result lines in out001.dat are the same as those of a run without interruption.
- A search can be restarted only if the last line of out000.txt is "# exit status : interrupted the program"; otherwise it is an error. If out000.txt does not exist, the search is restarted without the check.
- It is also an error if the options differ from the previous run (they are compared with the line "# options (restart check):" in the header of out000.txt). `--threads`, `--stdout` and -i (input file) may differ.
- The counts in progress lines (total etc.) and atan_solve_call_count in the last #EOF line count only the part after the restart.
- You can also restart from the primes of a progress line shown by kill -USR2 PID.

### 3.9.2. Multithreaded version (AtanList_mt)

AtanList_mt makes the prime combinations with multiple threads (compiled with the macro ENABLE_MULTITHREAD defined). The option `--threads` gives the number of child threads. The default is 1, which uses no child threads.

> $ ./AtanList_mt -g -t0 -c 4 -d 4 -m 65536 `--threads` 8 < factorization-table

- -g (write PARI/GP code) is always on, even if not given. The PARI/GP processing is not parallelized. Process the output files with gp (see -g in -h).
- -s2 is not available. The default of -s is -s1 (to save memory, the primes and signs of each term used for the sign table of -s2 are not kept). The output lines are atan_solver1(...);.
- -t0 and -t3 are supported. -c and -d must be the same value, 4 or more. Without -c, -c is the same value as -d (e.g. -d 5 alone means -c 5 -d 5). The default of -d is 4.
- Child thread n writes its results to outNNN.dat (NNN: 3-digit n; out001.dat, out002.dat, ...). The maximum of `--threads` is 999. With `--threads` 1, the results are written to out001.dat. The header, progress lines, the summary line (# threads: ...), the #EOF line and the exit status line are written to out000.txt. `--stdout` cannot be used.
- The parent thread makes the first part of each combination and assigns making the last three primes to a child thread as a JOB. When a child thread is waiting for a JOB, a running child thread splits the rest of its JOB and passes making the last two primes as new JOBs (so that child threads do not sit idle because JOB sizes vary widely).
- The set of result lines is the same as with AtanList, but the order of the lines differs (the order in which JOBs finish depends on the threads).
- After kill -USR2 PID, a progress line is written to out000.txt when one of the JOBs finishes. primes= is the first part (the primes except the last two or three) of the earliest JOB that has not finished yet; all JOBs before it have finished. The counts (total etc.) are the sums over the JOBs finished at that time (combinations skipped by the parent thread are not included). With -t3, combinations not made because of pruning are not included either, so total is smaller than with -t0.
- After kill PID (SIGTERM) or Ctrl-C, a progress line is written, the child threads stop their running JOBs, and a "terminated by SIGTERM" line is written at the end of every file. "# exit status : interrupted the program" is written on the next line of out000.txt, and the program exits.

### 3.9.3. Restarting an interrupted multithreaded search (AtanList_mt_re)

AtanList_mt_re is AtanList_mt with -r (`--restart`) (compiled with the macros ENABLE_MULTITHREAD and ENABLE_RESTART defined). It is used in the same way as in "3.9.1. Restarting an interrupted search".

> $ ./AtanList_mt_re -g -c 4 -d 4 -m 65536 `--threads` 8 < factorization-table &<BR>
> $ kill PID

Lines like the following appear at the end of out000.txt.

```:text
# progress, primes=1277,2053, total=..., bitmap_skip=..., pass=..., jobs_done=..., jobs_queued=...
# terminated by SIGTERM
# exit status : interrupted the program
```

Give the primes after "primes=" to -r to restart the search from that JOB. Use the same options as the interrupted run (`--threads` may be changed).

> $ ./AtanList_mt_re -g -c 4 -d 4 -m 65536 `--threads` 8 -r 1277,2053, < factorization-table

- When `--threads` is 2 or more, -r takes two or three primes fewer than the value of -c (= -d) (the first part of a JOB). With `--threads` 1 it is the same as AtanList_re. So restarting with `--threads` changed between 1 and 2 or more is an error, because the number of primes does not match.
- On restart, out000.txt and outNNN.dat are appended to. Joining the result lines of all outNNN.dat gives the same result as a run without interruption. However, JOBs after the restart point that had finished before the interruption are run again, so some lines may appear twice (even in the same file). Remove the duplicates with sort -u etc. if needed.
- The counts in progress lines and atan_solve_call_count in the #EOF line count only the part after the restart.

# 4. License

Copyright (C) 2026 MATSUMOTO Ryuji <matsumoto.ryuji959(AT)mail.kyutech.jp>

This program is free software; you can redistribute it and/or modify it under the terms of
the GNU General Public License as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version (SPDX-License-Identifier: GPL-2.0-or-later).

This program is distributed in the hope that it will be useful, but **WITHOUT ANY WARRANTY**;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU General Public License for more details. The full text of the license is in
[COPYING](COPYING).
