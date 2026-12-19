\\ -*- gp-script -*-
/*
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  Author: MATSUMOTO Ryuji (matsumoto.ryuji959(AT)mail.kyutech.jp)
  Last updated: 19 Dec 2026 (JST)

  Sample (2) for the file "atan_solve_check.gp".

Changelog:
  09 Aug 2026: First version
  25 Nov 2026: Revised the wording.
  25 Nov 2026: Proofread the text using Claude Code.
  19 Dec 2026: Added the license statement [ClaudeCode]
*/

/* Older versions of atan_solve_check.gp do not have atan_solver_V(). Defining
a dummy function lets this file run without errors, but the output differs. */
\\if(type(atan_solver_V) != "t_CLOSURE",atan_solver_V(X)= print("(NOT IMPLEMENTED: atan_solver_V(X))"));

/*
This file explains the formulas with multiple basis vectors that
atan_solver() produces.
*/

print("# Examples of formulas with multiple basis vectors. See the comments in this file for details.");
print("#");
print("## Formulas with a single basis vector:");
print("# Most arctan relations fall into this category.");
atan_solver([2,3]);
atan_solver([2,7]);
atan_solver([3,7]);
atan_solver([5,239]);

print("## Exception output (V). Formula with multiple basis vectors (1):");
print("# For example, adding the 2-term formulas \"pi/4=+2a(1/3)+a(1/7)\" and \"pi/4=+a(1/2)+a(1/3)\" gives");
print("#      pi/2 = +a(1/2)+3a(1/3)+a(1/7)");
print("# Evaluating it with atan_solver([2,3,7]) shows the following two formulas.");
print("# These two formulas are the basis vectors described in the program comments.");
print("# A formula with multiple basis vectors is a combination of two or more formulas.");
print("# It is shown as exception output (V).");

atan_solver([2,3,7]);
/* Example output
  V: 27089, 1, +a(1/2)+a(1/3)+0a(1/7)., [5].
  V: 33006, 0, +a(1/2)-a(1/3)-a(1/7)., [5].
*/

print("## The function atan_solver_V() tries to decompose combined formulas. It works as follows:");
print("#  - Tries combinations of the terms (a(1/2), a(1/3), a(1/7)) and derives formulas.");
print("#    Formulas with K=0 are then removed.");
print("#  - Combined formulas (exception output (V)) are then removed.");
print("#  - No prefix such as V is shown.");
print("#  - Terms whose multiplier k is 0 are not shown as 0a(x).");
print("# As a result, the formula decomposes into three formulas.");
atan_solver_V([2,3,7]);
/* Example output
  27089, 1, +a(1/2)+a(1/3)., [5].
  22526, 1, +2a(1/2)-a(1/7)., [5].
  16396, 1, +2a(1/3)+a(1/7)., [5].
*/

print("## Exception outputs (Vz, Vn):");
print("# Setting the flag flag_expand_vector for atan_solver()");
print("# lets you inspect the structure of the formulas in detail. It behaves as follows:");
print("# It does roughly the same as atan_solver_V(), except that:");
print("#  - Formulas with K=0 are not removed.");
print("#  - Terms whose multiplier k is 0 are also shown.");
print("#  - The states Vz/Vn are added.");
print("#    Vz: some multiplier k of a(x) is 0");
print("#    Vn: all multipliers k of a(x) are nonzero");
print("# As a result, four formulas are shown.");
flag_expand_vector = 1;
atan_solver([2,3,7]);
flag_expand_vector = 0;

/* Example output
  Vz: 27089, 1, +a(1/2)+a(1/3)+0a(1/7)., [5].
  Vn: 33006, 0, +a(1/2)-a(1/3)-a(1/7)., [5].
  Vz: 16396, 1, +0a(1/2)+2a(1/3)+a(1/7)., [5].
  Vz: 22526, 1, +2a(1/2)+0a(1/3)-a(1/7)., [5].
*/
print("#");
print("## Exception output (V). Formula with multiple basis vectors (2):");
print("# Adding the 2-term formulas \"pi/4=+2a(1/3)+a(1/7)\" and \"pi/4=+4a(1/5)-a(1/239)\" gives");
print("#      pi/2 = +2a(1/3)+4a(1/5)+a(1/7)-a(1/239)");
print("# Note the 0a(x) terms in the output: the formula splits cleanly into two.");
atan_solver([3,5,7,239]);
/* Example output
  V: 16396, 1, +2a(1/3)+0a(1/5)+a(1/7)+0a(1/239)., [5,13].
  V: 9256, 1, +0a(1/3)+4a(1/5)+0a(1/7)-a(1/239)., [5,13].
*/

print("## The function atan_solver_V()");
print("# For such a formula, atan_solver_V() does not produce any new formulas.");

atan_solver_V([3,5,7,239]);

/* Example output
  16396, 1, +2a(1/3)+a(1/7)., [5].
  9256, 1, +4a(1/5)-a(1/239)., [13].
*/
/*
Note: A mathematical explanation of formulas with multiple basis
vectors. In short, atan_solver() is a program that solves a homogeneous
system of linear equations.

The solutions of a homogeneous system can be written as follows.

A: a real column vector (basis vector)
X: the column vector of variables
t: a parameter

 X = t * A

For any value of t, X is a solution of the homogeneous system.

If the dimension of the solution space is 2 or more, there are several
basis vectors, and the solutions are written as follows.

B: a real column vector (basis vector)
u: a parameter

 X = t * A + u * B

In this case, for any values of t and u, X is a solution of the
homogeneous system.

In this program, a solution expressed as a linear combination of
several basis vectors like this is called a "formula with multiple
basis vectors".

On the other hand, when there is only one basis vector, as in

 X = t * A

it is called a "formula with a single basis vector". Machin's formula
and Gauss's formula shown in asc_sample_en.gp are formulas with a single
basis vector.
*/

