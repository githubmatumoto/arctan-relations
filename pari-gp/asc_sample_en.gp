\\ -*- gp-script -*-
/*
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  Author: MATSUMOTO Ryuji (matsumoto.ryuji959(AT)mail.kyutech.jp)
  Last updated: 19 Dec 2026 (JST)

  Sample (1) for the file "atan_solve_check.gp".

Changelog:
  18 Jan 2015: First public release (maybe)
  09 Jun 2022: Split the file into parts 1 and 2.
  09 Jun 2022: Changed the comment style / added an example of atan_solver_V().
  21 Jul 2026: Fixed a terminology error. Text that says "pseudoprime"
               should say "probable prime".

               The word "pseudo" still appears in the program and in text
               printed by print statements; it has not been changed.

               Note: a pseudoprime is a composite integer that behaves
                     like a prime.
               Note: a probable prime may be either a prime or a composite.

  31 Jul 2026: Changed the order in some places. Added a double-vector example.
  09 Aug 2026: Fixed terminology to use the correct terms for homogeneous
               systems of linear equations.
                 formula with one vector  -> formula with a single basis vector
                 double-vector formula    -> formula with multiple basis vectors
                 double-vector solution   -> solution with multiple basis vectors
  25 Nov 2026: Revised the wording.
  25 Nov 2026: Proofread the text using Claude Code.
  19 Dec 2026: Added the license statement [ClaudeCode]
*/
/*
This file explains the functions atan_solver() and atan_check().

1. The function atan_solver() finds the coefficients k of an arctan
relation.

For example, in the formula

K * pi/4 = k1 * arctan(1/x1) + k2 * arctan(1/x2) + k3 * arctan(1/x3).

given x1, x2, x3, it computes K, k1, k2, k3.

Pass the list of x as the first argument.

   atan_solver([list of x])

Let us use a known formula as an example. Gauss's formula

	 1 * pi/4 = +12arctan(1/18)+8arctan(1/57)-5arctan(1/239).

has
	 K=1,
	 x1=18, x2=57, x3=239,
	 k1=12, k2=8, k3=-5

Calling the function as "atan_solver([x1,x2,x3]);" computes
K, k1, k2, k3.

Start PARI/GP from the command line, type "atan_solver([18,57,239]);" and
press Enter. The formula is found and the result is shown as follows.

  --
  $ gp -q atan_solve_check.gp
  ? atan_solver([18,57,239]);
  8933, 1, +12a(1/18)+8a(1/57)-5a(1/239)., [5,13].
  --

For details of the output format, see atan_table.html. In short:

  - "8933" is an evaluation value that rates the formula; smaller is
    better.

  - "1" is the value of K.

  - a(x) means arctan(x).
    "+12a(1/18)+8a(1/57)-5a(1/239)" is Gauss's formula itself.

  - "[5,13]" are the prime factors of x1^2+1, x2^2+1, x3^2+1, excluding 2.
    They are used internally to derive the formula.

If an arctan argument is not the reciprocal of an integer, enter its
reciprocal as x.
For example, for

	   pi/4 = +5arctan(29/278)+7arctan(3/79).

the reciprocal of 29/278 is 278/29 and the reciprocal of 3/79 is 79/3,
so entering the following finds the formula.

  ---
  ? atan_solver([278/29,79/3]);
  8613, 1, +5a(29/278)+7a(3/79)., [5].
  ---

To quit PARI/GP, type "quit".

  ---
  ? quit
  ---

Note: If the list of x is not in ascending order, sort it with vecsort().

   atan_solver(vecsort([list of x]))

2. Checking known formulas

The function atan_check() checks a known formula. Note that formulas
with multiple basis vectors are also recognized as correct.

Again, Gauss's formula

	 1 * pi/4 = +12arctan(1/18)+8arctan(1/57)-5arctan(1/239).

has
	 K=1,
	 x1 = 18, x2 = 57, x3 = 239,
	 k1=12, k2=8, k3=-5

Calling the function as "atan_check([x1,x2,x3],[k1,k2,k3]);" checks
whether the formula is correct.

   ---
   $ gp -q atan_solve_check.gp
   ? atan_check([18,57,239],[12,8,-5])
   8933, 1, +12a(1/18)+8a(1/57)-5a(1/239).
   ---

Next, let us enter an invalid formula. "NG" is shown.

   ---
   ? atan_check([3,4,5],[6,7,8]) (entering an invalid formula)
   NG: 25938, 6.6520634890039804147246471621809574857, +6a(1/3)+7a(1/4)+8a(1/5).
   ---

3. Samples

This file can also be run as a sample. Running it from the command line
as shown below prints various examples.

   $ echo | gp -q atan_solve_check.gp asc_sample_en.gp

asc_sample_V_en.gp is provided as another sample. It explains formulas
with multiple basis vectors in detail.

That's all.

*/
print("# Examples for atan_solve_check.gp. See the comments in this file for details.");
print("#");
print("## 1. Samples of the function atan_solver()");
print("# Normal output, formulas with a single basis vector:");

