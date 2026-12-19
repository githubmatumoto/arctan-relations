# Makefile for sieve4n1
# last updated : 2026年12月18日 (JST)
# 記入者 : [ClaudeCode加筆] (新規作成)
# SPDX-License-Identifier: GPL-2.0-or-later

CC      ?= gcc
CFLAGS  ?= -O2 -march=native -Wall -Wextra
LDLIBS  = -lm -pthread
# CPU に合わせた調整用。bench.sh が推奨値を表示する [ClaudeCode加筆]
#   例: make TUNE="-DSEG_SIZE=65536u -DPATTERN_PRIMES=4 -DPATTERN_POW5=2"
TUNE    ?=

all: check-int128 sieve4n1 sieve4n1u sieve4n1lim complete_data

# __uint128_t が使えるかのチェック [ClaudeCode加筆]
check-int128:
	@echo 'int main(void){ __uint128_t a = 1; a <<= 100; return (int)(a >> 127); }' \
	  | $(CC) -x c -o /dev/null - 2>/dev/null \
	  || { echo "error: __uint128_t is not supported by $(CC)"; exit 1; }

sieve4n1: sieve4n1.c sieve4n1_common.h
	$(CC) $(CFLAGS) $(TUNE) -o $@ $< $(LDLIBS)

# 依頼内容7: x^2+u^2 のフルイ (同じソースを -DEXTENDED_SEARCH でコンパイル) [ClaudeCode加筆]
sieve4n1u: sieve4n1.c sieve4n1_common.h
	$(CC) $(CFLAGS) $(TUNE) -DEXTENDED_SEARCH -o $@ $< $(LDLIBS)

# max_prime=3733 限定版 (小型の配列を uint8_t、既定の方式 -t2) [ClaudeCode加筆]
sieve4n1lim: sieve4n1.c sieve4n1_common.h
	$(CC) $(CFLAGS) $(TUNE) -DLIMITED_SEARCH -o $@ $< $(LDLIBS)

# -f なしで生成したデータの素数一覧の復元 (シングルスレッド) [ClaudeCode加筆]
complete_data: complete_data.c sieve4n1_common.h
	$(CC) $(CFLAGS) -o $@ $< -lm

# sieve4n1lim の GPU (CUDA) 版 (試作)。all には含めない (CUDA Toolkit が必要) [ClaudeCode加筆]
#   make cuda                      → sieve4n1lim_cuda (このマシンの GPU 向け) と一致検査の基準 sieve4n1lim_sub
#   make cuda CUDA_ARCH=sm_80      → GPU を指定 (A100 = sm_80、RTX 30 系 = sm_86、RTX 40 系 = sm_89)
#   CUDA_ARCH を指定しなければ、GPU があれば native (nvcc がこのマシンの GPU の compute capability 向けに作る)、
#   GPU が無ければ (nvidia-smi で見つからなければ) sm_86。[ClaudeCode加筆] (2026-12-18。以前は sm_86 固定)
#   make gpuemu                    → sieve4n1lim_gpuemu (GPU 側を CPU で模擬。動作確認用)
NVCC      ?= nvcc
CUDA_ARCH ?= $(shell nvidia-smi -L > /dev/null 2>&1 && echo native || echo sm_86)
NVCCFLAGS ?= -O3 -arch=$(CUDA_ARCH) -lineinfo
GPU_TUNE  ?=
GPU_HDRS  = sieve4n1_common.h sieve4n1lim_gpu.h sieve4n1lim_kernel.h

cuda: sieve4n1lim_cuda sieve4n1lim_sub
gpuemu: sieve4n1lim_gpuemu sieve4n1lim_sub

sieve4n1lim_cuda: sieve4n1lim_cuda.c sieve4n1lim_gpu.cu $(GPU_HDRS)
	$(CC) -O2 -Wall -Wextra $(GPU_TUNE) -c -o sieve4n1lim_cuda_host.o sieve4n1lim_cuda.c
	$(NVCC) $(NVCCFLAGS) $(GPU_TUNE) -c -o sieve4n1lim_gpu.o sieve4n1lim_gpu.cu
	$(NVCC) $(NVCCFLAGS) -o $@ sieve4n1lim_cuda_host.o sieve4n1lim_gpu.o -lm -lpthread
	rm -f sieve4n1lim_cuda_host.o sieve4n1lim_gpu.o

sieve4n1lim_gpuemu: sieve4n1lim_cuda.c sieve4n1lim_gpu_emu.c $(GPU_HDRS)
	$(CC) $(CFLAGS) $(GPU_TUNE) -DGPU_EMULATION -o $@ sieve4n1lim_cuda.c sieve4n1lim_gpu_emu.c -lm -pthread

# フルイを引いていく実装 [ClaudeCode加筆] (2026-12-14)
# GPU 版の既定は引いていく実装 (GPU_SUBTRACT=1)。CPU 版 sieve4n1lim の既定は加算のまま。
#   make sieve4n1lim_sub      → CPU 版の引いていく実装 (-DSIEVE_SUBTRACT。GPU 版の一致検査の基準。make cuda でも作る)
#   make cuda-add             → sieve4n1lim_cuda_add (GPU 版の加算の実装、-DGPU_SUBTRACT=0)
#   make gpuemu-add           → sieve4n1lim_gpuemu_add (同、模擬版)
cuda-add: sieve4n1lim_cuda_add
gpuemu-add: sieve4n1lim_gpuemu_add

sieve4n1lim_sub: sieve4n1.c sieve4n1_common.h
	$(CC) $(CFLAGS) $(TUNE) -DLIMITED_SEARCH -DSIEVE_SUBTRACT -o $@ $< $(LDLIBS)

sieve4n1lim_cuda_add: sieve4n1lim_cuda.c sieve4n1lim_gpu.cu $(GPU_HDRS)
	$(CC) -O2 -Wall -Wextra $(GPU_TUNE) -DGPU_SUBTRACT=0 -c -o sieve4n1lim_cuda_add_host.o sieve4n1lim_cuda.c
	$(NVCC) $(NVCCFLAGS) $(GPU_TUNE) -DGPU_SUBTRACT=0 -c -o sieve4n1lim_gpu_add.o sieve4n1lim_gpu.cu
	$(NVCC) $(NVCCFLAGS) -o $@ sieve4n1lim_cuda_add_host.o sieve4n1lim_gpu_add.o -lm -lpthread
	rm -f sieve4n1lim_cuda_add_host.o sieve4n1lim_gpu_add.o

sieve4n1lim_gpuemu_add: sieve4n1lim_cuda.c sieve4n1lim_gpu_emu.c $(GPU_HDRS)
	$(CC) $(CFLAGS) $(GPU_TUNE) -DGPU_SUBTRACT=0 -DGPU_EMULATION -o $@ sieve4n1lim_cuda.c sieve4n1lim_gpu_emu.c -lm -pthread

clean:
	rm -f sieve4n1 sieve4n1u sieve4n1lim complete_data sieve4n1lim_cuda sieve4n1lim_gpuemu
	rm -f sieve4n1lim_sub sieve4n1lim_cuda_add sieve4n1lim_gpuemu_add

.PHONY: all clean check-int128 cuda gpuemu cuda-add gpuemu-add
