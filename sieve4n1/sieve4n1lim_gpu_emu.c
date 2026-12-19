/*
 * sieve4n1lim_gpu_emu.c -- sieve4n1lim の GPU 版: GPU 側を CPU で模擬する実装 (動作確認用)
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
 * [ClaudeCode加筆]
 * sieve4n1lim_gpu.cu と同じ API (sieve4n1lim_gpu.h) を CPU で実装する。カーネル本体
 * (sieve4n1lim_kernel.h) は CUDA 版と共通で、CUDA ブロックの各段階を tid = 0..GPU_NT-1 の
 * 順に実行する。GPU の無い環境で、ホスト側 (sieve4n1lim_cuda.c) とカーネルの計算手順
 * (根の位置、パターン、閾値、出力) が正しいことを確かめるためのもの。速度は意味が無い。
 * GPU は1個 (SM 数 EMU_SM) あるものとして振る舞う。
 * ---------------------------------------------------------------------
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sieve4n1lim_kernel.h"

#ifndef EMU_SM
#define EMU_SM 2                  /* 模擬する SM 数 (起動の単位を小さくして分割を試すため) */
#endif

static char g_err[256];

struct gpu_slot {
    uint8_t *T8;
    uint64_t *out;
    unsigned int cnt;
};

struct gpu_ctx {
    uint32_t cap;
    uint64_t max_nseg;
    uint32_t max_T8;
    struct kparams base;
    struct gpu_slot s[2];
    uint64_t (*loff)[GPU_KL];     /* スレッドごとの大きい根の位置 [GPU_NT][GPU_KL] */
    uint32_t (*mr)[GPU_SPT];      /* スレッドごとの小さい根の P^n | r<<16 [GPU_NT][GPU_SPT] (改良版5) [ClaudeCode加筆] */
    char err[256];
};

const char *gpu_error(const struct gpu_ctx *c)
{
    return c ? c->err : g_err;
}

int gpu_count(void)
{
    return 1;
}

int gpu_info(int dev, char *name, size_t namelen, int *sm, int *major, int *minor, size_t *mem)
{
    (void)dev;
    snprintf(name, namelen, "CPU emulation (no GPU)");
    *sm = EMU_SM;
    *major = 0;
    *minor = 0;
    *mem = 0;
    return 0;
}

int gpu_kernel_info(int dev, int *blocks_per_sm, int *regs, int *local_bytes)
{
    (void)dev;
    *blocks_per_sm = GPU_BLOCKS_PER_SM;
    *regs = 0;
    *local_bytes = 0;
    return 0;
}

struct gpu_ctx *gpu_create(int dev, const struct gpu_tables *t, uint64_t max_nseg, uint32_t cap)
{
    (void)dev;
    if (t->nsmall > GPU_MAX_SMALL || t->nlarge > (uint32_t)GPU_NT * GPU_KL) {
        snprintf(g_err, sizeof(g_err), "too many roots (small %u > %u or large %u > %u)",
                 t->nsmall, (unsigned)GPU_MAX_SMALL, t->nlarge, (unsigned)(GPU_NT * GPU_KL));
        return NULL;
    }
    struct gpu_ctx *c = calloc(1, sizeof(*c));
    if (c == NULL) {
        snprintf(g_err, sizeof(g_err), "out of memory");
        return NULL;
    }
    c->cap = cap;
    c->max_nseg = max_nseg;
    c->max_T8 = (uint32_t)((((max_nseg << GPU_GSEG_BITS) >> GPU_CPU_SEG_BITS) + 3) * GPU_T8_PER_SEG);
    c->loff = malloc(sizeof(*c->loff) * GPU_NT);
    c->mr = malloc(sizeof(*c->mr) * GPU_NT);
    for (int i = 0; i < 2; i++) {
        c->s[i].T8 = malloc(c->max_T8);
        c->s[i].out = malloc((size_t)cap * sizeof(uint64_t));
    }
    if (c->loff == NULL || c->mr == NULL || c->s[0].T8 == NULL || c->s[1].T8 == NULL ||
        c->s[0].out == NULL || c->s[1].out == NULL) {
        snprintf(g_err, sizeof(g_err), "out of memory");
        gpu_destroy(c);
        return NULL;
    }
    struct kparams *b = &c->base;
    memset(b, 0, sizeof(*b));
    b->pat4 = t->pat4;            /* パターンもホストの表をそのまま使う [ClaudeCode加筆] */
    b->pat_words = t->pat_words;
    b->period = t->period;
    b->step = GPU_GSEG % t->period;
    b->pat2_4 = t->pat2_4;
    b->pat2_words = t->pat2_words;
    b->period2 = t->period2;
    b->step2 = GPU_GSEG % t->period2;
    b->sm_m = t->sm_m;            /* ホストの表をそのまま使う (呼び出し側が保持) */
    b->sm_t = t->sm_t;
    b->sm_r = t->sm_r;            /* [ClaudeCode加筆] (改良版4) */
    b->sm_add = t->sm_add;
    b->nsmall = t->nsmall;
    b->nsw = t->nsw;
    b->tk = t->tk;                /* [ClaudeCode加筆] (改良版3) */
    b->ntk = t->ntk;
    b->lg_m = t->lg_m;
    b->lg_t = t->lg_t;
    b->lg_add = t->lg_add;
    b->nlarge = t->nlarge;
    b->cap = cap;
    return c;
}