print("#");
print("## Exception output (V). Formula with multiple basis vectors (3):");
print("# It is a combination of two formulas.");
print("# Even a formula with multiple basis vectors can have K!=0 everywhere and all multipliers of a(x) nonzero.");
atan_solver([2,18,57,239]);
/* Example output
  V: 25543, 1, +2a(1/2)-2a(1/18)-2a(1/57)+a(1/239)., [5,13].
  V: 25543, 2, +3a(1/2)+3a(1/18)+a(1/57)-a(1/239)., [5,13].
*/


/*
print("## Exception outputs (Vz, Vn):");
print("# Set the variable flag_expand_vector");
flag_expand_vector = 1;
atan_solver([2,18,57,239]);
flag_expand_vector = 0;
*/
/* Example output
 Vn: 25543, 1, +2a(1/2)-2a(1/18)-2a(1/57)+a(1/239)., [5,13].
 Vn: 25543, 2, +3a(1/2)+3a(1/18)+a(1/57)-a(1/239)., [5,13].
 Vz: 8933, 1, +0a(1/2)+12a(1/18)+8a(1/57)-5a(1/239)., [5,13].
 Vz: 23440, 3, +5a(1/2)+a(1/18)-a(1/57)+0a(1/239)., [5,13].
 Vz: 22695, 5, +8a(1/2)+4a(1/18)+0a(1/57)-a(1/239)., [5,13].
 Vz: 21559, 7, +12a(1/2)+0a(1/18)-4a(1/57)+a(1/239)., [5,13].
*/

print("## Decompose with atan_solver_V(). It decomposes into four formulas.");
atan_solver_V([2,18,57,239]);
/* Example output
  23440, 3, +5a(1/2)+a(1/18)-a(1/57)., [5,13].
  22695, 5, +8a(1/2)+4a(1/18)-a(1/239)., [5,13].
  21559, 7, +12a(1/2)-4a(1/57)+a(1/239)., [5,13].
  8933, 1, +12a(1/18)+8a(1/57)-5a(1/239)., [5,13].
*/
print("#");
print("## Exception output (V). Formula with multiple basis vectors (4):");
print("# It is a combination of three formulas. The number of V lines is the number of combined formulas:");
atan_solver([5,8,18,57,239]);
/* Example output
  V: 19521, 0, +a(1/5)-a(1/8)-a(1/18)-a(1/57)+0a(1/239)., [5,13].
  V: 18775, 0, +a(1/5)-2a(1/8)+a(1/18)+0a(1/57)-a(1/239)., [5,13].
  V: 16673, 1, +3a(1/5)+2a(1/8)-a(1/18)+0a(1/57)+0a(1/239)., [5,13].
*/
/*
print("# Set the variable flag_expand_vector");
flag_expand_vector = 1;
atan_solver([5,8,18,57,239]);
flag_expand_vector = 0;
*/
/*
 Example output
 Vz: 19521, 0, +a(1/5)-a(1/8)-a(1/18)-a(1/57)+0a(1/239)., [5,13].
 Vz: 18775, 0, +a(1/5)-2a(1/8)+a(1/18)+0a(1/57)-a(1/239)., [5,13].
 Vz: 16673, 1, +3a(1/5)+2a(1/8)-a(1/18)+0a(1/57)+0a(1/239)., [5,13].
 Vz: 8933, 1, +0a(1/5)+0a(1/8)+12a(1/18)+8a(1/57)-5a(1/239)., [5,13].
 Vz: 14470, 0, +0a(1/5)+a(1/8)-2a(1/18)-a(1/57)+a(1/239)., [5,13].
 Vz: 12367, 1, +0a(1/5)+5a(1/8)+2a(1/18)+3a(1/57)+0a(1/239)., [5,13].
 Vz: 10486, 1, +0a(1/5)+6a(1/8)+0a(1/18)+2a(1/57)+a(1/239)., [5,13].
 Vz: 11622, 1, +0a(1/5)+8a(1/8)-4a(1/18)+0a(1/57)+3a(1/239)., [5,13].
 Vz: 16086, 0, +a(1/5)+0a(1/8)-3a(1/18)-2a(1/57)+a(1/239)., [5,13].
 Vz: 17640, 0, +2a(1/5)-3a(1/8)+0a(1/18)-a(1/57)-a(1/239)., [5,13].
 Vz: 15538, 1, +2a(1/5)+3a(1/8)+0a(1/18)+a(1/57)+0a(1/239)., [5,13].
 Vz: 9256, 1, +4a(1/5)+0a(1/8)+0a(1/18)+0a(1/57)-a(1/239)., [5,13].
 Vz: 13984, 1, +5a(1/5)+0a(1/8)-3a(1/18)-2a(1/57)+0a(1/239)., [5,13].
*/

print("## Decompose with atan_solver_V(). It decomposes into eight formulas.");
atan_solver_V([5,8,18,57,239]);
/* Example output
  9256, 1, +4a(1/5)-a(1/239)., [13].
  16673, 1, +3a(1/5)+2a(1/8)-a(1/18)., [5,13].
  15538, 1, +2a(1/5)+3a(1/8)+a(1/57)., [5,13].
  13984, 1, +5a(1/5)-3a(1/18)-2a(1/57)., [5,13].
  12367, 1, +5a(1/8)+2a(1/18)+3a(1/57)., [5,13].
  11622, 1, +8a(1/8)-4a(1/18)+3a(1/239)., [5,13].
  10486, 1, +6a(1/8)+2a(1/57)+a(1/239)., [5,13].
  8933, 1, +12a(1/18)+8a(1/57)-5a(1/239)., [5,13].
*/

/* EOF */
