# factor4n1: a program that creates prime factorization tables for searching arctan formulas for pi (Machin-like formulas)

by MATSUMOTO Ryuji

First version: December 9, 2026 (JST)<BR>
Last updated: December 12, 2026 (JST)

factor4n1-pari / factor4n1-gmp are programs that create prime factorization tables used when searching for arctan formulas for pi (Machin-like formulas). The tables are used by AtanList, a separately distributed program.

A program that factorizes `x^2 + u^2` into primes for every x in a given range.
It is multithreaded with pthreads.

Japanese version: [README.md](README.md)

## Binaries

| Binary | Factorization library | Range of n, m |
|---|---|---|
| `factor4n1-pari` | PARI/GP | no upper limit (2^64 or larger is OK) |
| `factor4n1-gmp`  | GMP (with its own Pollard rho implementation) | maximum value of m is 2^64-1, but no limit if max_prime is 1 to 2^20 |

For large numbers (x above about 2^32), the pari version is faster.

## Requirements

- C compiler (gcc), make
- GMP (`libgmp-dev`)
- PARI/GP library (`libpari-dev`). The thread-safe TLS build (`libpari-gmp-tls`) is required.

### Installation

The following commands have been **tested on Ubuntu 26.04 only**.
They should be almost the same on other Debian-based distributions, but package names
or versions may differ.

```sh
sudo apt update
sudo apt install build-essential libgmp-dev libpari-dev
```

- `build-essential` installs gcc and make.
- Installing `libpari-dev` also installs the thread-safe `libpari-gmp-tls9` as a dependency
  (on Ubuntu 26.04, `libpari.so` points to the TLS build).
- To verify the results, it is handy to install the PARI/GP interactive environment `pari-gp` as well
  (`sudo apt install pari-gp`; not needed for building).

## Build

```sh
make          # build both binaries
make pari     # build factor4n1-pari only
make gmp      # build factor4n1-gmp only
make test     # check the output against the examples
make clean    # remove generated files
```

## Usage

```sh
./factor4n1-pari T n m u max_prime
./factor4n1-gmp  T n m u max_prime
```

| Argument | Meaning |
|---|---|
| T | number of threads (1-999). 1 means single thread |
| n | start number (>= 2). Exponent form is allowed |
| m | end number (>= 3, n < m). x runs up to m-1. Exponent form is allowed |
| u | 1 <= u < 512 |
| max_prime | 0 <= max_prime <= 2^32-1. Only values whose prime factors are all <= max_prime are output. 0 means no limit (output all results) |

- `x^2 + u^2` is factorized for x = n, n+1, ..., m-1.
- The number of values m-n must be less than 2^64.
- n and m can also be given in exponent form "mantissa`e`exponent" (the value is mantissa × 10^exponent).
  Both the mantissa and the exponent are unsigned decimal integers, and `E` may be used instead of `e`.
  The exponent can be up to 200.
  Examples: `1e20` = 10^20, `25e3` = 25000, `3E30` = 3×10^30.
  Decimals (`1.5e3`) and signs (`+1e5`, `1e-2`) are not accepted.

  ```sh
  ./factor4n1-pari 4 1e20 1e20+1000 1 0   # not allowed (expressions cannot be used)
  ./factor4n1-pari 4 1e20 100000000000000001000 1 0   # give m as a plain integer
  ./factor4n1-pari 4 1e20 10000000000000001e4 1 0     # m = 10^20 + 10^4
  ```
- All five arguments are required.
- `-h` or `--help` shows the help. If the environment variables (`LC_ALL` → `LC_MESSAGES` → `LANG`)
  indicate Japanese (start with `ja`), the help is in Japanese; otherwise it is in English.
- Error messages (standard error), such as those for invalid arguments, follow the same rule
  and are in Japanese or English.
- The help is shown on standard output. The log of a calculation is written to `out000.txt`,
  not to standard output (see below).

## Filtering by max_prime

If max_prime is not 0, only the x for which every prime factor of `x^2 + u^2` is at most max_prime
is output (a prime factor equal to max_prime is allowed). If max_prime is 0, there is no limit and
all results are output.

```
$ ./factor4n1-pari 1 2 10 1 13
$ sort -n -m -t: -k1,1 out*.dat
2:5.
3:2,5.
5:2,13.
7:2,5,5.
8:5,13.
```

(4:17. / 6:37. / 9:2,41. have a prime factor larger than 13, so they are not output)

- When gcd(x, u) = 1, the prime factors of `x^2 + u^2` are only 2 and primes that leave remainder 1
  when divided by 4, so only those primes are used for trial division.
- If max_prime is at most 2^20 (= 1048576), both versions decide by trial division by primes up to
  max_prime only (the log shows `(trial division only)`).
- If max_prime is larger than 2^20, the value is factorized as usual. The gmp version stops as soon as
  it finds a prime factor larger than max_prime.
- Values that are not output because of this condition are counted as `filtered` in the log.

## Assignment to threads

x is split into blocks of u numbers, `[k*u, (k+1)*u)`. Starting from the first block that overlaps
the range `[n, m)`, the blocks are assigned to threads 1, 2, ..., T, 1, 2, ... in turn (round robin).
Even when the range is very wide, such as n=2, m=10^10, every thread gets an even mix of small
and large numbers.

- When u = 1, values are assigned one by one (x=2 to thread 1, x=3 to thread 2, ...).
- Example: with u = 6, T = 2, n = 2, the block `[0,6)` (actually x=2 to 5) goes to thread 1,
  `[6,12)` to thread 2, `[12,18)` to thread 1, and so on.

