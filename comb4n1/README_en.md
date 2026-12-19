<!--
  README_en.md -- comb4n1 の説明 (README.md の英訳)
  [ClaudeCode加筆] 初版作成 (README.md から翻訳)
  [ClaudeCode加筆] 2026-12-11: T = 1 の計算結果も out001.dat に出力する仕様に変更
  [ClaudeCode加筆] 2026-12-11: ログを out000.txt に出力する仕様に変更
  [ClaudeCode加筆] 2026-12-11: T の説明を「計算を行う子スレッドの数」に変更
  [ClaudeCode加筆] 2026-12-11: T の説明をヘルプの文面に合わせて修正
  [ClaudeCode加筆] 2026-12-18: 引数の順を T max_prime depth log2_max_num に変更 (d → depth)
  last updated : 2026年12月18日 (JST)
-->

# comb4n1: a program that builds factorization tables for searching arctan formulas for pi (Machin-like formulas)

by MATSUMOTO Ryuji

First version: December 10, 2026 (JST)<BR>
Last updated: December 18, 2026 (JST)

(Japanese version: [README.md](README.md))

comb4n1 / comb4n1_re build the factorization tables used when searching for arctan formulas for pi
(Machin-like formulas). The tables are used by AtanList, a separately distributed program.

The program enumerates every product of primes of the form 4n+1

    num = p1^e1 * p2^e2 * ... * pk^ek   (p1 < p2 < ... < pk, k <= depth, e_i >= 1)
    1 < num < max_num (= 2^log2_max_num)

and outputs those for which `num` or `2*num` can be written as

    n = x^2 + u^2,   x = isqrt(n),   x > u,   1 <= u < 512

- Written in C (gnu11), multithreaded with pthreads
- Uses `__uint128_t` while `num < 2^127`, and a simple 256-bit fixed-width multiprecision
  arithmetic beyond that (GMP is an option for verification only)
- `max_num` is at most 2^133 (about 10^40)
- Platform: Ubuntu 26.04 (x86-64). Requires GCC/Clang with `__uint128_t` support.

## 1. Installing the required packages

```sh
sudo apt update
sudo apt install build-essential        # gcc, make, libc development files
```

Only if you build the GMP version (for verification, `make USE_GMP=1`), also install the following.
It is not needed for the normal build.

```sh
sudo apt install libgmp-dev
```

## 2. Building

```sh
make
```

builds the following two binaries.

| Binary       | Description                                                                   |
|--------------|-------------------------------------------------------------------------------|
| `comb4n1`    | Normal version                                                                |
| `comb4n1_re` | Restart version (`-DENABLE_RESTART`). Can resume from an interrupted point with `-r` |

Other targets and options:

```sh
make clean            # remove the binaries, out*.dat and out000.txt
make USE_GMP=1        # use GMP above 128 bits (for verification; requires libgmp-dev)
```

The following macros can be changed at compile time via `CFLAGS` (normally not needed).

| Macro                | Default | Meaning                                                        |
|----------------------|---------|----------------------------------------------------------------|
| `U_LIMIT`            | 512     | Upper bound of u (u < U_LIMIT)                                 |
| `SPLIT_DEPTH`        | 0       | Depth at which the search is split into work units (0 = automatic; see "5. How work is assigned to child threads") |
| `ISQRT_METHOD`       | 2       | How the approximation of sqrt(num) is computed (0: sqrt(double), 1: exp2(log_sum/2), 2: product of sqrt(p)) |
| `LOG2_MAX`           | 133     | Upper limit of log2_max_num (can be raised up to 255 for testing) |

Example: `make CFLAGS="-O2 -Wall -Wextra -std=gnu11 -pthread -DU_LIMIT=1024"`

## 3. Usage and arguments

```
comb4n1 T max_prime depth log2_max_num
comb4n1_re T max_prime depth log2_max_num [-r POINT]
comb4n1 -h
```

| Argument       | Range     | Meaning |
|----------------|-----------|---------|
| `T`            | 1..999    | Number of worker threads that compute (T=1 means 2 threads in total, including the parent) |
| `max_prime`    | 5..65536  | Upper bound of the primes. Primes of the form 4n+1 (5, 13, 17, 29, ...) up to this value are used |
| `depth`        | 1..5      | Maximum number of distinct primes. All counts up to depth (1, 2, ..., depth) are searched |
| `log2_max_num` | 1..133    | log2 of max_num. Searches `num <= 2^log2_max_num - 1` |
| `-r POINT`     |           | (comb4n1_re only) Resume from an interrupted point. Example: `-r 5^27,53^1` |
| `-h`           |           | Show help |

