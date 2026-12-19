/*
 * sieve4n1lim_gpu.cu -- sieve4n1lim の GPU 版: CUDA の実装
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
 * 想定: RTX 3080 (sm_86, 68 SM, 共有メモリ 100KB/SM)。共有メモリは 1ブロック約 35KB
 * (区間 32KB + 小さい根の位置 2.3KB) で、1 SM に 2 ブロック (1024 スレッド) を置く。
 * 共有メモリは動的に確保する (区間 2^16 = 64KB では静的な上限 48KB を超えるため。改良版2)。
 * ホストの1スレッドが1つの struct gpu_ctx を持ち、作業領域 (slot) 2組とストリーム2本を
 * 交互に使う (GPU の計算中に前の結果をホストで出力する)。
 * ---------------------------------------------------------------------
 */

#include <cuda_runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sieve4n1lim_kernel.h"

/*
 * エラーの説明 [ClaudeCode加筆]
 * struct gpu_ctx を使う関数は ctx の err[] に、それ以外 (gpu_count, gpu_info, gpu_create の失敗) は
 * g_err[] に書く (__thread を .cu で使うのを避けるため)。CK() は変数 errbuf に書く。
 */
static char g_err[256];

#define CK(call)                                                                    \
    do {                                                                            \
        cudaError_t rc_ = (call);                                                   \
        if (rc_ != cudaSuccess) {                                                   \
            snprintf(errbuf, 256, "%s: %s (%s:%d)", #call,                         \
                     cudaGetErrorString(rc_), __FILE__, __LINE__);                  \
            return -1;                                                              \
        }                                                                           \
    } while (0)

/* カーネル: 1ブロックが区間 [blockIdx.x*spb, +spb) を順に処理する [ClaudeCode加筆] */
__global__ void __launch_bounds__(GPU_NT, GPU_BLOCKS_PER_SM)
sieve_kernel(const struct kparams Pv)
{
    extern __shared__ uint32_t k_smem[];          /* GPU_SMEM_BYTES (動的) [ClaudeCode加筆] */
    uint32_t *seg = k_smem;
    /*
     * 小さい根の位置2組 soff0[0..GPU_MAX_SMALL-1] と soff0[GPU_MAX_SMALL..] [ClaudeCode加筆]
     * ポインタの配列 soff[2] を変数 cur で選ぶとローカルメモリ (16 バイト) に置かれたため、
     * オフセット cur*GPU_MAX_SMALL で選ぶ形にした (2026-12-13)。
     */
    uint16_t *soff0 = (uint16_t *)(k_smem + GPU_SEG_WORDS);
    uint64_t loff[GPU_KL];
    uint32_t mr[GPU_SPT];                         /* 小さい根の P^n | r<<16 (改良版5) [ClaudeCode加筆] */
    const struct kparams *P = &Pv;
    const uint32_t tid = threadIdx.x;

    uint64_t sfirst = (uint64_t)blockIdx.x * P->spb;
    if (sfirst >= P->nseg)
        return;
    uint64_t slast = sfirst + P->spb;
    if (slast > P->nseg)
        slast = P->nseg;
    uint64_t L = P->L0 + sfirst * GPU_GSEG;

    k_init(P, tid, L, soff0, loff, mr);
    uint32_t pbase = (uint32_t)(L % P->period);
    uint32_t pbase2 = (uint32_t)(L % P->period2);
    uint32_t cur = 0;
    __syncthreads();
#if GPU_FUSE_SCAN
    /*
     * 改良版7 [ClaudeCode加筆]: 最初の区間のパターンだけ k_pattern で書き、以降は k_scan_next が
     * 判定と同時に次の区間のパターンを書く (区間あたりの __syncthreads は 2 回)。
     */
    k_pattern(P, tid, pbase, pbase2, seg, sfirst);
    __syncthreads();
    for (uint64_t g = sfirst; g < slast; g++, L += GPU_GSEG) {
        k_small(P, tid, seg, soff0 + cur * GPU_MAX_SMALL, soff0 + (cur ^ 1u) * GPU_MAX_SMALL, mr);
        k_large(P, tid, seg, loff);
        __syncthreads();
        cur ^= 1u;
        pbase += P->step;                         /* 次の区間 (step < period) */
        if (pbase >= P->period)
            pbase -= P->period;
        pbase2 += P->step2;
        if (pbase2 >= P->period2)
            pbase2 -= P->period2;
        k_scan_next(P, tid, seg, L, g, pbase, pbase2, (g + 1u < slast) ? 1u : 0u);
        __syncthreads();
    }
#else
    for (uint64_t g = sfirst; g < slast; g++, L += GPU_GSEG) {
        k_pattern(P, tid, pbase, pbase2, seg, g);
        __syncthreads();
        k_small(P, tid, seg, soff0 + cur * GPU_MAX_SMALL, soff0 + (cur ^ 1u) * GPU_MAX_SMALL, mr);
        k_large(P, tid, seg, loff);
        __syncthreads();
        k_scan(P, tid, seg, L, g);
        __syncthreads();
        cur ^= 1u;
        pbase += P->step;                         /* step < period */
        if (pbase >= P->period)
            pbase -= P->period;
        pbase2 += P->step2;
        if (pbase2 >= P->period2)
            pbase2 -= P->period2;
    }
#endif
}