When u ≠ 1, an x for which x/u can be reduced (gcd(x, u) ≠ 1) is skipped. gcd(x, u) depends only
on the remainder r of x divided by u (gcd(x, u) = gcd(r, u)), so the program first builds a table
for r = 0 to u-1 that says whether the fraction can be reduced. Every block contains the same number
of values to output (the number of remainders coprime to u), so skipping does not unbalance the threads.

## Output

- **Log file `out000.txt`**: a short log from the parent thread (range, number of blocks,
  assignment of each thread, number of output lines, elapsed time, etc.).
  If `out000.txt` already exists, the program stops with an error and does not calculate anything
  (so that an earlier log is never overwritten). Delete or rename it before running again.
  Because its extension is `.txt`, it does not match `out*.dat` and is not included in `sort`.
- **Files**: results are written to `out001.dat`, `out002.dat`, ... (one file per thread).
  Each file is in ascending order of x, but each file holds scattered values of x,
  so use `sort` to get all results in ascending order. Since each file is already sorted,
  `-m` (merge only) puts them in order quickly.
  The first block of the range goes to thread 1, so the first line of `out001.dat` has the smallest x.

  ```sh
  sort -n -m -t: -k1,1 out*.dat > result.txt   # when u = 1 (lines are x:...)
  sort -n -m -t/ -k1,1 out*.dat > result.txt   # when u ≠ 1 (lines are x/u:...)
  ```

  To be safe, the separator `-t:` (u = 1) or `-t/` (u ≠ 1) and `-k1,1` are given so that only x
  at the start of each line is compared as a number (`sort -n -m out*.dat` gives the same result).

Each line is "number:prime factors in ascending order, separated by commas, ending with a period".
Repeated prime factors are listed as many times as they occur.

### When u = 1

```
$ ./factor4n1-pari 1 2 10 1 0
$ sort -n -m -t: -k1,1 out*.dat
2:5.
3:2,5.
4:17.
5:2,13.
6:37.
7:2,5,5.
8:5,13.
9:2,41.
```

### When u ≠ 1

Lines have the form `x/u:factors...`. If x/u can be reduced (e.g. 6/2), the value is skipped.

```
$ ./factor4n1-pari 2 2 22 2 0
$ sort -n -m -t/ -k1,1 out*.dat
3/2:13.
5/2:29.
7/2:53.
9/2:5,17.
11/2:5,5,5.
13/2:173.
15/2:229.
17/2:293.
19/2:5,73.
21/2:5,89.
```

### Example log and file

The log messages are always in English and are written to `out000.txt`
(nothing is shown on standard output).

```
$ ./factor4n1-pari 3 2 10 1 0
$ cat out000.txt
[log] backend : pari
[log] range   : x = 2 .. 9 (count: 8)
[log] u       : 1 (outputs per block: 1)
[log] max_prime : 0 (no limit)
[log] blocks  : 8 (block size = u)
[log] threads : 3
[log] thread   1 : 3 blocks, first x = 2 -> out001.dat
[log] thread   2 : 3 blocks, first x = 3 -> out002.dat
[log] thread   3 : 2 blocks, first x = 4 -> out003.dat
[log] 3 threads started
[log] thread   1 : 3 lines, 0 skipped, 0 filtered, 0.000 sec
[log] thread   2 : 3 lines, 0 skipped, 0 filtered, 0.000 sec
[log] thread   3 : 2 lines, 0 skipped, 0 filtered, 0.000 sec
[log] total   : 8 lines, 0 skipped, 0 filtered
[log] elapsed : 0.001 sec
$ cat out001.dat
2:5.
5:2,13.
8:5,13.
$ LANG=C ./factor4n1-pari 3 2 10 1 0
error: out000.txt already exists (remove it before running)
```

## Notes

- Running the program overwrites `out001.dat` etc. in the current directory. However, if the log
  `out000.txt` already exists, the program stops with an error, so `out001.dat` etc. are not overwritten.
  If an earlier run produced more files (for example, you rerun with fewer threads),
  the old files remain, so delete them before running `sort`.
- If there are more threads than blocks, the number of threads is reduced to the number of blocks.
- The gmp version uses only Pollard's rho method, so a single value can take several minutes
  when x is close to 2^64. With max_prime from 1 to 2^20, only trial division is used,
  so it is fast even when x is large. In that case the gmp version has no upper limit on m
  (2^64-1), and n, m of 2^64 or larger can be given.

## Files

| File | Contents |
|---|---|
| `main.c` | argument parsing, assignment to threads, file output, log |
| `factor.h` | common interface of the factorization backends |
| `factor_pari.c` | PARI backend |
| `factor_gmp.c` | GMP backend |
| `Makefile` | build rules |
| `test/` | expected outputs for `make test` |
| `COPYING` | full text of the GNU General Public License version 2 |

## License

Copyright (C) 2026 MATSUMOTO Ryuji <matsumoto.ryuji959(AT)mail.kyutech.jp>

This program is free software; you can redistribute it and/or modify it under the terms of
the GNU General Public License as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version (SPDX-License-Identifier: GPL-2.0-or-later).

This program is distributed in the hope that it will be useful, but **WITHOUT ANY WARRANTY**;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU General Public License for more details. The full text of the license is in
[COPYING](COPYING).

The pari version uses PARI/GP (GPL v2 or later), and both versions use GMP
(LGPL v3 or GPL v2 or later).

This program was written with the help of Claude Code (Anthropic).