- Help goes to stdout and error messages go to stderr. Both are in Japanese if the environment
  variable `LC_ALL` / `LC_MESSAGES` / `LANG` (the first one set, in this order) starts with `ja`,
  and in English otherwise.
- The log goes to `out000.txt` (always in English). Use `tail -f out000.txt` to watch a running process.
- **comb4n1 stops with an error if `out000.txt` already exists** (so that previous results are not
  overwritten). Move or remove the previous results before running it.
- **comb4n1_re runs even if `out000.txt` exists, and appends its log to it.**

Examples:

```sh
./comb4n1 1 1000 3 40                     # one worker thread; results go to out001.dat
./comb4n1 8 1000 5 133                    # 8 threads; results go to out001.dat .. out008.dat
```

### Controlling a running process (signals)

| Action                   | Behavior |
|--------------------------|----------|
| `kill -USR2 PID`         | Show progress and the restart point (the computation continues) |
| `kill PID` / Ctrl-C      | Stop. All threads are stopped and their results written out; then progress, the restart point and an example restart command are shown and the program exits (exit code 128 + signal number: 143 for SIGTERM, 130 for SIGINT) |

The PID is shown in the startup log in `out000.txt` (`# pid N: ...`). The messages shown on interruption also go to `out000.txt`.

### Interrupting and resuming

```sh
$ ./comb4n1 4 150 5 133 &           # kill PID while running (or Ctrl-C in the foreground)
$ tail out000.txt                   # the log after the interruption
...
# progress: units=15413/15413  p1=17 (3/16)  nums=183592403  hits=22393+17942  1.5s
# restart point: -r 17^3,73^1
# interrupted by signal 15. the slowest thread was at: 17^3,73^1
# to restart: comb4n1_re 4 150 5 133 -r 17^3,73^1

$ ./comb4n1_re 4 150 5 133 -r 17^3,73^1       # resume (use comb4n1_re; appends to out000.txt)
$ cat out*.dat | sort -u > result.txt         # merge, removing duplicates (the log, out000.txt, is not included)
```

- The normal version (comb4n1) also handles interruption and shows the restart point. Only comb4n1_re
  accepts `-r` to resume. Both process work in the same order, so a run interrupted with comb4n1
  can be resumed with comb4n1_re.
- On resume, output files (out000.txt and outNNN.dat) are **appended to**, not overwritten. Work after the restart point that had
  already finished before the interruption is output again, so remove duplicates with `sort -u`.
- The number of worker threads `T` may be changed on resume. `max_prime`, `depth` and `log2_max_num` must be
  the same as before the interruption.
- If the program is stopped with `kill -9`, results not yet written out are lost. Always stop it with
  `kill` (SIGTERM) or Ctrl-C.

## 4. Output data format

### Where output goes

| Output                        | Destination |
|-------------------------------|-------------|
| Log (lines starting with `#`) | `out000.txt` (comb4n1 stops with an error if it exists; comb4n1_re appends) |
| Results                       | Results of child thread i go to `outNNN.dat` (only out001.dat for T = 1; out001.dat and out002.dat for T = 2; ...) |
| Help                          | stdout |
| Error messages                | stderr |

Regardless of the number of worker threads, `cat out*.dat` gives all results (the log is out000.txt, which has a different extension and is not included).

### Result lines

Each line is one solution.

| u      | Format                                 | Example        | Meaning |
|--------|----------------------------------------|----------------|---------|
| u = 1  | `x:factor,factor,...,factor.`          | `8:5,13.`      | 5·13 = 65 = 8² + 1² |
| u > 1  | `x/u:factor,factor,...,factor.`        | `11/3:2,5,13.` | 2·5·13 = 130 = 11² + 3² |

- Prime factors are in ascending order, repeated according to multiplicity (`7:2,5,5.` means
  2·5·5 = 50 = 7² + 1²), and the line ends with a period.
- A line whose first factor is `2` is a solution for `2*num`.
- The order of lines has no meaning (it depends on the search order and thread assignment).
  Sort the output with `sort` before comparing.

### Log

Log lines start with `#` and are in English. The main ones:

```
# comb4n1 0.8 (uint128+u256)
# T=2  max_prime=100  depth=3  max_num=2^30-1  u<512  split_depth=1
# isqrt method=2  filter=on
# primes(4n+1): 11  (5 .. 97)
# output: out001.dat .. out002.dat
# pid 36743: kill -USR2 36743 shows progress, kill 36743 (or Ctrl-C) stops
# thread 1: units=32  nums=1962  hits=515+457  -> out001.dat
# thread 2: units=33  nums=1819  hits=460+451  -> out002.dat
# nums with 1 distinct prime(s): 65
# nums with 2 distinct prime(s): 770
# nums with 3 distinct prime(s): 2946
# total nums: 3781  (work units: 65)
# exact checks (after filter): 7562
# nums checked by u256 path: 0
# hits: num=x^2+u^2: 975, 2*num=x^2+u^2: 908
# elapsed: 0.001 s
```

| Log line                    | Meaning |
|-----------------------------|---------|
| `nums with k distinct prime(s)` | Number of nums made of k distinct primes |
| `total nums`                | Total number of nums checked, and the number of work units |
| `exact checks`              | Number of exact isqrt checks performed after passing the pre-check (filter) |
| `nums checked by u256 path` | Number of nums ≥ 2^127 that used multiprecision arithmetic (`GMP path` in the GMP version) |
| `hits`                      | Number of solutions of num = x²+u² and of 2·num = x²+u² |
| `progress` (on SIGUSR2 / interruption) | Completed work units / work units handed out, the current first prime p1 (its index / number of primes), number of nums checked, number of solutions, elapsed time |
| `restart point`             | The current restart point |

## 5. How work is assigned to child threads

The program runs one parent thread and T worker (child) threads that do the computation
(even with T = 1 there are two threads: 1 parent + 1 worker).

| Thread                  | Role |
|-------------------------|------|
| Parent thread (one)     | Writes the log (out000.txt), responds to signals (SIGUSR2 / SIGTERM / SIGINT), waits for the workers and prints the totals. Does no computation |
| Worker threads (T)      | Take work units and compute; worker i writes its results to outNNN.dat |

The search is a depth-first search that "picks primes in ascending order and raises each prime's
exponent 1, 2, ...". The top **s levels** of this search tree (the split depth) are cut off, and
their nodes are handed out to the child threads as **work units**.

    depth 1:  5^1   5^2   5^3 ...  13^1  13^2 ...
    depth 2:  5^1·13^1  5^1·13^2 ...  5^1·17^1 ...  5^2·13^1 ...
    depth 3 and below: searched by each thread inside its work unit

- **Choice of s**: s = 1 if `depth <= 3`, s = 2 if `depth >= 4` (can be changed with `-DSPLIT_DEPTH=n`).
  When depth is large, a single depth-1 node has a very large number of nums below it and the work
  would be badly unbalanced, so the work is split down to the second level to make work units smaller.
- **Contents of a work unit**
  - A node at depth s (e.g. `5^1,13^2` for s = 2): checks that num and the whole subtree below it
    (products with a third and further primes)
  - A node shallower than s (e.g. `5^1` for s = 2): checks only that num itself (its children are
    separate work units)
- **Distribution (dynamic assignment)**: a single generator protected by a mutex hands out work
  units one by one in depth-first order. Each thread fetches the next work unit whenever it becomes
  free. Since the work is not split evenly in advance, the load is balanced automatically even when
  the amount of computation varies greatly between work units.
- **Order and load imbalance**: work units starting with smaller primes have larger subtrees (more
  room for primes and exponents to multiply into num), and they are handed out first. Only small
  work units remain near the end, so it rarely happens that a single thread keeps running long after
  the others have finished. For example, `5 150 133` has 35963 work units.
- **Output**: each thread writes only to its own `outNNN.dat`, so threads never wait on each other
  for output. Which result ends up in which file depends on timing and varies from run to run.
- **Restart point**: work units carry sequence numbers in the order they are handed out, and each
  thread processes them in that order. Every work unit before the in-progress unit with the smallest
  sequence number (= the one the slowest thread is working on) is guaranteed to be complete, so that
  unit is shown as the restart point (in the form `-r 5^27,53^1`).

## License

GNU General Public License version 2 or later (GPLv2+). See [COPYING](COPYING) for the full text.

Copyright (C) 2026 MATSUMOTO Ryuji &lt;matsumoto.ryuji959(AT)mail.kyutech.jp&gt;
