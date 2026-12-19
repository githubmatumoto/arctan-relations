/*
 * sieve4n1lim_gpu.h -- sieve4n1lim の GPU (CUDA) 版: ホスト側と GPU 側の間の定義
 *
 * last updated : 2026年12月14日 (JST)
 * 記入者 : [ClaudeCode加筆] (新規作成)
 *
 * Copyright (C) 2026  松元隆二 (MATSUMOTO Ryuji)
 *                     <matsumoto.ryuji959(AT)mail.kyutech.jp>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ---------------------------------------------------------------------
 * 構成 [ClaudeCode加筆]
 *  sieve4n1lim_cuda.c     ホスト側 (引数、根とパターンの作成、スレッド、ログ、出力、-f の分解)
 *  sieve4n1lim_gpu.cu     GPU 側 (CUDA) の実装 → sieve4n1lim_cuda
 *  sieve4n1lim_gpu_emu.c  GPU 側を CPU で模擬する実装 (GPU の無い環境での動作確認用)
 *                         → sieve4n1lim_gpuemu
 *  sieve4n1lim_kernel.h   カーネル本体 (CUDA と模擬版で共通のソース)
 *
 * GPU の区間 (GSEG 個の x、uint8_t) を共有メモリに置き、
 *   1. 初期値パターン (2,5^2,13,17,29) のコピー。第2のパターン (37,41,53。GPU_PAT2) も同時に足す
 *      (2026-12-13 改良版2 [ClaudeCode加筆])
 *   2. P^n < GSEG の根: ホストで各根の当たりを「約 GPU_TASK_HITS 回の仕事」に分け、ブロックの
 *      スレッドに均等に割り当てて atomicAdd で加算 (改良版3 [ClaudeCode加筆] 2026-12-13)。
 *      GPU_TASK_HITS=0 なら改良版の方式 (P^n < GPU_MID は1つの warp が1つの根を、P^n >= GPU_MID は
 *      1つのスレッドが1つの根を受け持つ)
 *   3. P^n > GSEG の根 (区間に高々1回当たる): 各スレッドが担当の根の次の位置をレジスタに持つ
 *   4. 閾値 T8 以上の x を出力用の配列に書く
 * を区間ごとに繰り返す。1つの CUDA ブロックが連続した区間 (最大 GPU_SPB 個) を順に処理する。
 * 閾値 T8 は CPU 版 sieve4n1lim (-t2) と同じく、n から数えた 32768 個ごとの区間の先頭の x で
 * 計算する (ホストで計算して渡す) ため、既定の出力 (x:.) は sieve4n1lim と一致する。
 * ---------------------------------------------------------------------
 */
#ifndef SIEVE4N1LIM_GPU_H
#define SIEVE4N1LIM_GPU_H

#include <stddef.h>
#include <stdint.h>

/*
 * GPU の区間の大きさ 2^GPU_GSEG_BITS (12..16)。uint8 で 2^15 なら 32KB [ClaudeCode加筆]
 * 16 (64KB) は 2026-12-13 改良版2 で追加。閾値は 32768 (= CPU 版の SEG2_SIZE) 個ごとに変わるので、
 * 区間 2^16 では区間の前半と後半で別の閾値を使う。
 */
#ifndef GPU_GSEG_BITS
#define GPU_GSEG_BITS 15
#endif
#if GPU_GSEG_BITS < 12 || GPU_GSEG_BITS > 16
#error "GPU_GSEG_BITS must be 12..16"
#endif
#define GPU_GSEG (1u << GPU_GSEG_BITS)
#define GPU_CPU_SEG_BITS 15       /* 閾値の区間 2^15 (sieve4n1lim -t2 の SEG2_SIZE) [ClaudeCode加筆] */
/*
 * 第2の初期値パターンの素数の個数 (0..3) [ClaudeCode加筆] (2026-12-13 改良版2)
 * 37, 41, 53 の先頭 GPU_PAT2 個の P^1 を、根の代わりにパターン (周期 37*41*53 = 80401) で扱う。
 * x 1個あたりの atomicAdd が 2/37+2/41+2/53 ≈ 0.14 回減る。0 なら使わない。
 */
#ifndef GPU_PAT2
#define GPU_PAT2 3
#endif
#if GPU_PAT2 < 0 || GPU_PAT2 > 3
#error "GPU_PAT2 must be 0..3"
#endif

/* 1ブロックのスレッド数 (32 の倍数) [ClaudeCode加筆] */
#ifndef GPU_NT
#define GPU_NT 512
#endif
/*
 * 1 SM に同時に置くブロック数の目安 (__launch_bounds__ の最小ブロック数と、1回の起動のブロック数に使う) [ClaudeCode加筆]
 * 実際に同時に動くブロック数はレジスタと共有メモリで決まり、out000.txt の "# kernel: active blocks/SM" に出る。
 * 既定は 1 (2026-12-13 改良版4)。RTX 3080 の測定 (r2469, r2478) で 2 より約 3% 速かった
 * (どちらも実際は 2 ブロック/SM。レジスタの割り当てと1回の起動のブロック数が変わる)。
 */
