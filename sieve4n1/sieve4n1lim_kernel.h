/*
 * sieve4n1lim_kernel.h -- sieve4n1lim の GPU 版のカーネル本体 (CUDA と CPU 模擬版で共通)
 *
 * last updated : 2026年12月17日 (JST)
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
 * [ClaudeCode加筆]
 * 1つの CUDA ブロックの処理を、__syncthreads() で区切られた段階ごとの関数 k_*() に分けている。
 * 各関数はスレッド番号 tid の1スレッド分の処理。CUDA 版 (sieve4n1lim_gpu.cu) は全スレッドが
 * 並列に呼び、模擬版 (sieve4n1lim_gpu_emu.c) は段階ごとに tid = 0..GPU_NT-1 を順に呼ぶ。
 * 段階の間で共有するもの: seg[] (区間の配列, 共有メモリ)、soff[] (小さい根の次の位置, 共有メモリ)。
 * loff[] (大きい根の次の位置) はスレッドごと (CUDA ではレジスタ)。
 *
 * 区間の配列 seg[] は uint8_t の値を 32bit 語に4つ詰めたもの (x = L + 4*w + b が語 w のバイト b)。
 * 加算は 32bit の atomicAdd に (add << 8*b) を足す。sieve4n1lim と同じく LOG_SCALE=2 で
 * 和の上限は約 233 < 256 なので、バイトの間で桁上がりは起きない。
 * GPU_SUBTRACT=1 (試作 [ClaudeCode加筆]) では初期値から atomicSub で引く。各バイトは
 * バイアス 64 - 55 > 0 以上に保たれる (sieve4n1.c の SIEVE_SUBTRACT の説明) ので、バイトの間で借りは起きない。
 * ---------------------------------------------------------------------
 */
#ifndef SIEVE4N1LIM_KERNEL_H
#define SIEVE4N1LIM_KERNEL_H

#include "sieve4n1lim_gpu.h"

#ifdef __CUDACC__
#define KFN static __device__ __forceinline__
#if GPU_SUBTRACT                              /* 引いていく実装 [ClaudeCode加筆] */
#define K_ATOMIC_ADD(p, v) atomicSub((p), (v))
#else
#define K_ATOMIC_ADD(p, v) atomicAdd((p), (v))
#endif
#define K_COUNTER_INC(p) atomicAdd((p), 1u)
#define K_VCMPGEU4(a, b) __vcmpgeu4((a), (b))
#define K_UNROLL _Pragma("unroll")
#else
#define KFN static inline
#if GPU_SUBTRACT                              /* 引いていく実装 [ClaudeCode加筆] */
#define K_ATOMIC_ADD(p, v) (*(p) -= (v))
#else
#define K_ATOMIC_ADD(p, v) (*(p) += (v))
#endif
#define K_COUNTER_INC(p) ((*(p))++)
#define K_VCMPGEU4(a, b) k_vcmpgeu4_emu((a), (b))
#define K_UNROLL
/* __vcmpgeu4 の模擬: バイトごとに a >= b なら 0xff [ClaudeCode加筆] */
static inline uint32_t k_vcmpgeu4_emu(uint32_t a, uint32_t b)
{
    uint32_t r = 0;
    for (int i = 0; i < 4; i++)
        if (((a >> (8 * i)) & 0xffu) >= ((b >> (8 * i)) & 0xffu))
            r |= 0xffu << (8 * i);
    return r;
}
#endif

#define GPU_SEG_WORDS (GPU_GSEG / 4)
#define GPU_NWARPS (GPU_NT / 32)
/*
 * 1スレッドが次の区間の位置を計算する小さい根の個数の上限 [ClaudeCode加筆] (2026-12-13 改良版5)
 * 根 i = tid + s*GPU_NT (s < GPU_SPT) の P^n と増分 r を mr[s] = P^n | r << 16 としてレジスタに置く
 * (P^n < GPU_GSEG <= 2^16、r < P^n なので 16bit に収まる)。
 */
#define GPU_SPT ((GPU_MAX_SMALL + GPU_NT - 1) / GPU_NT)