print("# Machin's formula (2 terms)");
atan_solver([5,239]);

print("# Gauss's formula (3 terms)");
atan_solver([18,57,239]);

print("# Euler's formula (the arctan arguments are not reciprocals of integers)");
atan_solver([7,79/3]);

print("## Normal output, a formula with K=0. The formula is valid but cannot be used to compute pi.");
atan_solver([4,8,268]);

print("#");
print("## There are three kinds of exception output: Z, z and V.");

print("## Exception output (Z). Both k1 and k2 are zero.");
atan_solver([8,18]);
atan_solver([8,18/5]);

print("## Exception output (z). Some coefficient k is zero.");
atan_solver([5,122,229,239,1252,246303]);

print("## Exception output (V). A formula with multiple basis vectors.");
print("# It is a combination of two formulas. For detailed examples see asc_sample_V_en.gp.");
atan_solver([2,3,7]);

print("## Deriving a formula internally factors x^2+1, but huge integers");
print("# take a long time to factor, so probable primes are used.");
print("# A formula that produces a probable prime. [pseudo] is shown in the prime list.");
/*
Depending on the PARI/GP environment, a probable prime may not be produced.
 If one is produced, the list becomes [pseudo,5,13,45697,229390615835449].
 */
atan_solver([5,478,54608406,229390561227043]);
print("# Changing the flag flag_tenuki_factor makes it try to factor completely,");
print("# but this takes a long time, so it is not recommended for regular use.");

/* Assigning 0 to the following variable tells the program not to use
the shortcut factorization. However, factorization can take a very long
time, so PARI/GP's factor() may give up. In that case a probable prime
is used. */
flag_tenuki_factor=0;
atan_solver([5,478,54608406,229390561227043]);
flag_tenuki_factor=1; \\ Restore the default.

print("#");
print("## 2. Samples of the function atan_check()");
print("# Normal output");
atan_check([5,239],[4, -1]);
atan_check([7,79/3],[5,2]);

print("## Normal output, a formula with K=0. The formula is valid but cannot be used to compute pi.");
print("# It can be used as a seed for chain searches.");
atan_check([4,8,268],[1,-2,1]);

print("## A formula with multiple basis vectors. It is judged as correct.");
atan_check([2,3,7],[1,3,1]);

print("## Invalid formula (NG). K is not an integer.");
atan_check([10,20],[1,2]);

print("## Invalid formula (z). Some coefficient k is zero.");
atan_check([5,122,229,239,1252,246303],[4,0,0,-1,0,0]);

\\ The next statement must stay on one line, or it causes an error.
if(type(atan_solve_check_version) == "t_INT", if(atan_solve_check_version >= 20260804,print("## For a formula equivalent to atan(1), the evaluation value should be infinite, but for implementation reasons it is 1 billion."); atan_check([1],[1])));

\\ 18 Jan 2015: For debugging. A formula that uses the alternative strategy atan_check_aux_stoermers_sign().
print("## Huge formulas use a different strategy internally.");
atan_check([102047057,105518629,115811807,125329147,136899993,169937257,186695067,193788912,244653118,480808760,1012047353,2189376182,2701984943,5475957057,14033378718,18986886768,135847056818],[-1241486,-8344351,40320881,8962741,44583807,-11927108,7320135,26873030,-17001145,38017226,-9138958,38363716,28133524,-28603810,1901307,4384279,-2341271]);

/* EOF */
