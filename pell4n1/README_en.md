# pell4n1: a program that makes factorization tables for searching arctan formulas for π (Machin-like formulas)

by MATSUMOTO Ryuji

First version: December 15, 2026 (JST)<BR>
Last updated: December 18, 2026 (JST)

pell4n1 makes factorization tables of integers of the form x²+1, used to search for arctan formulas for π (Machin-like formulas).
The tables are used by AtanList, a separate program.

For the details of the algorithm, see the references in the [README_en.md in the parent directory](../README_en.md#section2-4). It is Størmer's method.

For x ≥ 2, the program searches for the x such that the prime factors of x²+1 are only 2 and primes of the form 4n+1,
using the minimal solutions of the Pell equation x² − D y² = −1 (obtained from the continued fraction of √D).

Japanese version: [README.md](README.md)

## Outline of the method

1. Choose 0 to depth primes of the form 4n+1 that are ≤ max_prime (combination S).
2. Form D = 2^{m₀} · Π_{p∈S} p^{m_p} (m₀ ∈ {0,1}, m_p ∈ {1,2}). Perfect squares are excluded.
3. Find the period L of the continued fraction of √D. If L is even, the equation with −1 has no solution.
   Writing the complete quotients as (P_k + √D)/Q_k, they are computed with P_0 = 0, Q_0 = 1, a_k = ⌊(a_0 + P_k)/Q_k⌋,
   P_{k+1} = a_k Q_k − P_k, Q_{k+1} = (D − P_{k+1}²)/Q_k (all integers).
   At the middle of the period, P_{h+1} = P_h means L = 2h and Q_{h+1} = Q_h means L = 2h+1, so the computation stops after half a period.
4. If L = 2h+1, the minimal solution is x = A_h B_h + A_{h−1} B_{h−1}, y = B_h² + B_{h−1}²,
   where A_k/B_k are the convergents (A_k = a_k A_{k−1} + A_{k−2}, and likewise for B_k).
5. Output the prime factors of x²+1 = D y². If y is not fully divided by primes of the form 4n+1 that are ≤ max_prime, append R.

By Størmer's theorem (if every prime factor of y divides D, the solution is the minimal one), every x that meets the condition
always appears as the minimal solution for some D.

Notation: p is a prime of the form 4n+1, m₀ and m_p are the exponents in D, (P_k + √D)/Q_k are the complete quotients of the continued fraction of √D, a_k are their integer parts (partial quotients),
A_k/B_k are the convergents, L is the period, and h is the position of the middle of the period (L = 2h or 2h+1).

## Build (Ubuntu 26.04)

```
sudo apt install gcc make libgmp-dev libpari-dev
make
make test
```

`make` builds four programs. `pell4n1-gmp_re` and `pell4n1-pari_re` are restartable versions built from the same sources
with `-DENABLE_RESTART` (see "Interrupting and restarting" below).

## Usage

```
pell4n1-gmp  [-q] T max_prime depth [max_len]
pell4n1-pari [-q] T max_prime depth [max_len]
pell4n1-gmp_re  [-q] [-r p1,p2,...] T max_prime depth [max_len]
pell4n1-pari_re [-q] [-r p1,p2,...] T max_prime depth [max_len]
```

| Argument | Meaning |
|---|---|
| T | Number of worker threads (1 to 999, so that the file names out001.dat to out999.dat fit in 3 digits) |
| max_prime | Largest prime of the form 4n+1 |
| depth | Maximum number of primes of the form 4n+1 to combine (2 is not counted) |
| max_len | Optional. D is skipped if the period of the continued fraction of √D exceeds this value. Default 100; 0 means no limit |

| Option | Meaning |
|---|---|
| `-h`, `--help` | Show help (in Japanese if the locale is Japanese) |
| `-q` | Do not output lines where the prime factors of x²+1 = D y² include primes other than those in the combination (2 and the chosen primes of the form 4n+1). Lines with R are not output either |

Options may be placed anywhere among the arguments.

With `-q`, each x is output only once, and the result equals "the x whose prime factors are only 2 and at most depth
distinct primes of the form 4n+1 that are ≤ max_prime" (except for D skipped because of max_len).
This is because, if all prime factors of x²+1 are primes in the combination, the D for that x is uniquely determined by the set of prime factors
(the regular D), and by Størmer's theorem x always appears as the minimal solution for that D.
The tests confirm that this output is the same as taking the lines without R from the output without `-q`, removing duplicates,
and keeping only the lines with at most depth distinct prime factors.
Example: `pell4n1-gmp -q 2 13 2` outputs 8 lines, for x = 2, 3, 5, 7, 8, 18, 57, 239.

### Output files (in the current directory)

| File | Contents |
|---|---|
| `out000.txt` | Log of the main thread (arguments, progress every 60 seconds, counts per thread, overall statistics). On normal termination the last line is `# exit status : normal end`. **If the file already exists, the program exits with an error** |
| `out001.dat` | Results of worker thread 1 (`out002.dat` for worker thread 2, and so on). Existing .dat files are overwritten, and this is recorded in out000.txt |

Result lines have the form `x:p1,p2,...,pn.` (prime factors in ascending order, with repetition). If there is a prime factor
larger than max_prime, `,R` is appended once at the end. Lines starting with `#` are log lines.
Work is handed out dynamically to idle threads in units of "combinations of primes S", so which file each x goes to,
and the order within a file, change from run to run (within each thread, lines are in the order found).

```
$ ./pell4n1-gmp 2 13 2
$ cat out*.dat | grep -v '^#' | sort -n
2:5.
3:2,5.
5:2,13.
7:2,5,5.
8:5,13.
18:5,5,13.
18:5,5,13.
57:2,5,5,5,13.
239:2,13,13,13,13.
12238:5,13,13,R.
54608393:2,5,5,13,13,13,13,R.
```

### Interrupting and restarting

The unit of work is a "combination of primes", handed out to idle threads in a fixed order (by increasing number of primes r, and in lexicographic order for the same r).
All the programs accept the following signals.

| Signal | Action |
|---|---|
| `kill -USR2 PID` | Write to out000.txt the last completed combination (all combinations before it are also completed) and the restart point. The computation continues |
| `kill PID` (SIGTERM), Ctrl-C (SIGINT) | Finish the combinations being computed, then exit. Write to out000.txt the restart point (the first combination not completed) and the command to resume, and make the last line `# exit status : interrupted the program`. The exit code is 128 + the signal number (143 for SIGTERM) |

- An interrupt request is checked in only one place, before each thread takes its next combination (so it does not slow down the computation).
  Each thread finishes the combination it is computing, then flushes and closes its file before it stops,
  so a .dat file is never cut off in the middle of a line.
- The time to stop is the time to finish the combinations being computed (measured: a few milliseconds with max_len=3000, 0.1 to 0.2 seconds with `100 4 0`).
  If max_len is 0 (no limit) or larger than 1000000, a D with a very long period can make a single combination take a long time,
  so when `kill PID` is received, a line such as
  `# note: max_len=0 (unlimited), so finishing the current combinations (and stopping) may take a long time`
  is written to out000.txt.
- Example: the end of out000.txt

  ```
  # interrupted by SIGTERM
  # last completed combination: 29,61,73,281 (all combinations up to it are completed)
  # restart point (first combination not completed): 29,61,73,293
  # to resume: pell4n1-gmp_re -r 29,61,73,293 2 300 4 3000  (T may be changed)
  # exit status : interrupted the program
  ```

With a restartable version (`*_re`), give the restart point to `-r` as in the printed command,
and the computation resumes from that combination.

- Output is appended to the existing out000.txt and out*.dat files (`# ---- resumed run (appended) ----` is written as a separator).
- If out000.txt exists, the program exits with an error unless its last line is `# exit status : interrupted the program`
  and max_prime, depth, max_len and `-q` are the same as in the previous run (they are checked against the `# params:` line in out000.txt).
  T may be changed. If out000.txt does not exist, nothing is checked.
- All combinations handed out before the interruption are completed, so the restart point is the next combination not yet handed out.
  No combination is computed twice after resuming.
- The tests confirm that the combined result of an interrupted run and its resumed run is the same as that of an uninterrupted run (including the number of duplicate lines).
- The normal versions (without `_re`) exit with an error if out000.txt exists, and do not accept `-r`. To resume an interrupted run, use `*_re`.

### Performance

Version 0.5.0, AMD Ryzen 7 5800X (8 cores, 16 threads, 32 MB L3), Ubuntu 26.04, median of 3 runs (elapsed time).
The run times varied by less than 1% across the 3 runs. The outputs of the GMP and PARI versions match under all conditions.

| Arguments | Description | GMP T=1 | GMP T=8 | GMP T=16 | PARI T=1 | PARI T=8 | PARI T=16 |
|---|---|---|---|---|---|---|---|
| `600 4` | Many short periods (max_len=100) | 2.95 s | 0.38 s | 0.24 s | 3.27 s | 0.42 s | 0.28 s |
| `300 4 3000` | Medium periods | 7.46 s | 0.96 s | 0.62 s | 9.07 s | 1.18 s | 0.82 s |
| `100 4 0` | No limit (longest period about 520,000, huge numbers) | 2.16 s | 0.38 s | 0.35 s | 3.09 s | 0.56 s | 0.54 s |

- The GMP version is faster, and the gap widens with more multiple-precision arithmetic (1.1 to 1.4 times at T=1).
- T=8 (the number of physical cores) is 5.5 to 7.8 times faster. T=16 (SMT, 2 threads per core) adds about 1.5 times
  for `600 4` and `300 4 3000`. `100 4 0` hardly improves, because the time is concentrated in a few D with long periods.
- Peak memory is 3 to 8 MB for the GMP version and 8 to 36 MB for the PARI version (the PARI version has a PARI stack per thread).

### Notes

- The period L can grow as long as O(√D log D), so the default max_len is 100.
  The periods of solutions without R (x whose prime factors are all ≤ max_prime) are very short; the longest measured was about 20.
  max_len mainly reduces the lines with R.
  The denominators of the convergents grow at least as fast as the Fibonacci numbers (B_k ≥ F_{k+1}),
  so L ≤ log_φ(√5·y) + 1 holds.
- The summary in the log shows the number of skipped D and the longest period among solutions without R.
  If the latter exceeds half of max_len, a `# warning:` line is output; increase max_len in that case.
- For a complete search, specify 0 for max_len.
- Every minimal solution with an odd period is output, so the same x may appear again from a different D
  (for example, 18 appears from both D=13 and D=325). Lines for the same x are identical as strings,
  so duplicates can be removed when collecting results with `cat out*.dat | grep -v '^#' | sort -u`.
  Solutions from a "non-regular" D, where y contains a prime that does not divide D, may find x containing more primes than depth,
  so they are deliberately kept in the output (this is not exhaustive).
  Use `-q` if you do not want them.

## License
GNU General Public License version 2 or later (GPLv2+). See [COPYING](COPYING) for the full text.

Copyright (C) 2026 MATSUMOTO Ryuji <matsumoto.ryuji959(AT)mail.kyutech.jp>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version (SPDX-License-Identifier: GPL-2.0-or-later).

This program is distributed in the hope that it will be useful,
but **WITHOUT ANY WARRANTY**; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details. The full text of the license is in [COPYING](COPYING).

Claude Code (Anthropic) was used to write this program.