/* カーネルの引数 (デバイスのポインタ) [ClaudeCode加筆] */
struct kparams {
    const uint32_t *pat4;     /* 初期値パターンを 0..3 バイトずらした4組 (語単位で読むため) */
    uint32_t pat_words;       /* 1組の語数 */
    uint32_t period;
    uint32_t step;            /* GPU_GSEG mod period (区間ごとの pbase の増分) [ClaudeCode加筆] */
    const uint32_t *pat2_4;   /* 第2のパターン (37,41,53) の4組 [ClaudeCode加筆] */
    uint32_t pat2_words;
    uint32_t period2;
    uint32_t step2;           /* GPU_GSEG mod period2 */
    const uint32_t *sm_m, *sm_t;
    const uint32_t *sm_r;     /* 区間を1つ進めたときの位置の増分 (-GSEG) mod P^n [ClaudeCode加筆] */
    const uint8_t *sm_add;
    uint32_t nsmall;
    uint32_t nsw;             /* 先頭 nsw 個の小さい根は warp 単位、残りはスレッド単位 [ClaudeCode加筆] */
    const uint32_t *tk;       /* 小さい根の仕事の表 (GPU_TASK_HITS > 0。sieve4n1lim_gpu.h) [ClaudeCode加筆] */
    uint32_t ntk;             /* 1スレッドの仕事の個数 [ClaudeCode加筆] */
    const uint64_t *lg_m, *lg_t;
    const uint8_t *lg_add;
    uint32_t nlarge;
    uint64_t L0;              /* 最初の x */
    uint64_t nseg;            /* 区間の個数 */
    uint64_t gseg0;           /* 最初の区間の番号 */
    uint64_t e;               /* 最後の x */
    uint32_t spb;             /* 1ブロックの区間の個数 */
    uint64_t c0;              /* 閾値の表の最初の区間 (32768 個ごと) の番号 [ClaudeCode加筆] */
    const uint8_t *T8;        /* 閾値の表 (GPU_SUBTRACT では初期値の表) */
    uint32_t sub_th;          /* GPU_SUBTRACT: 残りがこれ以下なら候補 [ClaudeCode加筆] */
    uint32_t sub_n4;          /* (sub_th + 1) * 0x01010101 [ClaudeCode加筆] */
    uint64_t *out;            /* 候補の x */
    unsigned int *cnt;        /* 候補の個数 */
    uint32_t cap;             /* out の大きさ */
};

/* ブロックの開始時: 各根の最初の位置 (x = L からの距離) [ClaudeCode加筆] */
KFN void k_init(const struct kparams *P, uint32_t tid, uint64_t L, uint16_t *soff, uint64_t *loff,
                uint32_t *mr)
{
    for (uint32_t i = tid; i < P->nsmall; i += GPU_NT) {
        uint32_t m = P->sm_m[i], t = P->sm_t[i];
        uint32_t r = (uint32_t)(L % m);
        soff[i] = (uint16_t)(t >= r ? t - r : t + (m - r));
    }
    /* 次の区間の位置の計算に使う P^n と増分 (改良版5 [ClaudeCode加筆]) */
    K_UNROLL
    for (int s = 0; s < GPU_SPT; s++) {
        uint32_t i = tid + (uint32_t)s * GPU_NT;
        mr[s] = (i < P->nsmall) ? (P->sm_m[i] | (P->sm_r[i] << 16)) : 0u;
    }
    K_UNROLL
    for (int k = 0; k < GPU_KL; k++) {
        uint32_t idx = tid + (uint32_t)k * GPU_NT;
        if (idx < P->nlarge) {
            uint64_t m = P->lg_m[idx], t = P->lg_t[idx];
            uint64_t r = L % m;
            loff[k] = t >= r ? t - r : t + (m - r);
        }
    }
}

/*
 * 区間 g の閾値 T8 (前半 h=0 と、区間 2^16 の後半 h=1) [ClaudeCode加筆]
 * n から数えて 32768 個ごとの区間 c の T8[c - c0]。区間 2^16 (改良版2) では前半 (語 < 8192) と後半で別の値。
 */