/* カーネルの属性: 共有メモリを最大限に取り、動的な共有メモリの上限を設定する [ClaudeCode加筆] */
static cudaError_t set_kernel_attr(void)
{
    cudaError_t rc = cudaFuncSetAttribute(sieve_kernel, cudaFuncAttributePreferredSharedMemoryCarveout,
                                          cudaSharedmemCarveoutMaxShared);
    if (rc != cudaSuccess)
        return rc;
    return cudaFuncSetAttribute(sieve_kernel, cudaFuncAttributeMaxDynamicSharedMemorySize,
                                (int)GPU_SMEM_BYTES);
}

/* 作業領域1組 [ClaudeCode加筆] */
struct gpu_slot {
    cudaStream_t st;
    uint8_t *d_T8, *h_T8;
    uint64_t *d_out, *h_out;
    unsigned int *d_cnt, *h_cnt;
};

struct gpu_ctx {
    int dev;
    int sm;
    uint32_t cap;
    uint64_t max_nseg;
    uint32_t max_T8;
    struct kparams base;      /* 表のポインタ (デバイス) */
    uint32_t *d_pat4, *d_pat2_4;
    uint32_t *d_tk;           /* 小さい根の仕事の表 (改良版3) [ClaudeCode加筆] */
    uint32_t *d_sm_m, *d_sm_t;
    uint32_t *d_sm_r;         /* (-GSEG) mod P^n (改良版4) [ClaudeCode加筆] */
    uint8_t *d_sm_add, *d_lg_add;
    uint64_t *d_lg_m, *d_lg_t;
    struct gpu_slot s[2];
    char err[256];
};

extern "C" const char *gpu_error(const struct gpu_ctx *c)
{
    return c ? c->err : g_err;
}

extern "C" int gpu_count(void)
{
    int n = 0;
    cudaError_t rc = cudaGetDeviceCount(&n);
    if (rc != cudaSuccess) {
        snprintf(g_err, sizeof(g_err), "cudaGetDeviceCount: %s", cudaGetErrorString(rc));
        return -1;
    }
    return n;
}

extern "C" int gpu_kernel_info(int dev, int *blocks_per_sm, int *regs, int *local_bytes)
{
    char *errbuf = g_err;
    CK(cudaSetDevice(dev));
    CK(set_kernel_attr());
    CK(cudaOccupancyMaxActiveBlocksPerMultiprocessor(blocks_per_sm, sieve_kernel, GPU_NT, GPU_SMEM_BYTES));
    cudaFuncAttributes fa;
    CK(cudaFuncGetAttributes(&fa, sieve_kernel));
    *regs = fa.numRegs;
    *local_bytes = (int)fa.localSizeBytes;
    return 0;
}

extern "C" int gpu_info(int dev, char *name, size_t namelen, int *sm, int *major, int *minor, size_t *mem)
{
    char *errbuf = g_err;
    cudaDeviceProp p;
    CK(cudaGetDeviceProperties(&p, dev));
    snprintf(name, namelen, "%s", p.name);
    *sm = p.multiProcessorCount;
    *major = p.major;
    *minor = p.minor;
    *mem = p.totalGlobalMem;
    return 0;
}