#ifndef GPU_BLOCKS_PER_SM
#define GPU_BLOCKS_PER_SM 1
#endif
/* 1回の起動のブロック数 = SM数 × GPU_BLOCKS_PER_SM × GPU_WAVES [ClaudeCode加筆] */
#ifndef GPU_WAVES
#define GPU_WAVES 4
#endif
/* 1ブロックが処理する区間の個数の上限 [ClaudeCode加筆] */
#ifndef GPU_SPB
#define GPU_SPB 64
#endif
/*
 * 1スレッドが受け持つ大きい根 (P^n > GSEG) の個数の上限 (レジスタに置く) [ClaudeCode加筆]
 * 大きい根の個数は GPU_GSEG_BITS=12..15 で 2504..2534 なので、既定は ceil(2560/GPU_NT)。
 */
#define GPU_NLARGE_MAX 2560
#ifndef GPU_KL
#define GPU_KL ((GPU_NLARGE_MAX + GPU_NT - 1) / GPU_NT)
#endif
/* 小さい根 (P^n < GSEG) の個数の上限 (共有メモリに次の位置を置く。実際は 526..556 個) [ClaudeCode加筆] */
#ifndef GPU_MAX_SMALL
#define GPU_MAX_SMALL 576
#endif
/*
 * 小さい根の受け持ち方の境目 [ClaudeCode加筆] (2026-12-13 改良版)
 * P^n < GPU_MID: 1つの warp (32 スレッド) が1つの根を受け持つ (当たりが多い根)。
 * P^n >= GPU_MID: 1つのスレッドが1つの根を受け持つ (区間あたりの当たりが GSEG/GPU_MID 回以下で、
 *                 warp で受け持つと多くの lane が空回りするため)。
 * 0 なら全てスレッド単位、GPU_GSEG 以上なら全て warp 単位 (試作版と同じ)。
 */
#ifndef GPU_MID
#define GPU_MID 512               /* RTX 3080 の測定で最速 (2026-12-13。1024 より約 4% 速い) */
#endif
/*
 * 小さい根の仕事の大きさ (区間あたりの当たりの回数の目安) [ClaudeCode加筆] (2026-12-13 改良版3)
 * 当たりが h 回の根を s = ceil(h / GPU_TASK_HITS) 個の仕事 (根の a 番目から s 個おきの当たり、
 * a = 0..s-1) に分け、ホストで重い仕事から順に負荷の最も軽いスレッドへ割り当てる。
 * Nsight Compute の測定 (2026-12-13) で、改良版の方式は warp の間の負荷の偏り (最大 103 回、
 * 平均 50 回) による __syncthreads の待ちが 32% を占めたため。0 なら改良版の方式 (GPU_MID)。
 */
#ifndef GPU_TASK_HITS
#define GPU_TASK_HITS 32
#endif
/*
 * 小さい根の仕事の内側のループを何回分ずつ展開するか (1, 2, 4 など) [ClaudeCode加筆] (2026-12-13 改良版5)
 * 当たり1回あたり約 7 命令のうち分岐とループの判定の待ちが目立つため、U 回分の atomicAdd を
 * 1回の判定で行い、残りを1回ずつ行う。1 なら改良版4 と同じ。
 */
#ifndef GPU_SMALL_UNROLL
#define GPU_SMALL_UNROLL 2
#endif
/*
 * 閾値の判定の方式 [ClaudeCode加筆] (2026-12-13 改良版6)
 * 1: パターンのコピーで各バイトに b = 128 - T (T > 128 なら 0) を足しておき、語の最上位ビット
 *    (w & 0x80808080) で判定する。最上位ビットが立った語だけ、バイトごとに max(T,128) 以上かを調べる。
 *    和 - T は最大約 76 (sieve4n1lim_kernel.h の説明) なので、和 + b < 256 でバイトの間の桁上がりは起きない。
 * 0: 改良版5 までの方式 (__vcmpgeu4。sm_86 では複数の命令になる)。
 */
#ifndef GPU_SCAN_HIBIT
#define GPU_SCAN_HIBIT 1
#endif
/*
 * 閾値の判定と次の区間のパターンのコピーを1つのループで行う [ClaudeCode加筆] (2026-12-13 改良版7)
 * スレッド tid が判定する語と、次の区間のパターンを書く語は同じ w = tid + k*GPU_NT なので、
 * 間に __syncthreads は要らない。GPU_FUSE_CHUNK 語分のパターンを先に読み (L2 の待ち)、その間に
 * 共有メモリの語を判定してからパターンを書く。区間あたりの __syncthreads は 3 回から 2 回になる。
 * 0 なら改良版6 と同じ。GPU_SCAN_HIBIT=1 が必要。
 */