KFN uint32_t k_thr(const struct kparams *P, uint64_t g, uint32_t h)
{
    uint64_t gg = P->gseg0 + g;
    uint64_t ci = ((gg << GPU_GSEG_BITS) >> GPU_CPU_SEG_BITS) - P->c0;
    return P->T8[ci + h];
}

#if GPU_SUBTRACT
/*
 * 引いていく実装: 区間 g の初期値の語 (前半 h=0、区間 2^16 の後半 h=1) [ClaudeCode加筆]
 * 表は 32768 個ごとに (偶数の x の初期値, 奇数の x の初期値)。区間の先頭 L = L0 + g*GSEG の偶奇は
 * L0 の偶奇と同じ (GSEG は偶数)。語のバイト b は x = L + 4w + b なので、偶奇は L0 + b で決まる。
 */
KFN uint32_t k_subinit(const struct kparams *P, uint64_t g, uint32_t h)
{
    uint64_t gg = P->gseg0 + g;
    uint64_t ci = ((gg << GPU_GSEG_BITS) >> GPU_CPU_SEG_BITS) - P->c0 + h;
    uint32_t ce = P->T8[2u * ci], co = P->T8[2u * ci + 1u];
    uint32_t pair = (P->L0 & 1u) ? (co | (ce << 8)) : (ce | (co << 8));
    return pair * 0x00010001u;
}
/* 語 v に sub_th 以下のバイトがあれば 0 以外 (sub_th + 1 <= 128 のとき正確) [ClaudeCode加筆] */
#define K_CAND_WORD(P, v) (((v) - (P)->sub_n4) & ~(v) & 0x80808080u)
#else
#define K_CAND_WORD(P, v) ((v) & 0x80808080u)
#endif

/*
 * 初期値パターンのコピー。pbase = 区間の先頭の x mod period、pbase2 = mod period2 [ClaudeCode加筆]
 * 第2のパターン (2026-12-13 改良版2) は語ごとに足す。パターンの値は 29 以下と 24 以下で、
 * 和はバイトの範囲に収まるので、32bit の加算でバイトの間の桁上がりは起きない。
 *
 * GPU_SCAN_HIBIT=1 (改良版6 [ClaudeCode加筆]) では各バイトに b = 128 - T (T > 128 なら 0) も足す。
 * 桁上がりが起きないこと: x の和 S は、x^2+1 を割る P^n ごとに ceil(2 log P) <= 2 log P + 1 を足したものなので
 * S <= 2 log(x^2+1) + N (N は P^n の個数 <= log(x^2+1)/log 5 + 1)。閾値は区間の先頭 lo で
 * T = floor(1.8 log(lo^2+1)) - 2 >= 1.8 log(lo^2+1) - 3 (x - lo < 2^15 なので log の差は無視できる)。
 * x < 2^64 では log(x^2+1) <= 88.73 なので S - T <= 0.2*88.73 + 55.1 + 1 + 3 ≈ 77 < 128。
 * よって T <= 128 なら S + b = S - T + 128 < 256、T > 128 なら b = 0 で S <= 233 < 256。
 */
