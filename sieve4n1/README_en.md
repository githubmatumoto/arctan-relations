# sieve4n1: a program that makes factorization tables for searching arctan formulas for π (Machin-like formulas)

by MATSUMOTO Ryuji

First version: December 11, 2026 (JST)<BR>
Last updated: December 18, 2026 (JST)

sieve4n1 makes the factorization tables used to search for arctan formulas for π (Machin-like formulas).
The tables are used by AtanList, a separate program.

sieve4n1 sieves x^2+1 (n ≤ x < m) with the primes up to max_prime. It prints every x for which
x^2+1 is (estimated to be) a product of primes ≤ max_prime only.
For the details of the algorithm, see the references in the [README_en.md in the parent directory](../README_en.md#section2-3). It is implemented with multiple threads.

Japanese version: [README.md](README.md)

## 1. Installing the required packages

The program has been tested on Ubuntu 26.04 LTS (x86-64) with gcc 15.2.

The build needs a C compiler (gcc), make, and the development files of the standard C library.
On Ubuntu, install them with:

```sh
sudo apt update
sudo apt install build-essential
```

`build-essential` provides gcc, make and libc6-dev. libc6 already includes the math library (libm)
and POSIX threads (pthread), so you need no other packages.

The benchmark script `bench.sh` uses bash, awk, lscpu and nproc. A standard Ubuntu installation
includes them. If any is missing, run `sudo apt install gawk util-linux coreutils`.

The program computes x^2+1 with the 128-bit integer type `__uint128_t`, so the compiler must support it.
gcc and clang support it on 64-bit platforms. `make` checks for it first and stops with an error
if it is not available.

## 2. Building

```sh
make
```

This builds the executables `sieve4n1`, `sieve4n1u` (the x^2+u^2 version, Section 8) `sieve4n1lim` (the version limited to max_prime = 3733, Section 9) and `complete_data` (restores the prime factors of data generated without `-f`, Section 10). The default compiler options are `-O2 -march=native -Wall -Wextra`.
`-march=native` makes the compiler use the instructions of the CPU it runs on (AVX-512BW, AVX2, etc.).
To run the program on a different CPU, rebuild it on that CPU or change `CFLAGS`.

```sh
make clean                          # remove the executable
make CFLAGS="-O2 -Wall"             # without -march=native (generic build without SIMD)
make CC=clang                       # build with clang
```

### Tuning for your CPU (optional)

The best size of the small array, the best primes for the initial pattern and the best number of threads
depend on the CPU. `bench.sh` measures them, then prints the recommended values and the `make` command to use.

```sh
./bench.sh 1000000000000000 1000001000000000 65536    # measure on 1e9 numbers from 1e15 (about 5 minutes)
make clean
make TUNE="-DSEG_SIZE=65536u -DPATTERN_PRIMES=4 -DPATTERN_POW5=2"    # use the printed values
```

Run `bench.sh -h` for details. The main macros you can set with `TUNE` are:

| Macro | Default | Meaning |
|---|---|---|
| `SEG_SIZE` | 65536 | number of elements of the small array for -t1 (a multiple of 8) |
| `SEG2_BITS` | 15 | the small array for -t2 has 2^SEG2_BITS elements |
| `BUCKET_MAX` | 2^20 | largest P^n handled by the buckets in -t2 (larger ones go to the queue) |
| `PATTERN_PRIMES` | 4 | number of primes in the initial pattern of the small array (taken in order from 5,13,17,29,37; 0 to 5) |
| `PATTERN_POW5` | 2 | power of 5 in the pattern (5^1 to 5^3) |

## 3. Usage and arguments

```
sieve4n1 [-tMETHOD] [-f] threads n m max_prime
sieve4n1 -h
```

| Argument | Description |
|---|---|
| threads | number of worker threads (1 to 999). The number of physical cores is recommended (hyper-threading gives almost no gain) |
| n | first value of x (at least 10^9 = 1000000000) |
| m | end of the range; m itself is excluded, so the last x is m-1 (at most 2^64-1 = 18446744073709551615, and n < m) |
| max_prime | largest prime to use (101 to 65536; the small primes are used to initialize the small array) |

n and m can also be given in the exponential form "MANTISSAeEXPONENT" (for example `1e15` = 10^15,
`25e14` = 2.5×10^15). The mantissa is an integer and the exponent is an integer from 0 to 19;
signs and decimal points are not allowed. `E` can be used as well.
A value larger than 2^64-1 is an error.

| Option | Description |
|---|---|
| `-t0` | priority queue only (for debugging; slow) |
| `-t1` | segmented sieve (default) |
| `-t2` | segmented sieve with buckets (a smaller array; medium-sized P^n are kept in buckets) |
| `-f` | factor the candidates and print the factors (by default only the candidate x is printed) |
| `-h` | show the help |

Options can appear before, between or after the arguments.
The help and the argument error messages are in Japanese if the locale (checked in the order `LC_ALL`,
`LC_MESSAGES`, `LANG`) starts with `ja`. Otherwise they are in English. The log is always in English.

Whether -t1 or -t2 is faster depends on the CPU and on the range (near 1e15, -t2 was a few percent faster
in one test). Use `bench.sh` to compare them.

Example:

```sh
mkdir run1 && cd run1
../sieve4n1 4 1000000000000000 1000010000000000 65536
```

## 4. Output files

The program creates the following files in the current directory:

| File | Contents |
|---|---|
| `out000.txt` | log of the parent thread |
| `out001.dat` | results of worker thread 1 |
| `out002.dat` | results of worker thread 2 |
| ... | (worker thread k writes `outNNN.dat`, where NNN is k with 3 digits) |

If `out000.txt` already exists, the program stops with an error so that it does not overwrite earlier results.
Run it in a new directory, or move the old files away first.

### 4.1 Format of the results (outNNN.dat)

Each line holds one x.

**Default (without `-f`): candidate x only**

```
number:.
```

The line is the number, a colon and one dot. For example, the first lines of out001.dat for
`sieve4n1 2 1e9 1000010000 65536` are:

```
1000000176:.
1000000282:.
1000000312:.
```

The program does not factor the numbers. It skips the second pass to save time, and the factorization
is meant to be done later from the output files.
The candidates come from a coarse test that uses the threshold computed at the first x of each segment
of the small array. It never misses an x that satisfies the condition, but it may also output some x that
the exact test (below) would reject. However, since n >= 10^9, the threshold changes very little within a
segment (about 10^-4 in log), so in practice the result is almost the same as the exact test (near 10^9
the x were exactly the same as with `-f`).
(-t0 tests each x exactly, so its output has no extra candidates.)

**With `-f`: prime factors**

```
number:p1,p2,...,pn.
```

The prime factors are in ascending order and repeated by their multiplicity, separated by commas,
and the line ends with a dot. For example (the first lines of `sieve4n1 -f 1 1e9 1000010000 65536`):

```
1000000176:17,7013,8161,24953,41189.
1000000282:5,5,13,41,313,977,5237,46861.
1000000312:5,17,2689,9437,12437,37277.
1000000382:5,5,41,41,73,197,761,853,2549.
1000000599:2,557,1453,6637,7193,12941.
1000000691:2,53,53,461,1301,5849,50741.
```

Because the test is loose, x^2+1 of an output x may still contain a prime factor larger than max_prime.
In that case the line has no factors and only a single dot (the same form as the default
candidate output).

### 4.2 The test

For each prime power P^n that divides x^2+1, the program adds log(P) (and log 2 for the prime 2 when x is odd).
It outputs x when the sum exceeds log(x^2+1) × 0.9. If the sum equals log(x^2+1), x^2+1 is fully factored.
The test is deliberately loose to allow for rounding errors, so the output also includes some x whose
x^2+1 has a prime factor larger than max_prime.

### 4.3 Order of the output

Within each file, x is in ascending order. However, the range is assigned to the threads dynamically, one
block at a time (see the next section), so each file holds x from scattered parts of the range.
To sort all results by x, use for example:

```sh
cat out*.dat | sort -t: -k1,1n > all.txt
```

### 4.4 Format of the log (out000.txt)

Every log line starts with `#`. Example:

```
# sieve4n1 multi thread, method -t1: segmented sieve + priority queue
# start: 2026-12-12 10:49:57 JST
# output: candidates only: x:.  (factor them later)
# threads=2 n=1000000000 m=1000010000 max_prime=65536  (sieve range: 1000000000 <= x <= 1000009999)
# primes(p=1 mod 4)=3257  root cells(p^n<2^64)=27464  roots used=27454
# segment size=65536  pattern primes=2,5^2,13,17,29  slot=uint16
# threshold scan=AVX-512BW
# block size=65536  blocks=1  init=0.022s
# thread 1: blocks=1  output=61 (x:., not factored)  time=0.000s
# thread 2: blocks=0  output=0 (x:., not factored)  time=0.000s
# total: segments=1  coarse candidates=61  output=61 (x:., not factored)
# end: 2026-12-12 10:49:57 JST
# time: init=0.022s sieve=0.000s total=0.022s
# exit status: normal end
```

The last line `# exit status: normal end` is written only when the run ends normally (no write error on the output files).
`complete_data` (Section 10) checks this line.

While computing, the parent thread writes a progress line every 60 seconds
(`# progress: ... blocks done/total (%)  elapsed=seconds  remaining=estimated seconds`).
With `-f`, the per-thread and total lines also show the number of fully factored x (`complete`) and
the number of x with a remaining factor larger than max_prime (`with cofactor`).

## 5. How the work is assigned to the worker threads

- Setup (done once by the parent thread): for every prime P ≡ 1 (mod 4) up to max_prime and every n with
  P^n < 2^64, the program computes the roots of t^2 ≡ -1 (mod P^n). It also builds the initial pattern of
  the small array and a table of logarithms. All threads share these tables read-only.
- The range n..m-1 is divided into "blocks" of equal size. The block size is chosen as follows:
  - aim for at least about 64 blocks per thread (range ÷ (threads × 64)),
  - keep it between the size of the small array (SEG_SIZE, 65536 by default) and 2^26 (about 67 million),
  - round it to a multiple of SEG_SIZE.

  The last block may be shorter.
- Each worker thread takes the next block number from a shared atomic counter, processes that block, and repeats
  (dynamic assignment). A thread that finishes early simply takes the next block. As a result, all threads
  finish at about the same time even when the CPU load is uneven or the amount of work varies across the range.
- At the start of each block, a thread computes the sieve positions for that block from the roots, then
  processes the block one segment of the small array at a time. Threads do not share any data they write.
  The only synchronization is taking a block number (an atomic operation) and reporting that the thread has finished.
- Each thread writes to its own file (`outNNN.dat`), so one file holds x from scattered blocks
  (in ascending order within the file).
- The parent thread does no sieving. It waits for the worker threads and writes progress to the log every 60 seconds.

## 6. Outline of the algorithm

- The prime factors of x^2+1 are 2 (at most once) and primes P ≡ 1 (mod 4). There are two roots
  modulo P^n (t and P^n - t), and x^2+1 is divisible by P^n when x ≡ t (mod P^n).
- `-t0`: the cells {x, P^n, P, log P} are kept in a priority queue (min-heap) keyed by x. The program pops all
  cells with the same x, adds up their logs, adds P^n to x and pushes each cell back.
- `-t1`: the range of x is divided into segments of a small array (uint16_t; log P multiplied by 256 and
  rounded to an integer). Prime powers P^n not larger than the segment size sieve the array directly
  (segmented sieve), and only larger P^n go through the queue.
  The frequent factors 2, 5, 25, 13, 17 and 29 are not sieved. Instead, the array is initialized from a
  precomputed pattern indexed by x mod (2·25·13·17·29).
  The threshold test adds a bias and checks the most significant bit, many elements at a time, using
  AVX-512BW or AVX2 (or, without them, 64-bit integer operations on 4 elements at once).
- `-t2`: the segments are reduced to 2^15 elements. Prime powers with 2^15 < P^n ≤ 2^20 go into buckets
  indexed by the segment they hit next, and only larger P^n go through the queue.
- With `-f`, the program sieves again only the segments that have candidates and collects the prime factors
  (the second pass). It then tests each candidate exactly with a sum of float logarithms and checks the
  factors by 128-bit integer division.

See [CHANGELOG.md](CHANGELOG.md) (in Japanese) for the history and the measurements.

## 7. Files

| File | Contents |
|---|---|
| `sieve4n1.c` | the program (common source of sieve4n1, sieve4n1u and sieve4n1lim) |
| `complete_data.c` | restores the prime factors of data generated without `-f` (Section 10) |
| `sieve4n1_common.h` | definitions shared by sieve4n1* and complete_data (file name `out000.txt`, the exit status line, etc.) |
| `Makefile` | build rules |
| `sieve4n1lim_cuda.c` | host side of the GPU (CUDA) version of sieve4n1lim (Section 11) |
| `sieve4n1lim_gpu.cu` | CUDA implementation of the GPU version (Section 11) |
| `sieve4n1lim_gpu_emu.c` | CPU emulation of the GPU side (for testing without a GPU, Section 11) |
| `sieve4n1lim_gpu.h` / `sieve4n1lim_kernel.h` | common definitions and the kernel body of the GPU version (shared by CUDA and the emulation) |
| `gpu_test.sh` | script comparing the GPU version with sieve4n1lim_sub (sieve4n1lim for the addition version) and measuring the speed (Section 11) |
| `gpu_tune.sh` | script comparing the speed of the GPU version with different tuning macros (Section 11) |
| `gpu_profile.sh` | script profiling the GPU kernel with Nsight Compute and saving the result as text (Section 11) |
| `gpu_sub_bench.sh` | script comparing the speed of the GPU addition version and the subtracting sieve (the default) (Section 11) |
| `bench.sh` | benchmark script that measures the best settings for your CPU (`-L` for sieve4n1lim) |
| `README.md` / `README_en.md` | this description (Japanese / English) |
| `CHANGELOG.md` | change history (in Japanese) |
| `COPYING` | GNU General Public License version 2 |

## 8. sieve4n1u: sieving x^2+u^2

`make` also builds `sieve4n1u`, which is the same source sieve4n1.c compiled with the macro `-DEXTENDED_SEARCH`.
It sieves x^2+u^2 (1 < u < 512) instead of x^2+1.

```
sieve4n1u [-tMETHOD] [-f] threads n m max_prime u
```

- The first four arguments and the options are the same as for sieve4n1. The fifth argument u is an integer with 1 < u < 512.
- It prints only the x with x > u and gcd(x,u) = 1. The test is log(x^2+u^2) × 0.9.
- The output format is `x/u:.` (default) or `x/u:p1,p2,...,pn.` (with `-f`).
  Example (the first lines of `sieve4n1u -f 1 1e9 1000010000 65536 2`):

```
1000000171/2:5,17,4129,9661,11549,25537.
1000000611/2:5,5,61,157,269,757,1409,14557.
1000000835/2:17,461,509,1733,6397,22613.
1000001441/2:5,13,397,449,2053,2237,18793.
1000001477/2:269,1321,8353,12049,27961.
1000001481/2:5,17,17,1097,4133,7589,20113.
```

Mathematical background:

- If gcd(x,u) = 1, every odd prime P dividing x^2+u^2 satisfies P ≡ 1 (mod 4)
  (P | x^2+u^2 means (x/u)^2 ≡ -1 (mod P), so -1 is a quadratic residue).
  The prime 2 divides x^2+u^2 exactly once when both x and u are odd (x^2+u^2 ≡ 2 (mod 4)).
- With a root t of t^2 ≡ -1 (mod P^n), x^2+u^2 ≡ 0 (mod P^n) if and only if x ≡ ±t·u (mod P^n).
  Multiplying the roots of sieve4n1 by u is therefore enough, and the same sieve (-t0/-t1/-t2, multithreading) works unchanged.
- A prime P that divides u divides x^2+u^2 only if P also divides x (so gcd(x,u) ≠ 1). Such primes are not used in the sieve.

## 9. sieve4n1lim: the version limited to max_prime = 3733

`make` also builds `sieve4n1lim`, which is the same source compiled with the macro `-DLIMITED_SEARCH`.
It is a faster version for max_prime = 3733 only (there are exactly 256 primes of the form 4n+1 up to 3733) and for x^2+1 (u = 1) only.

```
sieve4n1lim [-tMETHOD] [-f] threads n m 3733
```

- The arguments, options and output format are the same as for sieve4n1. A max_prime other than 3733 is an error.
- The default method is `-t2` (it was the fastest in this setting). `-t1` and `-t0` can also be used.
- The small array is uint8_t (uint16_t in sieve4n1). The program adds log P multiplied by 2 and rounded up.
  The sum is at most 2×log(2^128) + 56 (the maximum number of hits) ≈ 233, which never exceeds 255, so the sum can be
  compared directly with the threshold without wraparound (64 elements at a time with AVX-512BW, 32 with AVX2).
- Because the log scale is coarse, the default output (without `-f`) contains more x that the exact test would reject
  than sieve4n1 does (for example, 409 lines instead of the exact 77 for 1e8 values from 1e12). No x is missed.
- Speed (i5-1135G7, 2×10^9 values from 1e15, max_prime = 3733): sieve4n1 -t2 1.03 s → sieve4n1lim -t2 0.95 s (one thread);
  8×10^9 values with 4 threads: 1.28 s → 1.17 s (about 8% faster).
- `bench.sh -L ... 3733` measures the best settings for sieve4n1lim.

### Subtracting sieve (prototype, `make sieve4n1lim_sub`)

With the macro `-DSIEVE_SUBTRACT`, the logs are subtracted instead of added (the default is still addition).

- Each segment starts with two values that depend only on the parity of x (even: ceil(2 log(x^2+1)),
  odd: ceil(2 log((x^2+1)/2)), both plus a bias of 64), so the initial pattern is not copied.
- ceil(2 log P) is subtracted for the prime powers of 37..3733. The pattern primes (5, 5^2, 13, 17, 29) are not subtracted.
- x is a candidate if the remainder is at most 64 + ceil(2 log d + 1) + 1 = 90 (d = 5^2×13×17×29 = 160225).
  No fully factored x is missed.
- From 10^17 up the sieve is about 2 to 4% faster and the number of candidates is the same or smaller; near 10^9 there are
  about 9 times as many candidates (see CHANGELOG). The difference is small, so addition stays the default.

## 10. complete_data: restoring the prime factors of data generated without `-f`

`complete_data` reads the output of sieve4n1 / sieve4n1u / sieve4n1lim run without `-f` (`x:.` / `x/u:.`),
divides x^2+u^2 (u=1 if the line has no u) by the primes up to max_prime and restores the list of prime factors.
It is single-threaded.

```
complete_data threads max_prime
complete_data -h
```

| Argument | Description |
|---|---|
| threads | number of threads used when sieve4n1* was run (1 to 999); `out001.dat` to `outNNN.dat` are read |
| max_prime | largest prime used (101 to 65536); normally the same value as in the sieve4n1* run |

Run it in the directory where sieve4n1* was run.

- If `out000.txt` exists and its last line is not `# exit status: normal end`, it stops with an error
  (the run may have been interrupted). If there is no `out000.txt`, this check is skipped.
- If the max_prime recorded in `out000.txt` differs from the argument, it prints a warning and continues.
- If the input contains data generated with `-f` (`x:p1,p2,...`), it prints the file name and line number and stops with an error.
- If `normal.dat` or `broken.dat` already exists, it stops with an error.

Both output files are sorted in ascending order of x (and of u for the same x).

| File | Contents |
|---|---|
| `normal.dat` | x factored completely by the primes up to max_prime, in the same format as the `-f` output: `x:p1,p2,...,pn.` / `x/u:p1,...,pn.` |
| `broken.dat` | x not factored completely: `rate:file:line:x:p1,p2,...,remaining value.` (`x/u` if the input has u) |

- rate = log(remaining value) / log(x^2+u^2) × 100, rounded to 2 decimal places. The remaining value is the part not divisible by the primes up to max_prime.
- file and line are the input `outNNN.dat` and the line number in it.
- At the end of `broken.dat` and on stdout, lines starting with `#` give the total count, the number and percentage of normal data, and the number and percentage of broken data.

Example (sieve4n1lim uses a coarse log scale and also outputs x that the exact test would reject, so broken data appears):

```
$ sieve4n1lim 2 1e9 1100000000 3733
$ complete_data 2 3733
# complete_data: threads=2 max_prime=3733  (out000.txt: normal end)
# total: 15003
# normal: 13487 (89.90%)
# broken: 1516 (10.10%)
$ head -2 broken.dat
20.10:out001.dat:25:1000144582:5,5,13,17,61,61,3169,3697,4153.
20.30:out001.dat:37:1000279467:2,5,13,13,29,101,181,353,701,4513.
```

## 11. sieve4n1lim_cuda: GPU (CUDA) version of sieve4n1lim

This version runs the sieve of sieve4n1lim (Section 9: max_prime = 3733, u = 1) on an NVIDIA GPU.
It targets the RTX 3080 (Ampere, sm_86) and is **intended for n ≥ 10^17** (it works for any n ≥ 10^9).

The sieve table (uint8_t) does not add logs; it starts from the log of x^2+1 and subtracts.
The default output (`x:.`) is identical to that of **sieve4n1lim_sub**, the CPU version built the same way
(the CPU sieve4n1lim uses addition by default, so its candidate test differs and its output does not match; see 11.8).

### 11.1 Building

The CUDA Toolkit (nvcc) is required. These targets are not part of `make` (all).

```sh
make cuda                           # sieve4n1lim_cuda (for the GPU of this machine) and the reference sieve4n1lim_sub
make cuda CUDA_ARCH=sm_80           # for a given GPU (sm_80 for the A100, sm_86 for the RTX 30 series, sm_89 for the RTX 40 series)
make gpuemu                         # sieve4n1lim_gpuemu (emulates the GPU part on the CPU, for testing without a GPU)
make cuda-add                       # sieve4n1lim_cuda_add (the addition version, for comparison; 11.8)
```

`make cuda GPU_TUNE="-D..."` sets the tuning macros (11.5).
If CUDA_ARCH is not given, nvcc's `-arch=native` builds for the GPU of this machine (sm_86 if there is no GPU).
A program built for another GPU (for example sm_86 on an A100) does not run, so rebuild it after changing the GPU
(`rm -f sieve4n1lim_cuda && make cuda`). Building for the A100 and the comparison test of the sm_80 build on an RTX 3060
have been checked (not yet run on an actual A100).

### 11.2 Usage

```
sieve4n1lim_cuda [-f] threads n m 3733
```

- The arguments, output files (`out000.txt`, `outNNN.dat`) and output format are the same as for sieve4n1lim.
- threads is the number of host threads driving the GPUs. Thread k uses GPU (k-1) mod (number of GPUs) and writes
  `outNNN.dat`. With one GPU, give 1 (or 2).
- With `-f`, the factorization and the exact test (sum of logs > 0.9×log(x^2+1)) run on the host CPU. `-t` is not accepted.
- `out000.txt` shows the GPU name and SM count, the method (`# subtract sieve:`), the tuning macros (`# tune:`),
  the kernel resources (`# kernel:` blocks per SM, registers, local memory) and the speed (`# speed:`).

### 11.3 The candidate test

- Each segment starts with two values that depend only on the parity of x (LOG_SCALE = 2; xh is the last x of the
  segment of 32768 values):
  - even x: ceil(2·log(xh^2+1)) + 64
  - odd x: ceil(2·log((xh^2+1)/2)) + 64 (for odd x, x^2+1 is divisible by 2 exactly once)
- For every prime power P^n (P^n < 2^64) of a prime P in 37..3733 that divides x^2+1, ceil(2·log P) is subtracted.
  The frequent primes 5, 5^2, 13, 17, 29 (first powers) are not subtracted.
- x is output as a candidate if the remainder is **at most 90** (= 64 + ceil(2·log d + 1) + 1, d = 5^2·13·17·29 = 160225).
  If x^2+1 factors completely over the primes up to 3733, only the part made of the pattern primes (at most d) is left,
  so no such x is missed (the subtracted values are rounded up, so the remainder is never above the true value).
- Candidates also include x that do not factor completely; separate them with complete_data (Section 10).
  Near 10^17 there are about 180 candidates per 10^11 values. There are more for smaller n (near 10^9, about 9 times
  as many as sieve4n1lim).
- Value range: the initial value is at most ceil(2·log(2^128)) + 64 = 242 ≤ 255. The bias of 64 absorbs any
  over-subtraction (the rounding error is below 1 per hit, at most 55 hits), so no byte goes below 0.

### 11.4 Method

- A GPU segment (32768 values of x, 32 KB of uint8_t) is kept in shared memory. One CUDA block (512 threads)
  processes up to 64 consecutive segments (2 blocks per SM). Four uint8 values are packed in each 32-bit word.
  For each segment:
  1. Initialization: the parity-dependent initial values (computed on the host for every 32768 values and passed as a
     table) minus the second pattern (ceil(2·log P) of 37, 41, 53 precomputed for each x mod 80401; four copies shifted
     by 0..3 bytes, about 0.45 MB, fit in L2). The P^1 roots of 37, 41, 53 are no longer needed, saving about 0.14
     atomicSub per x.
  2. Roots with P^n < 32768 (550 roots): the host splits the hits of each root into "tasks" of about GPU_TASK_HITS
     (32 by default) hits (every s-th hit starting at the a-th), and gives the heaviest task to the least loaded thread
     (1024 tasks, 2 per thread, at most 51.7 and on average 45.1 hits per segment). Each thread does atomicSub in shared
     memory for its hits (the inner loop is unrolled GPU_SMALL_UNROLL times). The position in the next segment uses
     the per-root constant r = (−32768) mod P^n (computed on the host, kept in registers) and one comparison.
  3. Roots with P^n > 32768 (2504 roots, at most one hit per segment): each thread keeps the next position of its
     roots in registers and checks whether it falls in the segment (a 64-bit division only once per block).
  4. Test and initialization of the next segment: `(v − 91·0x01010101) & ~v & 0x80808080` tells whether a word v has a
     byte of 90 or less; only such words are checked byte by byte, and the candidates are written to the output array.
     The same thread then writes the next segment's initial value into that word, so no synchronization is needed in
     between (2 `__syncthreads` per segment). GPU_FUSE_CHUNK (4 by default) words of the next second pattern are read
     first, so that the L2 latency overlaps the test.
- Each host thread alternates between two work areas, sorting and writing the previous results while the GPU computes.

### 11.5 Tuning macros

Give them as in `make cuda GPU_TUNE="-DGPU_NT=256 -DGPU_KL=10"`. The defaults were the fastest on the RTX 3080.

| Macro | Default | Meaning |
|---|---|---|
| `GPU_SUBTRACT` | 1 | 1 = subtracting sieve, 0 = addition (11.8) |
| `GPU_SUB_BIAS` / `GPU_SUB_MARGIN` | 64 / 1 | bias and test margin of the subtracting sieve (keep them equal to SUB_BIAS / SUB_MARGIN of the CPU version) |
| `GPU_GSEG_BITS` | 15 | segment of 2^n values (12 to 16; 16 gives 1 block per SM) |
| `GPU_NT` | 512 | threads per block |
| `GPU_BLOCKS_PER_SM` | 1 | intended blocks per SM (the actual number is on the `# kernel:` line) |
| `GPU_WAVES` / `GPU_SPB` | 4 / 64 | multiplier of the blocks per launch / segments per block |
| `GPU_KL` | ceil(2560/GPU_NT) | maximum number of large roots per thread |
| `GPU_TASK_HITS` | 32 | size of a small-root task (0 = the older per-warp method with the limit `GPU_MID` = 512) |
| `GPU_SMALL_UNROLL` | 2 | unrolling of the inner loop of a small-root task (1 to 8) |
| `GPU_SCAN_HIBIT` | 1 | filter the test by a per-word expression (required by the subtracting sieve; 0 uses `__vcmpgeu4` in the addition version) |
| `GPU_FUSE_SCAN` / `GPU_FUSE_CHUNK` | 1 / 4 | test and next initialization in one phase / words read ahead (1 to 16) |
| `GPU_PAT2` | 3 | primes in the second pattern (0 to 3 = none, 37, 37·41, 37·41·53) |

### 11.6 Test and measurement scripts

Each script runs in a temporary directory and deletes it, so no `out000.txt` is left.

- `gpu_test.sh [GPU binary [CPU threads]]`: comparison test and speed measurement.
  ```sh
  SPEED=0 ./gpu_test.sh                        # comparison only (7 cases)
  ./gpu_test.sh                                # comparison and speed (10^11 values from 1e12, 1e15, 1e18)
  SPEED=0 ./gpu_test.sh ./sieve4n1lim_gpuemu   # comparison with the emulation (no GPU needed)
  ```
  The CPU reference is chosen to match the GPU build (sieve4n1lim_sub for the subtracting sieve, sieve4n1lim for
  addition; it can also be set with the environment variable CPU_BIN). If the GPU program was built for another GPU
  (`no kernel image is available`), the script stops and shows how to rebuild it.
- `gpu_sub_bench.sh [runs]`: runs addition (sieve4n1lim_cuda_add) and the subtracting sieve (sieve4n1lim_cuda)
  alternately (3 times by default) on 10^11 values from 10^17, 10^18, 10^19 and 2^64−10^11, and shows the sieve times
  and the numbers of candidates.
  ```sh
  make cuda cuda-add && ./gpu_sub_bench.sh
  ```
  CUDA_ARCH is chosen by make from the GPU of this machine. If either program was built for another GPU
  (`no kernel image is available`), the script shows how to rebuild it and stops before measuring.
- `gpu_tune.sh`: builds with different tuning macros and compares the speed (30 to 60 minutes). Stage 1 tries the
  segment size, threads per block and blocks per SM; stage 2 tries GPU_TASK_HITS and others with the fastest of
  stage 1. It shows the results, fastest first, and the `make cuda GPU_TUNE="..."` command for the fastest. Each setting is
  first checked against sieve4n1lim_sub. The values tried are set with environment variables (GSEG_LIST, NT_LIST,
  TASK_LIST, FUSE_LIST, N, M and so on; see the top of the script). `SUB=0 ./gpu_tune.sh` tunes the addition version.
  The limits for the blocks per SM tried in stage 1 come from GPU 0 at startup (threads, shared memory and blocks per SM;
  1536 threads and 100 KB on the RTX 30 series, 2048 threads and 164 KB on the A100). If CUDA_ARCH is not given, it is
  chosen from the compute capability of GPU 0 (also shown in the final `make cuda CUDA_ARCH=... GPU_TUNE="..."`).
  `blocks/SM= regs= local=` on each result line are the kernel resources.
- `gpu_profile.sh [name]`: profiles the kernel with Nsight Compute (`ncu --set full`) and saves `name.txt` (the section
  tables and the top source lines by stall), `name-cuda.csv` and `name-sass.csv` (numbers per source line / SASS
  instruction) and `name.ncu-rep` (`.ncu-repz` with newer ncu; opens in the GUI); the default name is ncu-report.
  The environment variable GPU_TUNE sets the macros; if CUDA_ARCH is not given, it is chosen from the compute capability
  of GPU 0. Reading the performance counters may need administrator rights
  (run with sudo if `ERR_NVGPUCTRPERM` appears).

### 11.7 Speed (RTX 3080)

Sieve time for 10^11 values (`sieve=` in `out000.txt`, gpu_sub_bench.sh, 3 runs):

| Start | Subtracting sieve (default) | Addition | Candidates (subtract / add) |
|---|---|---|---|
| 10^17 | 0.169 to 0.170 s | 0.188 to 0.194 s | 184 / 240 |
| 10^18 | 0.167 to 0.169 s | 0.187 to 0.189 s | 31 / 37 |
| 10^19 | 0.168 to 0.169 s | 0.186 to 0.189 s | 6 / 7 |
| 2^64−10^11 | 0.169 to 0.170 s | 0.186 to 0.188 s | 4 / 7 |

That is about 5.9×10^11 values/s. The CPU sieve4n1lim (8 threads) on the same machine took about 5.6 s per 10^11 values
(about 33 times slower).

The same measurement on an RTX 3060 (28 SMs), with the default settings (also the fastest in gpu_tune.sh; other settings
were within 1%):

| Start | Subtracting sieve (default) | Addition | Candidates (subtract / add) |
|---|---|---|---|
| 10^17 | 0.359 to 0.361 s | 0.409 to 0.425 s | 184 / 240 |
| 10^18 | 0.360 to 0.361 s | 0.409 to 0.410 s | 31 / 37 |
| 10^19 | 0.360 to 0.361 s | 0.410 to 0.411 s | 6 / 7 |
| 2^64−10^11 | 0.360 to 0.361 s | 0.409 to 0.410 s | 4 / 7 |

That is about 2.8×10^11 values/s. The kernel is limited by instruction issue on the SMs (DRAM utilization 0.2%,
L2 hit rate 99.8%), so the speed is roughly proportional to the number of SMs times the clock.

### 11.8 Supplement: the addition version (`GPU_SUBTRACT=0`, sieve4n1lim_cuda_add)

It computes the same as the CPU sieve4n1lim (Section 9, default), and its output is identical to sieve4n1lim.
It differs from the subtracting sieve as follows.

- Initialization: copies the pattern of the sum of the logs of 2, 5^2, 13, 17, 29 precomputed for each x mod 320450
  (four copies shifted by 0..3 bytes, about 1.4 MB) plus the second pattern. 128 − T is also added to each byte
  (T is the threshold below; 0 if T > 128).
- Roots: ceil(2·log P) is added with atomicAdd. The sum is at most about 233 and never exceeds 255.
- Threshold: T = floor(2 × 0.9 × log(lo^2+1)) − 2 (lo is the first x of each segment of 32768 values counted from n),
  made into a table on the host and passed to the GPU (the same computation as sieve4n1lim -t2). x is a candidate if
  the sum is at least T.
- Test: only words whose top bits (`v & 0x80808080`) are set are checked byte by byte for max(T, 128) or more.
  The sum minus T is at most about 77 for x < 2^64, so adding 128 − T never carries into the next byte.
- As 11.7 shows, it is about 10% slower than the subtracting sieve because of reading the first pattern from L2.
- Building and testing: `make cuda-add`, `SPEED=0 ./gpu_test.sh ./sieve4n1lim_cuda_add` (sieve4n1lim is chosen as the
  reference automatically), `SUB=0 ./gpu_tune.sh`.

<!--
Revision history of Section 11 (the GPU version) [ClaudeCode加筆]
(Sieve time for 10^11 values on an RTX 3080 near 1e15. The CPU sieve4n1lim with 8 threads takes about 5.6 s.
See CHANGELOG.md for details.)

- Prototype (measured 2026-12-13): small roots per warp, threshold test with __vcmpgeu4. 0.78 to 0.80 s (about 7 times).
- r2466 (improved version): small roots with P^n >= GPU_MID handled per thread. 0.448 s; 0.412 s with GPU_MID=512.
- r2469 (second improved version): GPU_MID default 512; added the 2^16 segment (GPU_GSEG_BITS=16) and the second pattern
  (37, 41, 53, GPU_PAT2). 0.417 to 0.419 s. The second pattern gave about 2%, the 2^16 segment nothing.
- r2475 (Nsight Compute): stalls were __syncthreads 32% (load imbalance between warps), branch resolution 18%,
  fixed latency 17%, global loads 11%. Added gpu_profile.sh.
- r2478 (third): small-root hits split into tasks (GPU_TASK_HITS=32) and balanced. 0.305 to 0.315 s, fastest 0.287 s.
- r2481 (fourth): next position from the constant (−GSEG) mod P^n (no 32-bit remainder); GPU_BLOCKS_PER_SM default 1.
  0.288 to 0.297 s, fastest 0.276 s.
- r2484 (fifth): values for the next position kept in registers; small-root loop unrolled (GPU_SMALL_UNROLL=2).
  0.211 s, fastest 0.202 s.
- r2487 (sixth): threshold test by the top bit (GPU_SCAN_HIBIT=1). 0.204 s, fastest 0.199 s.
- r2490 (seventh): threshold test and copy of the next pattern in one phase (GPU_FUSE_SCAN=1, GPU_FUSE_CHUNK=4).
  0.193 to 0.194 s, fastest 0.189 s. Registers 63 to 56. Re-measured in r2493: GPU_PAT2=0 0.198 s, 3 0.186 s (kept 3).
- r2498 (2026-12-14): prototype of the subtracting sieve (GPU_SUBTRACT=1). From 10^17 up, 0.167 to 0.170 s against
  0.186 to 0.194 s for addition (about 10% faster). Added gpu_sub_bench.sh.
- r2501 (2026-12-14): the subtracting sieve became the GPU default (the CPU sieve4n1lim still uses addition).
  make cuda also builds sieve4n1lim_sub; added cuda-add; gpu_test.sh chooses the CPU reference; SUB in gpu_tune.sh.
- 2026-12-18: gpu_sub_bench.sh also checks, before measuring, that both programs run on this GPU, and shows how to
  rebuild them when they were built for another GPU.
- 2026-12-18: the Makefile's default CUDA_ARCH is native (sm_86 without a GPU); gpu_test.sh shows how to rebuild
  when the GPU program was built for another GPU.
- 2026-12-18: gpu_profile.sh also chooses CUDA_ARCH from GPU 0.
- 2026-12-18: gpu_tune.sh reads the per-SM limits (threads, shared memory, blocks) from GPU 0 instead of fixed sm_86
  values, and chooses CUDA_ARCH from GPU 0. Added notes on the A100 (sm_80).
- 2026-12-17: gpu_tune.sh on an RTX 3060 (28 SMs). The defaults were the fastest (0.359 s, others within 1%), so
  nothing changed. Added the measurements to 11.7.
- 2026-12-14: rewrote Section 11 for the final version (subtracting sieve), moved addition to a supplement (11.8) and
  the revision history into this comment.
-->

## License

Copyright (C) 2026 MATSUMOTO Ryuji <matsumoto.ryuji959(AT)mail.kyutech.jp>

This program is free software; you can redistribute it and/or modify it under the terms of
the GNU General Public License as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version (SPDX-License-Identifier: GPL-2.0-or-later).

This program is distributed in the hope that it will be useful, but **WITHOUT ANY WARRANTY**;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU General Public License for more details. The full text of the license is in [COPYING](COPYING).

This program was written with the help of Claude Code (Anthropic).
