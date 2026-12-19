\\ -*- gp-script -*-
/*
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  Author: MATSUMOTO Ryuji (matsumoto.ryuji959(AT)mail.kyutech.jp)
  Last updated: 19 Dec 2026 (JST)

  A sample for the file "atan_solve_check.gp" that lists special formulas.

Changelog:
  13 Jan 2015: First public release (maybe)
  03 Nov 2016: The known 4-term formulas seem to have been put in the wrong
               order when sorted by hand, so this was fixed.
  25 Nov 2026: Revised the wording.
  25 Nov 2026: Proofread the text using Claude Code.
  19 Dec 2026: Added the license statement [ClaudeCode]
*/

print("# Best 5 by the largest x among the a(1/x) terms (Joerg Arndt's measure)");

print("# Known 3-term formulas");
atan_solver([18,57,239]);
atan_solver([10,239,515]);
atan_solver([8,57,239]);
atan_solver([8,18,57]);
atan_solver([8,18,239]);

print("# Known 4-term formulas");
/*
Working notes:
gzip -dc atan_table_k4.txt.gz | awk -F'[,\\[\\] ]' '{if($2>30) print $2,$3,$4,$5}' |sort -n -r | head -10
  -> sorted by hand
*/
atan_solver([57,239,682,12943]);
atan_solver([57,68,117,239]);
atan_solver([53,57,239,4443]);
atan_solver([49,57,239,110443]);
atan_solver([43,57,117,239]);
\\atan_solver([43,57,68,239]);

print("# Known 5-term formulas");
/*
Working notes:
gzip -dc atan_table_k5.txt.gz | awk -F'[,\\[\\] ]' '{if($2>100) print $2,$3,$4,$5,$6}' |sort -n -r | head -10
  -> sorted by hand
*/
atan_solver([192,239,515,1068,173932]);
atan_solver([172,239,682,5357,12943]);
atan_solver([114,239,682,12943,740943]);
atan_solver([114,239,268,247057,740943]);
atan_solver([111,239,515,682,12943]);

print("# Known 6-term formulas");
/*
Working notes:
gzip -dc atan_table_k6.txt.gz | awk -F'[,\\[\\] ]' '{if($2>260) print $2,$3,$4,$5,$6,$7}' | sort -n -r | head -10
  -> sorted by hand
*/
atan_solver([577,682,1393,12943,32807,1049433]);
atan_solver([408,682,1393,12943,32807,1049433]);
atan_solver([408,577,682,12943,32807,1049433]);
atan_solver([355,515,682,15140,45807,89193]);
atan_solver([355,515,682,12943,45807,89193]);

print("\n# Formulas K*pi/4 = a(1/x1) + ... with large K");

/*
Working notes:
Note: pluto-mearge-6*.DAT and conv-atan_check.pl are not public.
cat pluto-mearge-6*.DAT | awk -F, '{if($3 >= 36) print $0}' | sort -n -t, -k3 -r > tmp.txt
cat tmp.txt | perl ~/2n1/search/conv-atan_check.pl -s | awk '{print "atan_solver("$1");"}' > tmp2.txt
*/
atan_solver([2,239,4193,4246,39307,390112]);
atan_solver([2,239,2855,58898,110443,4841182]);
atan_solver([2,41,463,4193,39307,390112]);
atan_solver([2,463,4193,4246,39307,390112]);
atan_solver([2,70,4193,4246,39307,390112]);
atan_solver([3,239,4193,4246,39307,390112]);
atan_solver([2,75,4193,4246,39307,390112]);

print("\n# Similar formulas (ones that happened to catch my eye)");

atan_solver([106,4443,11343,110443,595667,4841182]);
atan_solver([107,4443,11343,110443,595667,4841182]);

/* EOF */