KFN void k_pattern(const struct kparams *P, uint32_t tid, uint32_t pbase, uint32_t pbase2, uint32_t *seg,
                   uint64_t g)
{
#if GPU_SUBTRACT
    /* 引いていく実装: 偶奇の初期値から第2のパターン (37,41,53) を引く [ClaudeCode加筆] */
    (void)pbase;
    const uint32_t i0 = k_subinit(P, g, 0);
#if GPU_GSEG_BITS > GPU_CPU_SEG_BITS
    const uint32_t i1 = k_subinit(P, g, 1);
#define K_INIT(w) ((w) < (1u << (GPU_CPU_SEG_BITS - 2)) ? i0 : i1)
#else
#define K_INIT(w) i0
#endif
#if GPU_PAT2 > 0
    const uint32_t *src2s = P->pat2_4 + (size_t)(pbase2 & 3u) * P->pat2_words + (pbase2 >> 2);
    for (uint32_t w = tid; w < GPU_SEG_WORDS; w += GPU_NT)
        seg[w] = K_INIT(w) - src2s[w];
#else
    (void)pbase2;
    for (uint32_t w = tid; w < GPU_SEG_WORDS; w += GPU_NT)
        seg[w] = K_INIT(w);
#endif
#undef K_INIT
#else /* GPU_SUBTRACT */
    /* 組 k = pbase & 3 は pat を k バイトずらしたもの。語 (pbase >> 2) から読めば pat[pbase..] */
    const uint32_t *src = P->pat4 + (size_t)(pbase & 3u) * P->pat_words + (pbase >> 2);
#if GPU_SCAN_HIBIT
    uint32_t t0 = k_thr(P, g, 0);
    const uint32_t b0 = (t0 <= 128u ? 128u - t0 : 0u) * 0x01010101u;
#if GPU_GSEG_BITS > GPU_CPU_SEG_BITS
    uint32_t t1 = k_thr(P, g, 1);
    const uint32_t b1 = (t1 <= 128u ? 128u - t1 : 0u) * 0x01010101u;
#define K_BIAS(w) ((w) < (1u << (GPU_CPU_SEG_BITS - 2)) ? b0 : b1)
#else
#define K_BIAS(w) b0
#endif
#else
    (void)g;
#define K_BIAS(w) 0u
#endif
#if GPU_PAT2 > 0
    const uint32_t *src2 = P->pat2_4 + (size_t)(pbase2 & 3u) * P->pat2_words + (pbase2 >> 2);
    for (uint32_t w = tid; w < GPU_SEG_WORDS; w += GPU_NT)
        seg[w] = src[w] + src2[w] + K_BIAS(w);
#else
    (void)pbase2;
    for (uint32_t w = tid; w < GPU_SEG_WORDS; w += GPU_NT)
        seg[w] = src[w] + K_BIAS(w);
#endif
#undef K_BIAS
#endif /* GPU_SUBTRACT */
}

#if GPU_TASK_HITS > 0
/*
 * 小さい根 (P^n < GSEG): 均等に割り当てた仕事 [ClaudeCode加筆] (2026-12-13 改良版3)
 * スレッド tid の仕事 k は、根 i の当たり o + a*P^n, o + (a+s)*P^n, ... (o = sin[i]) に加算する。
 * 仕事はホストで各スレッドの当たりの合計がほぼ等しくなるように割り当て済み (sieve4n1lim_cuda.c の
 * build_tasks)。次の区間の位置は、根 i ごとに1つのスレッドが閉じた式で求めて sout[] に書く
 * (sin[] とは別の配列。他のスレッドがまだ sin[] を読むため)。
 */