/* 1ブロックの模擬: sieve_kernel (sieve4n1lim_gpu.cu) と同じ手順 [ClaudeCode加筆] */
static void emu_block(struct gpu_ctx *c, const struct kparams *P, uint64_t bidx)
{
    static __thread uint32_t seg[GPU_SEG_WORDS];   /* CUDA 版では動的な共有メモリ */
    static __thread uint16_t soff[2][GPU_MAX_SMALL];
    uint64_t sfirst = bidx * P->spb;
    if (sfirst >= P->nseg)
        return;
    uint64_t slast = sfirst + P->spb;
    if (slast > P->nseg)
        slast = P->nseg;
    uint64_t L = P->L0 + sfirst * GPU_GSEG;

    for (uint32_t tid = 0; tid < GPU_NT; tid++)
        k_init(P, tid, L, soff[0], c->loff[tid], c->mr[tid]);
    uint32_t pbase = (uint32_t)(L % P->period);
    uint32_t pbase2 = (uint32_t)(L % P->period2);
    int cur = 0;
#if GPU_FUSE_SCAN
    /* 改良版7 [ClaudeCode加筆]: CUDA 版と同じく、判定と次の区間のパターンのコピーを1つの段階で行う。
       判定のスレッドの順を逆にして、スレッドの間で語を共有していないことも確かめる */
    for (uint32_t tid = 0; tid < GPU_NT; tid++)
        k_pattern(P, tid, pbase, pbase2, seg, sfirst);
    for (uint64_t g = sfirst; g < slast; g++, L += GPU_GSEG) {
        for (uint32_t tid = 0; tid < GPU_NT; tid++) {
            k_small(P, tid, seg, soff[cur], soff[cur ^ 1], c->mr[tid]);
            k_large(P, tid, seg, c->loff[tid]);
        }
        cur ^= 1;
        pbase += P->step;
        if (pbase >= P->period)
            pbase -= P->period;
        pbase2 += P->step2;
        if (pbase2 >= P->period2)
            pbase2 -= P->period2;
        for (uint32_t tid = GPU_NT; tid-- > 0;)
            k_scan_next(P, tid, seg, L, g, pbase, pbase2, (g + 1u < slast) ? 1u : 0u);
    }
#else
    for (uint64_t g = sfirst; g < slast; g++, L += GPU_GSEG) {
        for (uint32_t tid = 0; tid < GPU_NT; tid++)
            k_pattern(P, tid, pbase, pbase2, seg, g);
        for (uint32_t tid = 0; tid < GPU_NT; tid++) {
            k_small(P, tid, seg, soff[cur], soff[cur ^ 1], c->mr[tid]);
            k_large(P, tid, seg, c->loff[tid]);
        }
        for (uint32_t tid = 0; tid < GPU_NT; tid++)
            k_scan(P, tid, seg, L, g);
        cur ^= 1;
        pbase += P->step;
        if (pbase >= P->period)
            pbase -= P->period;
        pbase2 += P->step2;
        if (pbase2 >= P->period2)
            pbase2 -= P->period2;
    }
#endif
}

int gpu_launch(struct gpu_ctx *c, int slot, const struct gpu_unit *u)
{
    struct gpu_slot *s = &c->s[slot];
    if (u->nseg == 0 || u->nseg > c->max_nseg || u->nT8 > c->max_T8) {
        snprintf(c->err, sizeof(c->err), "gpu_launch: bad unit size");
        return -1;
    }
    /* ブロックの分け方は CUDA 版と同じ */
    uint64_t target = (uint64_t)EMU_SM * GPU_BLOCKS_PER_SM * GPU_WAVES;
    uint64_t spb = (u->nseg + target - 1) / target;
    if (spb < 1)
        spb = 1;
    if (spb > GPU_SPB)
        spb = GPU_SPB;
    uint64_t grid = (u->nseg + spb - 1) / spb;

    struct kparams P = c->base;
    P.L0 = u->L0;
    P.nseg = u->nseg;
    P.gseg0 = u->gseg0;
    P.e = u->e;
    P.spb = (uint32_t)spb;
    P.c0 = u->c0;
    memcpy(s->T8, u->T8, u->nT8);
    P.sub_n4 = (u->sub_th + 1u) * 0x01010101u;   /* GPU_SUBTRACT [ClaudeCode加筆] */
    P.sub_th = u->sub_th;
    P.T8 = s->T8;
    P.out = s->out;
    s->cnt = 0;
    P.cnt = &s->cnt;
    /* CUDA ではブロックの実行順は不定。模擬では逆順に実行して、出力が順不同でもよいことを確かめる */
    for (uint64_t b = grid; b-- > 0;)
        emu_block(c, &P, b);
    return 0;
}

int gpu_wait(struct gpu_ctx *c, int slot, const uint64_t **out, uint32_t *n, int *overflow)
{
    struct gpu_slot *s = &c->s[slot];
    unsigned int k = s->cnt;
    *overflow = (k > c->cap);
    if (k > c->cap)
        k = c->cap;
    *out = s->out;
    *n = k;
    return 0;
}

void gpu_destroy(struct gpu_ctx *c)
{
    if (c == NULL)
        return;
    free(c->loff);
    free(c->mr);
    for (int i = 0; i < 2; i++) {
        free(c->s[i].T8);
        free(c->s[i].out);
    }
    free(c);
}