#ifndef GPU_FUSE_SCAN
#define GPU_FUSE_SCAN 1
#endif
#ifndef GPU_FUSE_CHUNK
#define GPU_FUSE_CHUNK 4
#endif
#if GPU_FUSE_SCAN && !GPU_SCAN_HIBIT
#error "GPU_FUSE_SCAN=1 requires GPU_SCAN_HIBIT=1"
#endif
#if GPU_FUSE_CHUNK < 1 || GPU_FUSE_CHUNK > 16
#error "GPU_FUSE_CHUNK must be 1..16"
#endif
#if GPU_SMALL_UNROLL < 1 || GPU_SMALL_UNROLL > 8
#error "GPU_SMALL_UNROLL must be 1..8"
#endif
/*
 * フルイを引いていく実装 [ClaudeCode加筆] (2026-12-14。sieve4n1.c の -DSIEVE_SUBTRACT と同じ。GPU 版の既定)
 * 1: 区間の初期値を x の偶奇で決まる2周期の値 (32768 個ごとにホストで計算。バイアス GPU_SUB_BIAS 込み)
 *    から第2のパターン (37,41,53) を引いたものにし (第1のパターン 2,5^2,13,17,29 のコピーをやめる)、
 *    各根で ceil(2 log P) を atomicSub で引く。残りが sub_th (= バイアス + ceil(2 log d + 1) + GPU_SUB_MARGIN、
 *    d = 5^2*13*17*29) 以下なら候補。出力は sieve4n1lim を -DSIEVE_SUBTRACT で作ったものと一致する。
 *    閾値の表 (T8) は 32768 個ごとに2バイト (偶数の x の初期値、奇数の x の初期値) になる。
 *    判定は「語の中に sub_th 以下のバイトがあるか」を (v - (sub_th+1)*0x01010101) & ~v & 0x80808080 で調べる
 *    (sub_th+1 <= 128 なら正確。バイトの間の借りは、より下位に該当するバイトがある場合だけ起きる)。
 * 0: 加算 (2026-12-13 改良版7 までの方式。出力は sieve4n1lim と一致)。
 * RTX 3080 の測定 (r2498) で、10^17 以上の各範囲で 1 が約 10% 速く (0.187s → 0.169s、各 10^11 個)、候補も少ないため、
 * GPU 版のみ既定を 1 にした (CPU 版 sieve4n1lim の既定は加算のまま)。
 */
#ifndef GPU_SUBTRACT
#define GPU_SUBTRACT 1
#endif
#ifndef GPU_SUB_BIAS
#define GPU_SUB_BIAS 64           /* 引き過ぎによる折り返しの防止 (sieve4n1.c の SUB_BIAS と同じ) */
#endif
#ifndef GPU_SUB_MARGIN
#define GPU_SUB_MARGIN 1          /* sieve4n1.c の SUB_MARGIN と同じ */
#endif
#if GPU_SUBTRACT && !GPU_SCAN_HIBIT
#error "GPU_SUBTRACT=1 requires GPU_SCAN_HIBIT=1"
#endif
/* 閾値の表の 32768 個ごとのバイト数 [ClaudeCode加筆] */
#define GPU_T8_PER_SEG (GPU_SUBTRACT ? 2u : 1u)
/* 1ブロックの共有メモリ (動的に確保): 区間 + 小さい根の位置2組 [ClaudeCode加筆] */
#define GPU_SMEM_BYTES (GPU_GSEG + 2u * GPU_MAX_SMALL * 2u)