KFN void k_small(const struct kparams *P, uint32_t tid, uint32_t *seg,
                 const uint16_t *sin, uint16_t *sout, const uint32_t *mr)
{
    const uint32_t *tk = P->tk + tid;
    for (uint32_t k = 0; k < P->ntk; k++, tk += 3u * GPU_NT) {
        const uint32_t am = tk[0];
        const uint32_t step = tk[GPU_NT];
        const uint32_t ia = tk[2u * GPU_NT];
        const uint32_t add = ia >> 16;
        uint32_t j = sin[ia & 0xffffu] + am;
#if GPU_SMALL_UNROLL > 1
        /* GPU_SMALL_UNROLL 回分ずつ (改良版5 [ClaudeCode加筆])。j < 2^16、step < 2^17 なので桁あふれしない */
        for (; j + (GPU_SMALL_UNROLL - 1u) * step < GPU_GSEG; j += GPU_SMALL_UNROLL * step) {
            K_UNROLL
            for (uint32_t u = 0; u < GPU_SMALL_UNROLL; u++) {
                const uint32_t ju = j + u * step;
                K_ATOMIC_ADD(&seg[ju >> 2], add << ((ju & 3u) << 3));
            }
        }
#endif
        for (; j < GPU_GSEG; j += step)
            K_ATOMIC_ADD(&seg[j >> 2], add << ((j & 3u) << 3));
    }
    /*
     * 次の区間の位置 (o - GSEG) mod m = o + r (m 以上なら - m)、r = (-GSEG) mod m [ClaudeCode加筆]
     * (2026-12-13 改良版4: 以前は m-1 - (GSEG-1-o) mod m。32bit の剰余が待ちの標本の 11% を占めたため変更)
     */
    /* P^n と r はレジスタの mr[] から (改良版5: 以前は毎区間グローバルから読み、その待ちが 9.5% を占めた) */
    K_UNROLL
    for (int s = 0; s < GPU_SPT; s++) {
        const uint32_t i = tid + (uint32_t)s * GPU_NT;
        if (i < P->nsmall) {
            const uint32_t m = mr[s] & 0xffffu;
            const uint32_t v = sin[i] + (mr[s] >> 16);   /* < 2m */
            sout[i] = (uint16_t)(v >= m ? v - m : v);
        }
    }
}
#else
/*
 * 小さい根 (P^n < GSEG) [ClaudeCode加筆]
 * 先頭 nsw 個 (P^n < GPU_MID): 1つの warp が1つの根を受け持ち、lane i が off + (i + 32j)*P^n に加算する。
 * 残り (P^n >= GPU_MID、2026-12-13 改良版): 1つのスレッドが1つの根を受け持ち、off, off+P^n, ... に加算する。
 * 次の区間の位置を sout[] に書く (sin[] とは別の配列。他の lane がまだ sin[] を読むため)
 */
KFN void k_small(const struct kparams *P, uint32_t tid, uint32_t *seg,
                 const uint16_t *sin, uint16_t *sout, const uint32_t *mr)
{
    (void)mr;                                 /* 改良版の方式では使わない [ClaudeCode加筆] */
    const uint32_t warp = tid >> 5, lane = tid & 31u;
    for (uint32_t i = warp; i < P->nsw; i += GPU_NWARPS) {
        const uint32_t m = P->sm_m[i];
        const uint32_t add = P->sm_add[i];
        const uint32_t o = sin[i];            /* o < m < GSEG */
        for (uint32_t j = o + lane * m; j < GPU_GSEG; j += 32u * m)
            K_ATOMIC_ADD(&seg[j >> 2], add << ((j & 3u) << 3));
        /* 次の区間の位置 (o - GSEG) mod m = o + r (m 以上なら - m) (改良版4 [ClaudeCode加筆]) */
        if (lane == 0) {
            const uint32_t v = o + P->sm_r[i];
            sout[i] = (uint16_t)(v >= m ? v - m : v);
        }
    }
    for (uint32_t i = P->nsw + tid; i < P->nsmall; i += GPU_NT) {
        const uint32_t m = P->sm_m[i];
        const uint32_t add = P->sm_add[i];
        uint32_t j = sin[i];
        for (; j < GPU_GSEG; j += m)
            K_ATOMIC_ADD(&seg[j >> 2], add << ((j & 3u) << 3));
        sout[i] = (uint16_t)(j - GPU_GSEG);
    }
}
#endif /* GPU_TASK_HITS */

/* 大きい根 (P^n > GSEG): 区間に高々1回当たる [ClaudeCode加筆] */
KFN void k_large(const struct kparams *P, uint32_t tid, uint32_t *seg, uint64_t *loff)
{
    K_UNROLL
    for (int k = 0; k < GPU_KL; k++) {
        uint32_t idx = tid + (uint32_t)k * GPU_NT;
        if (idx < P->nlarge) {
            uint64_t o = loff[k];
            if (o < GPU_GSEG) {
                uint32_t j = (uint32_t)o;
                K_ATOMIC_ADD(&seg[j >> 2], (uint32_t)P->lg_add[idx] << ((j & 3u) << 3));
                loff[k] = P->lg_m[idx] - (GPU_GSEG - o);   /* o + P^n - GSEG (桁あふれしない書き方) */
            } else {
                loff[k] = o - GPU_GSEG;
            }
        }
    }
}

