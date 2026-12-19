# atan_solver: a PARI/GP program that computes and checks the coefficients of arctan formulas for pi

by MATSUMOTO Ryuji

First written: December 18, 2026 (JST)<BR>
Last updated: December 18, 2026 (JST)

<!-- [ClaudeCode加筆] This file was written by Claude Code as a translation of README.md. -->

This is a PARI/GP program for arctan formulas for pi (Machin-like formulas). It can

- compute the coefficients from a list of the x in arctan(1/x), when a formula exists (`atan_solver()`)
- check whether a known formula (a list of x and a list of coefficients) is correct (`atan_check()`)

It is the core of the method that searches for formulas using common primes as markers (Størmer's method),
and it is also called by AtanList, a separately distributed search program ([AtanList](../search/README_en.md)).

For an overview of arctan formulas and the search methods, see the [README in the parent directory](../README.md) (Japanese).

Japanese version: [README.md](README.md)

## Files

| File | Contents |
|---|---|
| `atan_solve_check.gp` | The program itself |
| `asc_sample.gp` | Sample (1). How to use `atan_solver()` and `atan_check()`, and the kinds of output |
| `asc_sample_V.gp` | Sample (2). Formulas with multiple basis vectors and `atan_solver_V()` |
| `asc_special1.gp` | Special formulas: the best 10 / worst 10 three-term formulas by evaluation value n, and so on |
| `asc_special2.gp` | Special formulas: formulas with large x, formulas with large K, and so on |
| `asc_k234.gp` | Many known two-, three- and four-term formulas passed to `atan_solver()` (about 5000 lines) |
| `asc_*_en.gp` | English versions of the samples above (except `asc_k234.gp`) |
| `COPYING` | Full text of the license (GPL v2) |

## Requirements

- PARI/GP 2.11 or later (2.17 is assumed)

On Ubuntu 26.04 it can be installed with:

```sh
sudo apt update
sudo apt install pari-gp
```

## Usage

### Interactive use

```
$ gp -q atan_solve_check.gp
? atan_solver([18,57,239]);
8933, 1, +12a(1/18)+8a(1/57)-5a(1/239)., [5,13].
? atan_check([18,57,239],[12,8,-5]);
8933, 1, +12a(1/18)+8a(1/57)-5a(1/239).
? quit
```

### Running the samples

```sh
echo | gp -q atan_solve_check.gp asc_sample_en.gp
echo | gp -q atan_solve_check.gp asc_sample_V_en.gp
echo | gp -q atan_solve_check.gp asc_special1_en.gp
echo | gp -q atan_solve_check.gp asc_special2_en.gp
echo | gp -q atan_solve_check.gp asc_k234.gp
```

The `echo |` makes gp exit after it finishes running the sample.

## Function atan_solver(X): computing the coefficients

For a formula

```
K * pi/4 = k1*arctan(1/x1) + k2*arctan(1/x2) + ... + kn*arctan(1/xn)
```

give the list of x, `X = [x1, x2, ..., xn]`, and the function computes and prints K and k1, ..., kn.

For example, Gauss's formula

```
pi/4 = 12arctan(1/18) + 8arctan(1/57) - 5arctan(1/239)
```

is found with `atan_solver([18,57,239])`.

- **For a term of the form arctan(u/x)**, give its reciprocal x/u. For example, Euler's formula
  `pi/4 = 5arctan(1/7) + 2arctan(3/79)` is `atan_solver([7,79/3])`.
  Fractions must be in lowest terms, with x > u > 0.
- If the list of x is not in ascending order, insert `vecsort`, as in `atan_solver(vecsort([...]))`.
- The return value is the number of formulas printed. For the same X it depends on `flag_zero` (see below).

### Output format

```
8933, 1, +12a(1/18)+8a(1/57)-5a(1/239)., [5,13].
```

| Field | Example | Meaning |
|---|---|---|
| Evaluation value n | `8933` | Rates the formula. The smaller it is, the better suited the formula is for computing pi (see below) |
| K | `1` | How many times pi/4 the formula equals |
| Formula | `+12a(1/18)+8a(1/57)-5a(1/239)` | `a(x)` means arctan(x) |
| Prime list | `[5,13]` | Prime factors that appear in x^2+1 (or x^2+u^2), excluding 2. These are used in the internal computation |

#### Evaluation value n

The format is selected with `flag_logsum`.

- `flag_logsum=0` (default): `round(log(10) * 5000 * Σ 1/log(xi))`. An estimate of the total number of Taylor series terms needed to compute 10000 digits of pi.
- `flag_logsum=1`: `Σ 1/log(xi)` (natural logarithm), printed as a decimal.

In both cases, terms whose coefficient k is zero are left out. A formula that contains arctan(1) should have an infinite value, but for implementation reasons `1000000000` is printed.

#### Exception output

A marker may be printed at the start of an output line.

| Marker | Meaning | Example |
|---|---|---|
| (none) | Normal output: a formula with a single basis vector. This includes formulas with K=0 (valid, but they cannot be used to compute pi) | `atan_solver([4,8,268])` |
| `Z` | All coefficients k are zero: no formula was found | `atan_solver([8,18])` |
| `z` | Some coefficients k are zero | `atan_solver([5,122,229,239,1252,246303])` |
| `V` | A formula with multiple basis vectors. There are several solutions, and each basis vector is printed on its own line | `atan_solver([2,3,7])` |
| `Vz`, `Vn` | A formula with multiple basis vectors when `flag_expand_vector=1`. `Vz` has a zero coefficient; `Vn` does not | |

A formula with multiple basis vectors is a combination of several formulas. For example, adding
`pi/4 = a(1/2)+a(1/3)` and `pi/4 = 2a(1/3)+a(1/7)` gives `pi/2 = a(1/2)+3a(1/3)+a(1/7)`.

```
? atan_solver([2,3,7]);
V: 27089, 1, +a(1/2)+a(1/3)+0a(1/7)., [5].
V: 33006, 0, +a(1/2)-a(1/3)-a(1/7)., [5].
```

See `asc_sample_V_en.gp` for details.

## Function atan_check(X, K): checking a known formula

Give a list of x, `X`, and a list of coefficients, `K`, to check whether they form a correct arctan formula.

```
? atan_check([18,57,239],[12,8,-5]);
8933, 1, +12a(1/18)+8a(1/57)-5a(1/239).
? atan_check([10,20],[1,2]);
NG: 8843, 0.25412007977162527951294601789337837369, +a(1/10)+2a(1/20).
```

- The return value is 0 for a correct formula and 1 for an incorrect one.
- An incorrect formula is prefixed with `NG:`. A formula with a zero coefficient is prefixed with `z:` and returns 1.
- Formulas with multiple basis vectors are also judged as correct.

## Other functions

| Function | Description |
|---|---|
| `atan_solver_V(X, {flag=4})` | Splits a formula with multiple basis vectors. Calls `atan_solver()` on every subset of X with two or more terms. It tries every combination, so it is slow when there are many terms |
| `atan_solver0(X, {P=[]})` | The engine of `atan_solver()` when `flag_atan_solver_alg=0`. Giving the prime list P skips the factorization |
| `atan_solver1(X)` | The engine of `atan_solver()` when `flag_atan_solver_alg=1`. Factors Gaussian integers with PARI/GP's `factor()` |
| `atan_solver0_hint(X, HintP)` | When a probable prime (see below) appears, give it in HintP to try a complete factorization. This may take a long time |
| `atan_solver2(X, P, S)` | An interface for use after conversion to C with gp2c. The signed coefficient matrix is given as the vector S |

## Control variables

Change them by assigning a value in gp after loading `atan_solve_check.gp`.

| Variable | Default | Description |
|---|---|---|
| `flag_zero` | 0 | What `atan_solver()` prints. 0: everything / 1: all but `Z` / 2: all but `Z`, `V`, `Vz`, `Vn` / 3: normal output only / 4: normal output with K≠0 only |
| `flag_expand_vector` | 0 | Set to 1 to expand formulas with multiple basis vectors (`Vz`, `Vn`) |
| `flag_logsum` | 0 | Format of the evaluation value n (see above) |
| `flag_atan_solver_alg` | 0 | 0: the author's own extension of Størmer's method (`atan_solver0`) / 1: factorization of Gaussian integers (`atan_solver1`) |
| `flag_tenuki_factor` | 1 | 1: stop factoring large numbers partway ("tenuki", i.e. shortcut, factorization). 0: factor completely (very slow) |
| `Normal_factor_limit` | 10^12 | Threshold above which the shortcut factorization is used |
| `Factor_Arg2_lim` | 500000 | Upper bound of the primes tried, passed as the second argument of `factor()` in the shortcut factorization |
| `flag_print_plist` | 1 | Set to 0 to hide the prime list |
| `flag_HideZeroTerms` | 0 | Set to 1 to hide terms with a zero coefficient, `0a(x)` |

The program version is in the variable `atan_solve_check_version`.

## Outline of the algorithm

1. **Collecting primes** (`collect_prime()`)<BR>
   For each x (x and u for arctan(u/x)), factor x^2+u^2 and collect the odd primes that appear.
   Every odd prime factor of an integer of the form x^2+1 is a prime of the form 4n+1.
2. **Building the coefficient matrix** (`atan_solver0_sign()`)<BR>
   Build a matrix M whose rows are the primes p and whose columns are the x. Each entry is the number of times
   p divides x^2+u^2, and its sign depends on which of π and π̄ in p = ππ̄ divides the Gaussian integer x+ui.
   `atan_solver0` uses the author's own extension of Størmer's method to formulas that are not reciprocals of integers (u≠1):
   for two terms sharing the same p, it checks whether xj*ui ± xi*uj is divisible by p to decide the sign.
   `atan_solver1` decides the sign by factoring x+ui as a Gaussian integer with PARI/GP's `factor()`.
3. **Computing the coefficients** (`atan_solver_aux()`)<BR>
   Find a basis of the integer solutions of the homogeneous linear system M・k = 0 with `matkerint()`.
   One basis vector means a formula with a single basis vector; two or more mean a formula with multiple basis vectors.
4. **Computing K and printing** (`atan_solver_print()`)<BR>
   Evaluate Σ ki*arctan(ui/xi) numerically with PARI/GP's built-in `atan()` and divide by pi/4 to get K.
   If K is not an integer, `BUG:` is printed (this would be a mathematical error; please report it to the author).

`atan_check()` computes the product of (x - ui) raised to the k-th powers as a complex number and checks whether
its argument is K times pi/4. For formulas whose numbers would become too large (Σ |ki|*log10(xi) > 10000),
it instead multiplies the coefficient matrix M from step 2 by K and checks whether the result is zero.

References:
- http://www.jjj.de/arctan/arctanpage.html
- http://cm.hit-u.ac.jp/~kobayashi/topics/arctan.pdf (Japanese)
- http://mathworld.wolfram.com/Machin-LikeFormulas.html
- https://www.pluto.ai.kyutech.ac.jp/~matumoto/dvi/pi.pdf (page 33, Japanese)

## Notes

### Probable primes

For very large x, factoring x^2+1 takes a long time. By default (`flag_tenuki_factor=1`), a number that is
not divisible by any prime up to `Factor_Arg2_lim` is treated as a prime (a probable prime).
In that case `pseudo` is printed at the start of the prime list.

```
? atan_solver([5,478,54608406,229390561227043]);
10014, 1, +4a(1/5)-2a(1/478)+a(1/54608406)+a(1/229390561227043)., [pseudo,5,13,45697,229390615835449].
```

(Whether a probable prime appears may depend on the PARI/GP environment.)

With probable primes, the coefficients may occasionally be wrong (especially when judging formulas with multiple
basis vectors). For a rigorous check, set `flag_tenuki_factor=0` or use `atan_solver0_hint()`.
Either may take a very long time.

The word `pseudo` in the program and its output does not mean "pseudoprime"; it means "probable prime".

### Checking the author's own algorithm

`flag_atan_solver_alg=0` (the default) includes the author's own extension. To verify it, check that
`flag_atan_solver_alg=1` gives the same results.

### Execution speed (Linux)

During a long run, if `top` shows gp using 90% CPU or less, gp may be spending time writing files to its
working directory /tmp. Moving the working directory to a RAM disk may help.

```sh
export GPTMPDIR=/dev/shm
```

## License

Copyright (C) 2026 MATSUMOTO Ryuji <matsumoto.ryuji959(AT)mail.kyutech.jp>

This program is free software; you can redistribute it and/or modify it under the terms of
the GNU General Public License as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version (SPDX-License-Identifier: GPL-2.0-or-later).

This program is distributed in the hope that it will be useful, but **WITHOUT ANY WARRANTY**;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU General Public License for more details. The full text of the license is in
[COPYING](COPYING).