/* デバイスにコピーした配列を確保する [ClaudeCode加筆] */
template <typename T>
static int upload(char *errbuf, T **d, const T *h, size_t n)
{
    CK(cudaMalloc((void **)d, (n ? n : 1) * sizeof(T)));
    if (n)
        CK(cudaMemcpy(*d, h, n * sizeof(T), cudaMemcpyHostToDevice));
    return 0;
}

static int create_impl(struct gpu_ctx *c, int dev, const struct gpu_tables *t)
{
    char *errbuf = c->err;
    CK(cudaSetDevice(dev));
    cudaDeviceProp p;
    CK(cudaGetDeviceProperties(&p, dev));
    c->sm = p.multiProcessorCount;
    CK(set_kernel_attr());                 /* [ClaudeCode加筆] */

    /* パターン (0..3 バイトずらした4組。ホストで作成済み) [ClaudeCode加筆] */
    if (upload(errbuf, &c->d_pat4, t->pat4, (size_t)t->pat_words * 4u) ||
        upload(errbuf, &c->d_pat2_4, t->pat2_4, (size_t)t->pat2_words * 4u))
        return -1;
    if (upload(errbuf, &c->d_sm_m, t->sm_m, t->nsmall) || upload(errbuf, &c->d_sm_t, t->sm_t, t->nsmall) ||
        upload(errbuf, &c->d_sm_add, t->sm_add, t->nsmall) || upload(errbuf, &c->d_lg_m, t->lg_m, t->nlarge) ||
        upload(errbuf, &c->d_lg_t, t->lg_t, t->nlarge) || upload(errbuf, &c->d_lg_add, t->lg_add, t->nlarge))
        return -1;
    if (upload(errbuf, &c->d_tk, t->tk, (size_t)3u * t->ntk * GPU_NT) ||  /* [ClaudeCode加筆] */
        upload(errbuf, &c->d_sm_r, t->sm_r, t->nsmall))
        return -1;

    struct kparams *b = &c->base;
    memset(b, 0, sizeof(*b));
    b->pat4 = c->d_pat4;
    b->pat_words = t->pat_words;
    b->period = t->period;
    b->step = GPU_GSEG % t->period;
    b->pat2_4 = c->d_pat2_4;
    b->pat2_words = t->pat2_words;
    b->period2 = t->period2;
    b->step2 = GPU_GSEG % t->period2;
    b->sm_m = c->d_sm_m;
    b->sm_t = c->d_sm_t;
    b->sm_r = c->d_sm_r;      /* [ClaudeCode加筆] (改良版4) */
    b->sm_add = c->d_sm_add;
    b->nsmall = t->nsmall;
    b->nsw = t->nsw;
    b->tk = c->d_tk;          /* [ClaudeCode加筆] (改良版3) */
    b->ntk = t->ntk;
    b->lg_m = c->d_lg_m;
    b->lg_t = c->d_lg_t;
    b->lg_add = c->d_lg_add;
    b->nlarge = t->nlarge;
    b->cap = c->cap;

    for (int i = 0; i < 2; i++) {
        struct gpu_slot *s = &c->s[i];
        CK(cudaStreamCreateWithFlags(&s->st, cudaStreamNonBlocking));
        CK(cudaMalloc((void **)&s->d_T8, c->max_T8));
        CK(cudaMallocHost((void **)&s->h_T8, c->max_T8));
        CK(cudaMalloc((void **)&s->d_out, (size_t)c->cap * sizeof(uint64_t)));
        CK(cudaMallocHost((void **)&s->h_out, (size_t)c->cap * sizeof(uint64_t)));
        CK(cudaMalloc((void **)&s->d_cnt, sizeof(unsigned int)));
        CK(cudaMallocHost((void **)&s->h_cnt, sizeof(unsigned int)));
    }
    return 0;
}