#if GPU_SCAN_HIBIT
/*
 * 最上位ビットの立った語 v (語の番号 w) の候補を出力する (まれにしか呼ばれない) [ClaudeCode加筆] (改良版6, 7)
 * バイトごとに max(T,128) 以上かを調べる (T <= 128 なら最上位ビットが立っていれば候補、
 * T > 128 なら b = 0 でバイト >= T が候補)。閾値はここで読む。
 */
KFN void k_hits(const struct kparams *P, uint32_t v, uint32_t w, uint64_t L, uint64_t g)
{
    uint64_t rest = P->e - L;                 /* L <= e */
    uint32_t len = (rest >= GPU_GSEG - 1u) ? GPU_GSEG : (uint32_t)rest + 1u;
#if GPU_SUBTRACT
    /* 引いていく実装: 残り <= sub_th が候補 [ClaudeCode加筆] */
    (void)g;
#define K_BYTE_CAND(x) ((x) <= P->sub_th)
#else
#if GPU_GSEG_BITS > GPU_CPU_SEG_BITS
    uint32_t T = k_thr(P, g, (w < (1u << (GPU_CPU_SEG_BITS - 2))) ? 0u : 1u);
#else
    uint32_t T = k_thr(P, g, 0);
#endif
    if (T < 128u)
        T = 128u;
#define K_BYTE_CAND(x) ((x) >= T)
#endif
    for (uint32_t b = 0; b < 4; b++) {
        uint32_t i = 4u * w + b;
        if (K_BYTE_CAND((v >> (8 * b)) & 0xffu) && i < len) {
            unsigned int pos = K_COUNTER_INC(P->cnt);
            if (pos < P->cap)
                P->out[pos] = L + i;
        }
    }
#undef K_BYTE_CAND
}

/*
 * 閾値の判定 (改良版6 [ClaudeCode加筆]): パターンで b = 128 - T を足してあるので、語の最上位ビットが
 * どれも立っていなければ候補なし。立っている語だけ k_hits() で調べる。
 */
KFN void k_scan(const struct kparams *P, uint32_t tid, const uint32_t *seg, uint64_t L, uint64_t g)
{
    for (uint32_t w = tid; w < GPU_SEG_WORDS; w += GPU_NT) {
        const uint32_t v = seg[w];
        if (K_CAND_WORD(P, v) != 0)
            k_hits(P, v, w, L, g);
    }
}

#if GPU_FUSE_SCAN
/*
 * 閾値の判定と次の区間 (g+1) のパターンのコピー (改良版7 [ClaudeCode加筆])
 * pbase, pbase2 は次の区間の先頭の x mod period, period2。has_next = 0 (ブロックの最後の区間) なら書かない
 * (次の区間の閾値の表を読まないため)。語 w を判定するスレッドと書くスレッドは同じなので同期は不要。
 * GPU_FUSE_CHUNK 語分のパターンを先に読んでおき、共有メモリの判定と L2 の読み込みの待ちを重ねる。
 */