#ifdef __cplusplus
extern "C" {
#endif

/* GPU に渡す表 (ホストのメモリ) [ClaudeCode加筆] */
struct gpu_tables {
    /*
     * 初期値パターンを 0..3 バイトずらした4組 (語単位で読むため)。組 k の語 j のバイト b は
     * pattern[(4j + b + k) mod period]。1組 pat_words 語 (= (period + GPU_GSEG + 8)/4) [ClaudeCode加筆]
     */
    const uint32_t *pat4;
    uint32_t pat_words;
    uint32_t period;          /* パターンの周期 2*5^2*13*17*29 = 320450 */
    const uint32_t *pat2_4;   /* 第2のパターン (37,41,53。GPU_PAT2=0 なら全て 0) の4組 [ClaudeCode加筆] */
    uint32_t pat2_words;
    uint32_t period2;         /* 第2のパターンの周期 (37*41*53 = 80401。GPU_PAT2=0 なら 1) */
    const uint32_t *sm_m;     /* 小さい根の P^n (< GPU_GSEG) */
    const uint32_t *sm_t;     /* 小さい根の解 t (0 <= t < P^n) */
    /*
     * 区間を1つ進めたときの位置の増分 r = (-GPU_GSEG) mod P^n [ClaudeCode加筆] (2026-12-13 改良版4)
     * 次の区間の位置 o' = (o - GPU_GSEG) mod P^n = o + r (P^n 以上なら - P^n)。剰余の計算を避けるため。
     */
    const uint32_t *sm_r;
    const uint8_t *sm_add;    /* 加算値 ceil(2*log P) */
    uint32_t nsmall;
    uint32_t nsw;             /* 先頭 nsw 個 (P^n < GPU_MID) は warp 単位。小さい根は P^n の昇順 [ClaudeCode加筆] */
    /*
     * 小さい根の仕事の表 (GPU_TASK_HITS > 0) [ClaudeCode加筆] (2026-12-13 改良版3)
     * スレッド tid の k 番目 (k < ntk) の仕事は tk[(3k+0)*GPU_NT + tid] = a*P^n (最初の当たりからの距離)、
     * tk[(3k+1)*GPU_NT + tid] = s*P^n (間隔)、tk[(3k+2)*GPU_NT + tid] = 根の番号 | 加算値 << 16。
     * 空きは a*P^n = GPU_GSEG (当たり無し)。大きさ 3 * ntk * GPU_NT 語。
     */
    const uint32_t *tk;
    uint32_t ntk;
    const uint64_t *lg_m;     /* 大きい根の P^n (> GPU_GSEG) */
    const uint64_t *lg_t;
    const uint8_t *lg_add;
    uint32_t nlarge;
};

/* 1回の起動 (ユニット) の指定 [ClaudeCode加筆] */
struct gpu_unit {
    uint64_t L0;              /* 最初の x (= n + gseg0 * GPU_GSEG) */
    uint64_t nseg;            /* GPU の区間の個数 */
    uint64_t gseg0;           /* 最初の区間の番号 (n から数えて0始まり) */
    uint64_t e;               /* フルイの最後の x (m-1) */
    uint64_t c0;              /* 閾値の表の最初の区間 (32768 個ごと) の番号 = (gseg0 << GPU_GSEG_BITS) >> 15 */
    const uint8_t *T8;        /* 閾値の表: 32768 個ごとの区間 c0, c0+1, ... の閾値 (GPU_SUBTRACT では初期値2バイトずつ) */
    uint32_t nT8;             /* バイト数 [ClaudeCode加筆] */
    uint32_t sub_th;          /* GPU_SUBTRACT: 残りがこれ以下なら候補 [ClaudeCode加筆] */
};

struct gpu_ctx;

/* GPU の個数 (エラーなら -1) [ClaudeCode加筆] */
int gpu_count(void);
/* GPU の情報 [ClaudeCode加筆] */
int gpu_info(int dev, char *name, size_t namelen, int *sm, int *major, int *minor, size_t *mem);
/*
 * 1 SM に同時に置けるカーネルのブロック数 (cudaOccupancyMaxActiveBlocksPerMultiprocessor)、
 * 1スレッドのレジスタ数、ローカルメモリ (レジスタの溢れ) のバイト数 [ClaudeCode加筆]
 */
int gpu_kernel_info(int dev, int *blocks_per_sm, int *regs, int *local_bytes);
/*
 * GPU dev 上に表と作業領域を確保する [ClaudeCode加筆]
 * max_nseg: 1回の起動の区間の個数の上限。cap: 1回の起動で出力できる候補の個数の上限。
 * 作業領域は2組 (slot 0, 1) あり、交互に使って GPU の計算とホストの出力を重ねる。
 */
struct gpu_ctx *gpu_create(int dev, const struct gpu_tables *t, uint64_t max_nseg, uint32_t cap);
/* 1回の起動を slot の作業領域で非同期に開始する。0=成功 [ClaudeCode加筆] */
int gpu_launch(struct gpu_ctx *c, int slot, const struct gpu_unit *u);
/*
 * slot の起動の終了を待ち、候補の x (順不同) を返す。0=成功 [ClaudeCode加筆]
 * *n に候補の個数、*overflow に cap を超えたか (超えた場合は結果が不完全)。
 */
int gpu_wait(struct gpu_ctx *c, int slot, const uint64_t **out, uint32_t *n, int *overflow);
void gpu_destroy(struct gpu_ctx *c);
/* 直前のエラーの説明。c が NULL なら gpu_count / gpu_info / gpu_create のエラー [ClaudeCode加筆] */
const char *gpu_error(const struct gpu_ctx *c);

#ifdef __cplusplus
}
#endif

#endif /* SIEVE4N1LIM_GPU_H */