extern "C" struct gpu_ctx *gpu_create(int dev, const struct gpu_tables *t, uint64_t max_nseg, uint32_t cap)
{
    if (t->nsmall > GPU_MAX_SMALL || t->nlarge > (uint32_t)GPU_NT * GPU_KL) {
        snprintf(g_err, sizeof(g_err), "too many roots (small %u > %u or large %u > %u)",
                 t->nsmall, (unsigned)GPU_MAX_SMALL, t->nlarge, (unsigned)(GPU_NT * GPU_KL));
        return NULL;
    }
    struct gpu_ctx *c = (struct gpu_ctx *)calloc(1, sizeof(*c));
    if (c == NULL) {
        snprintf(g_err, sizeof(g_err), "out of memory");
        return NULL;
    }
    c->dev = dev;
    c->cap = cap;
    c->max_nseg = max_nseg;
    c->max_T8 = (uint32_t)((((max_nseg << GPU_GSEG_BITS) >> GPU_CPU_SEG_BITS) + 3) * GPU_T8_PER_SEG);
    if (create_impl(c, dev, t) != 0) {
        memcpy(g_err, c->err, sizeof(g_err));
        gpu_destroy(c);
        return NULL;
    }
    return c;
}

extern "C" int gpu_launch(struct gpu_ctx *c, int slot, const struct gpu_unit *u)
{
    char *errbuf = c->err;
    struct gpu_slot *s = &c->s[slot];
    if (u->nseg == 0 || u->nseg > c->max_nseg || u->nT8 > c->max_T8) {
        snprintf(errbuf, 256, "gpu_launch: bad unit size");
        return -1;
    }
    CK(cudaSetDevice(c->dev));
    /* 1ブロックの区間の個数: SM 数 × GPU_BLOCKS_PER_SM × GPU_WAVES 個以上のブロックになるように */
    uint64_t target = (uint64_t)c->sm * GPU_BLOCKS_PER_SM * GPU_WAVES;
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
    P.sub_n4 = (u->sub_th + 1u) * 0x01010101u;   /* GPU_SUBTRACT [ClaudeCode加筆] */
    P.sub_th = u->sub_th;
    P.T8 = s->d_T8;
    P.out = s->d_out;
    P.cnt = s->d_cnt;

    memcpy(s->h_T8, u->T8, u->nT8);
    CK(cudaMemcpyAsync(s->d_T8, s->h_T8, u->nT8, cudaMemcpyHostToDevice, s->st));
    CK(cudaMemsetAsync(s->d_cnt, 0, sizeof(unsigned int), s->st));
    sieve_kernel<<<(unsigned)grid, GPU_NT, GPU_SMEM_BYTES, s->st>>>(P);
    CK(cudaGetLastError());
    CK(cudaMemcpyAsync(s->h_cnt, s->d_cnt, sizeof(unsigned int), cudaMemcpyDeviceToHost, s->st));
    return 0;
}

extern "C" int gpu_wait(struct gpu_ctx *c, int slot, const uint64_t **out, uint32_t *n, int *overflow)
{
    char *errbuf = c->err;
    struct gpu_slot *s = &c->s[slot];
    CK(cudaSetDevice(c->dev));
    CK(cudaStreamSynchronize(s->st));
    unsigned int k = *s->h_cnt;
    *overflow = (k > c->cap);
    if (k > c->cap)
        k = c->cap;
    if (k > 0) {
        CK(cudaMemcpyAsync(s->h_out, s->d_out, (size_t)k * sizeof(uint64_t), cudaMemcpyDeviceToHost, s->st));
        CK(cudaStreamSynchronize(s->st));
    }
    *out = s->h_out;
    *n = k;
    return 0;
}

extern "C" void gpu_destroy(struct gpu_ctx *c)
{
    if (c == NULL)
        return;
    cudaSetDevice(c->dev);
    for (int i = 0; i < 2; i++) {
        struct gpu_slot *s = &c->s[i];
        if (s->st)
            cudaStreamSynchronize(s->st);
        cudaFree(s->d_T8);
        cudaFreeHost(s->h_T8);
        cudaFree(s->d_out);
        cudaFreeHost(s->h_out);
        cudaFree(s->d_cnt);
        cudaFreeHost(s->h_cnt);
        if (s->st)
            cudaStreamDestroy(s->st);
    }
    cudaFree(c->d_pat4);
    cudaFree(c->d_pat2_4);
    cudaFree(c->d_tk);
    cudaFree(c->d_sm_m);
    cudaFree(c->d_sm_t);
    cudaFree(c->d_sm_r);
    cudaFree(c->d_sm_add);
    cudaFree(c->d_lg_m);
    cudaFree(c->d_lg_t);
    cudaFree(c->d_lg_add);
    free(c);
}