KFN void k_scan_next(const struct kparams *P, uint32_t tid, uint32_t *seg, uint64_t L, uint64_t g,
                     uint32_t pbase, uint32_t pbase2, uint32_t has_next)
{
#if GPU_SUBTRACT
    (void)pbase;                              /* 第1のパターンは使わない (nvcc の警告 #550 対策) [ClaudeCode加筆] */
#else
    const uint32_t *src = P->pat4 + (size_t)(pbase & 3u) * P->pat_words + (pbase >> 2);
#endif
#if GPU_PAT2 > 0
    const uint32_t *src2 = P->pat2_4 + (size_t)(pbase2 & 3u) * P->pat2_words + (pbase2 >> 2);
#else
    (void)pbase2;
#endif
    uint32_t b0 = 0;
#if GPU_GSEG_BITS > GPU_CPU_SEG_BITS
    uint32_t b1 = 0;
#endif
#if GPU_SUBTRACT
    /* 引いていく実装: b0, b1 は次の区間の初期値の語 [ClaudeCode加筆] */
    if (has_next) {
        b0 = k_subinit(P, g + 1u, 0);
#if GPU_GSEG_BITS > GPU_CPU_SEG_BITS
        b1 = k_subinit(P, g + 1u, 1);
#endif
    }
#else
    if (has_next) {
        uint32_t t0 = k_thr(P, g + 1u, 0);
        b0 = (t0 <= 128u ? 128u - t0 : 0u) * 0x01010101u;
#if GPU_GSEG_BITS > GPU_CPU_SEG_BITS
        uint32_t t1 = k_thr(P, g + 1u, 1);
        b1 = (t1 <= 128u ? 128u - t1 : 0u) * 0x01010101u;
#endif
    }
#endif /* GPU_SUBTRACT */
    for (uint32_t w0 = tid; w0 < GPU_SEG_WORDS; w0 += GPU_FUSE_CHUNK * GPU_NT) {
        uint32_t nv[GPU_FUSE_CHUNK];
        K_UNROLL
        for (uint32_t k = 0; k < GPU_FUSE_CHUNK; k++) {
            const uint32_t w = w0 + k * GPU_NT;
            nv[k] = 0;
            if (has_next && w < GPU_SEG_WORDS) {
#if GPU_GSEG_BITS > GPU_CPU_SEG_BITS
                const uint32_t bias = (w < (1u << (GPU_CPU_SEG_BITS - 2))) ? b0 : b1;
#else
                const uint32_t bias = b0;
#endif
#if GPU_SUBTRACT && GPU_PAT2 > 0
                nv[k] = bias - src2[w];      /* 初期値 - 第2のパターン [ClaudeCode加筆] */
#elif GPU_SUBTRACT
                nv[k] = bias;
#elif GPU_PAT2 > 0
                nv[k] = src[w] + src2[w] + bias;
#else
                nv[k] = src[w] + bias;
#endif
            }
        }
        K_UNROLL
        for (uint32_t k = 0; k < GPU_FUSE_CHUNK; k++) {
            const uint32_t w = w0 + k * GPU_NT;
            if (w < GPU_SEG_WORDS) {
                const uint32_t v = seg[w];
                if (K_CAND_WORD(P, v) != 0)
                    k_hits(P, v, w, L, g);
                if (has_next)
                    seg[w] = nv[k];
            }
        }
    }
}
#endif /* GPU_FUSE_SCAN */
#else
/* 閾値の判定: 4バイトずつ __vcmpgeu4 で比較し、T8 以上の x を出力用の配列に書く [ClaudeCode加筆] */
KFN void k_scan(const struct kparams *P, uint32_t tid, const uint32_t *seg, uint64_t L, uint64_t g)
{
    uint64_t rest = P->e - L;                 /* L <= e */
    uint32_t len = (rest >= GPU_GSEG - 1u) ? GPU_GSEG : (uint32_t)rest + 1u;
    uint32_t Tw0 = k_thr(P, g, 0) * 0x01010101u;
#if GPU_GSEG_BITS > GPU_CPU_SEG_BITS
    uint32_t Tw1 = k_thr(P, g, 1) * 0x01010101u;
#endif
    for (uint32_t w = tid; w < GPU_SEG_WORDS; w += GPU_NT) {
#if GPU_GSEG_BITS > GPU_CPU_SEG_BITS
        uint32_t Tw = (w < (1u << (GPU_CPU_SEG_BITS - 2))) ? Tw0 : Tw1;
#else
        uint32_t Tw = Tw0;
#endif
        uint32_t c = K_VCMPGEU4(seg[w], Tw);
        if (c == 0)
            continue;
        for (uint32_t b = 0; b < 4; b++) {
            uint32_t i = 4u * w + b;
            if (((c >> (8 * b)) & 1u) && i < len) {
                unsigned int pos = K_COUNTER_INC(P->cnt);
                if (pos < P->cap)
                    P->out[pos] = L + i;
            }
        }
    }
}
#endif /* GPU_SCAN_HIBIT */

#endif /* SIEVE4N1LIM_KERNEL_H */
