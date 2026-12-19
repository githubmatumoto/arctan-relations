# CHANGELOG

## 2026-12-18 (JST) gpu_sub_bench.sh: CUDA_ARCH の不一致を測定の前に検出 [ClaudeCode加筆]

- 依頼: gpu_sub_bench.sh も CUDA_ARCH の自動選択に対応する。gpu_sub_bench.sh も自分ではコンパイルしないため
  (make cuda cuda-add で作った 2 つのプログラムを実行する)、gpu_test.sh と同じ方針とした。CUDA_ARCH 自体は
  Makefile が `-arch=native` でこのマシンの GPU に合わせて選ぶ (2026-12-18 の Makefile の変更)。
- gpu_sub_bench.sh: 測定を始める前に、sieve4n1lim_cuda (引いていく実装) と sieve4n1lim_cuda_add (加算) を
  短い範囲 (1000000000〜1000100000) で 1 回ずつ実行し、この GPU で動くかを確かめる。失敗した場合は標準エラー出力を
  表示し、`no kernel image` が含まれていれば別の GPU 向けに作ったプログラムであることと作り直しのコマンド
  (`rm -f <add> <sub> && make cuda cuda-add`) を表示して終了コード 1 で止まる。
  従来は慣らしの実行でいきなり失敗し、エラーの意味が分かりにくかった。
- 確認 (RTX 3060): 既定 (native → sm_86) で作った 2 つのプログラムで gpu_sub_bench.sh 1 回が正常に終了
  (引く 0.363〜0.364 秒、加算 0.411〜0.432 秒 / 10^11 個)。sm_89 で作ったものでは上記の案内を表示して終了コード 1。
- README.md / README_en.md の 11.6 節と改訂の履歴に追記。

## 2026-12-18 (JST) Makefile の CUDA_ARCH を自動に、gpu_test.sh で CUDA_ARCH の不一致を案内 [ClaudeCode加筆]

- 依頼: gpu_test.sh も CUDA_ARCH の自動選択に対応する。gpu_test.sh は GPU 版を自分ではコンパイルしない
  (make cuda で作ったものを実行する) ため、依頼者と相談して Makefile 側を自動にする方針とした。
- Makefile: `CUDA_ARCH ?= $(shell nvidia-smi -L > /dev/null 2>&1 && echo native || echo sm_86)`。
  指定しなければ、GPU があれば nvcc の `-arch=native` (このマシンの GPU の compute capability 向け。
  GPU が複数なら全て)、GPU が無ければ従来の sm_86。`?=` なので GPU 版を作るときだけ評価される。
  `make cuda CUDA_ARCH=sm_80` などの指定は従来どおり。
- gpu_test.sh: 比べる CPU 版を選ぶための最初の実行で GPU 版が失敗し、`no kernel image is available` が出た場合は、
  別の GPU 向けに作ったプログラムであることと、作り直しのコマンド (`rm -f ... && make cuda`) を表示して止める。
- 確認 (RTX 3060): make cuda → -arch=native で sm_86 のコードが入り、gpu_test.sh 7 件 OK。
  sm_89 で作ったものでは、gpu_test.sh が上記の案内を表示して終了コード 1。模擬版 (gpuemu) の gpu_test.sh も 7 件 OK。
- README.md / README_en.md の 11.1 節、11.6 節、改訂の履歴に追記。

## 2026-12-18 (JST) gpu_profile.sh: CUDA_ARCH を自動で選ぶ [ClaudeCode加筆]

- 従来の既定は sm_86 固定で、A100 (sm_80) では CUDA_ARCH=sm_80 を指定しないとプログラムが動かなかった。
- CUDA_ARCH を指定しなければ、gpu_tune.sh と同じ方法 (nvcc -arch=native で作った小さなプログラムで
  cudaGetDeviceProperties を読む。CUDA から見た GPU 0) で compute capability を読み、sm_XY を選ぶ。
  読めない場合は警告を出して sm_86。選んだ値を "# GPU 0: 名前  CUDA_ARCH=sm_XY (auto)" と表示する。
- 確認 (RTX 3060): 自動で sm_86 を選んで測定できた (カーネル 929µs)。CUDA_ARCH=sm_80 の指定も従来どおり有効 (932µs)。
- README.md / README_en.md の 11.6 節と改訂の履歴に追記。

## 2026-12-18 (JST) gpu_tune.sh: 1 SM の上限を GPU から読む、CUDA_ARCH を自動で選ぶ [ClaudeCode加筆]

- 依頼: A100 でも動くかの確認と、gpu_tune.sh の上限を GPU から読み取るようにする。
- A100 での動作の確認 (実機なし):
  - `make cuda CUDA_ARCH=sm_80` は警告なしでコンパイルでき、レジスタ 56 (sm_86 と同じ)。
  - sm_80 のプログラムは sm_86 でも動くので、RTX 3060 で gpu_test.sh の一致検査 7 件を確認し全て OK。
  - sm_86 で作ったプログラムは sm_80 では動かないため、A100 では CUDA_ARCH=sm_80 で作り直す必要がある (README に記載)。
- gpu_tune.sh:
  - 段階1 の 1 SM のスレッド数 (1536)・共有メモリ (100KB)・ブロック数 (16) の上限と、1ブロックの予約分 (1KB) が
    sm_86 の固定値だったため、A100 (2048 スレッド・164KB) では 1 SM に 3〜4 ブロックなどの組を試せなかった。
    起動時に小さな CUDA のプログラム (nvcc -arch=native) で cudaGetDeviceProperties を読み、
    sharedMemPerMultiprocessor、reservedSharedMemPerBlock、maxThreadsPerMultiProcessor、maxBlocksPerMultiProcessor を使う。
    読めない場合は警告を出して従来の sm_86 の値を使う。
  - CUDA_ARCH を指定しなければ GPU 0 の compute capability から sm_XY を選ぶ (従来の既定は sm_86 固定)。
  - 最初に GPU 0 の名前・SM 数・上限・CUDA_ARCH を表示し、最後の最速の設定の行に CUDA_ARCH を含める。
- 確認 (RTX 3060): 読んだ値は 1536 スレッド・102400 バイト・予約 1024 バイト・16 ブロックで、段階1 の組は従来と同じ。
  A100 の値 (2048 スレッド・167936 バイト) では、区間 2^15・512 スレッドで 4 と 3 ブロック/SM を試す計算になる。
- README.md / README_en.md の 11.1 節と 11.6 節に A100 (sm_80) と自動の上限の説明を追加。

## 2026-12-17 (JST) RTX 3060 向けの調整の確認 (コードの変更なし) [ClaudeCode加筆]

- 環境: RTX 3060 (GA106、28 SM、sm_86、12GB、ドライバ 620.73、CUDA 13.5)。
- 既定の設定で 10^17 から 10^11 個: 0.359〜0.361 秒 (2.8×10^11 個/秒)。RTX 3080 (0.169 秒) の 2.13 倍。
- gpu_tune.sh (N=1e17、M=1000001e11、TASK_LIST="16 32 64" UNROLL_LIST="2 4" FUSE_LIST="2 4 8" WAVES_LIST="4 8"、計 50 設定):
  最速は既定の設定 (区間 2^15、512 スレッド、GPU_BLOCKS_PER_SM=1、TASK_HITS=32、UNROLL=2、FUSE_CHUNK=4) の 0.359 秒。
  段階1: 2^15/512/BPS2 0.380、2^16/1024 0.401、2^14/256/BPS5 0.420、2^15/1024 0.428 秒。
  段階2: FUSE_CHUNK=8 0.363、CHUNK=2 0.379、WAVES=8 0.372、UNROLL=4 0.417、TASK_HITS=16 0.426、64 0.434 秒。
- 上位の候補を交互に5回ずつ測り直し (平均): GPU_WAVES=2 0.358、GPU_SPB=32 0.361、既定 0.363 (1回目 0.373 を含む、
  2回目以降 0.360〜0.361)、FUSE_CHUNK=8 0.365、GPU_SPB=128 0.368、GPU_PAT2=0 0.396、2^16/1024 0.404、
  2^14/256/BPS5 0.424 秒。上位3つの差は 1% 以内で誤差の範囲のため、既定は変更しない。
- Nsight Compute (gpu_profile.sh、sudo 不要になった): カーネル 0.93ms、SM の発行 64%、L1 62%、L2 36%、DRAM 0.18%、
  L2 のヒット率 99.8%、占有率 64%、SM のクロック 1.77GHz。待ちの上位は分岐の解決、__syncthreads、long scoreboard、
  固定の待ちで、RTX 3080 と同じ傾向。メモリの帯域 (3060 は 360GB/s、3080 は 760GB/s) と L2 の容量 (3MB と 5MB) は
  律速になっていない。
- gpu_sub_bench.sh: 引く 0.359〜0.361 秒、加算 0.409〜0.425 秒 (引く方が約 12% 速い。3080 では約 10%)。
- README.md / README_en.md の 11.7 節に RTX 3060 の表を追加、改訂の履歴のコメントに追記。

## 2026-12-17 (JST) GPU 版: nvcc の警告 #550 (変数 src が未使用) を解消 [ClaudeCode加筆]

- sieve4n1lim_kernel.h の k_scan_next(): 引いていく実装 (GPU_SUBTRACT=1、既定) では第1のパターンを読まないため、
  ポインタ src を計算するだけで使っておらず、nvcc 13.5 で `warning #550-D: variable "src" was set but never used` が出ていた。
  src の宣言を `#if !GPU_SUBTRACT` の中に移し、引いていく実装では `(void)pbase;` とした (`(void)src;` は削除)。
  生成されるコードは変わらない。
- 確認 (新しい PC: Ryzen 7 5800X、RTX 3060、CUDA 13.5): make cuda / cuda-add / gpuemu / gpuemu-add を
  GPU_TUNE なし、GPU_FUSE_SCAN=0、GPU_GSEG_BITS=16、GPU_PAT2=0 でコンパイルし警告なし。
  RTX 3060 で gpu_test.sh (引く版・加算版) の一致検査 7 件ずつ全て OK。

## 2026-12-14 (JST) README.md / README_en.md の 11章 (GPU 版) を最終版の説明に書き直し [ClaudeCode加筆]

- 依頼: GitHub で公開した場合、一般の利用者は過去のリビジョンを取り出せないため、最終版 (引いていく実装) の仕様と
  比較用のスクリプトを本文に書き、加算の実装は補足とする。改訂の履歴は README.md のコメント内に書く。
- 11章の構成 (日本語・英語とも):
  11.1 コンパイル (make cuda / gpuemu / cuda-add)、11.2 使い方、11.3 候補の基準 (偶奇の初期値、37..3733 を引く、
  残り <= 90、取りこぼしが無い理由、値の範囲)、11.4 方式 (区間ごとの4段階)、11.5 調整用のマクロ (表)、
  11.6 動作確認と測定のスクリプト (gpu_test.sh、gpu_sub_bench.sh、gpu_tune.sh、gpu_profile.sh)、
  11.7 速度 (RTX 3080、10^17 以上の4範囲の引く/加算の時間と候補の数)、11.8 補足: 加算の実装 (GPU_SUBTRACT=0)。
- 改良版1〜7 と引いていく実装の経緯・測定値は、本文から HTML のコメント (`<!-- ... -->`、GitHub では表示されない) に
  「11章 (GPU 版) の改訂の履歴」として移した。
- 本文から外した記述: 改良版ごとの測定値の箇条、Nsight Compute の待ちの内訳、旧方式 (warp 単位、__vcmpgeu4) の説明
  (コメントの履歴と CHANGELOG に残る)。

## 2026-12-14 (JST) GPU 版の既定を引いていく実装 (GPU_SUBTRACT=1) に変更 [ClaudeCode加筆]

### 依頼
- RTX 3080 の測定 (下記 r2498 の節) で約 10% 速かったため、GPU 版のみ引いていく実装を既定にする。CPU 版 sieve4n1lim は加算のまま。

### 変更
- sieve4n1lim_gpu.h: GPU_SUBTRACT の既定を 0 → 1。-DGPU_SUBTRACT=0 で加算の実装 (改良版7 まで) になる。
  既定の sieve4n1lim_cuda の出力は sieve4n1lim ではなく sieve4n1lim_sub (CPU 版の引いていく実装) と一致する。
- Makefile:
  - `make cuda` / `make gpuemu` で一致検査の基準 sieve4n1lim_sub も作る。
  - cuda-sub / gpuemu-sub (sieve4n1lim_cuda_sub など) を削除し、加算の実装を作る cuda-add / gpuemu-add
    (sieve4n1lim_cuda_add、sieve4n1lim_gpuemu_add、-DGPU_SUBTRACT=0) を追加。
- gpu_test.sh: 比べる CPU 版を、GPU 版を短い範囲で実行したログの "# subtract sieve" の有無で自動で選ぶ
  (あれば sieve4n1lim_sub、無ければ sieve4n1lim。CPU_BIN で指定も可)。比べた CPU 版をログに表示。
- gpu_tune.sh: 環境変数 SUB (既定 1)。1 は sieve4n1lim_sub と比べ、0 は -DGPU_SUBTRACT=0 を付けて sieve4n1lim と比べる。
  引いていく実装は GPU_SCAN_HIBIT=1 が必要なので、SUB=1 では HIBIT=0 の組を省く。
- gpu_sub_bench.sh: 比べる2つを sieve4n1lim_cuda_add (加算) と sieve4n1lim_cuda (引く、既定) に変更 (`make cuda cuda-add`)。
- gpu_profile.sh は GPU_TUNE のみで作るので変更なし (既定で引いていく実装を測る)。
- sieve4n1lim_cuda.c の冒頭の説明、README.md / README_en.md の 11 章とファイル一覧を更新。

### 検証 (模擬版)
- `SPEED=0 ./gpu_test.sh ./sieve4n1lim_gpuemu` (既定 = 引く): 基準に sieve4n1lim_sub を自動で選び 7 件全て OK。
- `SPEED=0 ./gpu_test.sh ./sieve4n1lim_gpuemu_add` (加算): 基準に sieve4n1lim を自動で選び 7 件全て OK。
- gpu_tune.sh を nvcc の代わりに模擬版を作るスクリプトで SUB=1 / SUB=0 とも実行し、全設定が一致検査を通ることを確認。

## 2026-12-14 (JST) GPU 版: フルイを引いていく実装 (-DGPU_SUBTRACT=1、試作) [ClaudeCode加筆]

### 依頼
- CPU 版の引いていく実装 (-DSIEVE_SUBTRACT、r2497) を CUDA 版でも試作する。採用する場合も 10^17 以上で使う。

### 方式 (sieve4n1lim_gpu.h、sieve4n1lim_kernel.h、sieve4n1lim_cuda.c、sieve4n1lim_gpu.cu、sieve4n1lim_gpu_emu.c)
- マクロ GPU_SUBTRACT (既定 0 = 加算)。1 で CPU 版の sieve4n1lim_sub と同じ値を計算し、出力も一致する。
- 初期値: ホストが 32768 個ごとの区間 [lo, min(lo+32767, e)] について、区間の末尾 xh から
  偶数の x の初期値 ceil(2 log(xh^2+1)) + 64 と奇数の x の初期値 ceil(2 log(xh^2+1) - 2 log 2) + 64 を計算し
  (CPU 版の process_segment と同じ式)、従来の閾値の表 T8 の代わりに2バイトずつ渡す (GPU_T8_PER_SEG = 2)。
  カーネルは k_subinit() で語 (4バイト) の初期値を作る。x = L + 4w + b の偶奇は L0 + b で決まる (GSEG は偶数)。
- 区間の初期化: 初期値の語から第2のパターン (37,41,53、GPU_PAT2) を引く。第1のパターン (2,5^2,13,17,29) の
  コピー (L2 からの読み込み、1組 約 320KB) は行わない。第2のパターンの値は 24 以下、初期値は 64 以上なので借りは起きない。
  GPU_FUSE_SCAN=1 では k_scan_next() が次の区間の初期値を同様に書く。
- 根: atomicAdd を atomicSub に (K_ATOMIC_ADD マクロを切り替え。模擬版は -=)。
  各バイトは バイアス 64 - (切り上げの誤差の合計 < 55) > 0 に保たれるので、バイトの間の借りは起きない。
- 判定: 残り <= sub_th (= 64 + ceil(2 log d + 1) + 1 = 90、d = 5^2*13*17*29) が候補。
  語の判定は hasless の式 (v - (sub_th+1)*0x01010101) & ~v & 0x80808080 (sub_th+1 <= 128 なら、該当するバイトが
  あるときに限り 0 以外)。該当する語だけ k_hits() でバイトごとに v <= sub_th を調べる。
  加算版の最上位ビットの判定 (1命令) より 2 命令多いが、判定の段階は主にメモリの待ちなので影響は小さい見込み。
  (最上位ビットだけで判定するには初期値 + バイアスが 255 を超えない x < 約 5*10^16 が必要で、10^17 以上では使えない。)
- GPU_SUBTRACT=1 は GPU_SCAN_HIBIT=1 が必要 (#error)。ログに "# subtract sieve: ..." を出し、"# tune:" に GPU_SUBTRACT を追加。
- Makefile: sieve4n1lim_sub (CPU)、cuda-sub (sieve4n1lim_cuda_sub)、gpuemu-sub (sieve4n1lim_gpuemu_sub) を追加。
- gpu_test.sh: 比べる CPU 版を環境変数 CPU_BIN で指定可能に (既定 ./sieve4n1lim)。
- gpu_sub_bench.sh (新規): 10^17、10^18、10^19、2^64-10^11 から各 10^11 個を、加算版と引く版で交互に (既定3回) 実行し、
  フルイの時間と候補の数を表示する。

### 検証 (このPCには GPU が無いため模擬版と構文検査のみ)
- 模擬版 (sieve4n1lim_gpuemu_sub) と CPU 版 sieve4n1lim_sub の出力の一致:
  - `CPU_BIN=./sieve4n1lim_sub SPEED=0 ./gpu_test.sh ./sieve4n1lim_gpuemu_sub`: 7 件全て OK (10^9 付近は 137175 行、387056 行など)。
  - 設定 6 通り (既定、GPU_GSEG_BITS=16、GPU_FUSE_SCAN=0、GPU_PAT2=0、GPU_TASK_HITS=0、GPU_GSEG_BITS=13+GPU_PAT2=1) ×
    3 範囲 (10^9+1 からの奇数始まり、10^17+1 から、2^64 付近の末尾 3*10^8 個) で一致。-f (10^9 から 5*10^7 個) も一致。
- 加算版 (既定) の模擬版も gpu_test.sh 7 件全て OK (変更なし)。
- sieve4n1lim_gpu.cu を CUDA の宣言だけの代用ヘッダで g++ の構文検査 (既定と GPU_SUBTRACT=1 の各設定、警告なし)。
  nvcc でのコンパイルと RTX 3080 での測定は依頼者の環境で行う。

### RTX 3080 での測定 (依頼者、cuda-log.txt r2500)
- `CPU_BIN=./sieve4n1lim_sub SPEED=0 ./gpu_test.sh ./sieve4n1lim_cuda_sub`: 一致検査 7 件全て OK (模擬版と同じ行数)。
- `./gpu_sub_bench.sh` (各 10^11 個、交互に3回、フルイの時間):

  | 開始 | 加算 | 引く | 短縮 | 候補 (加算 → 引く) |
  |---|---|---|---|---|
  | 10^17 | 0.194 / 0.188 / 0.188s | 0.169 / 0.170 / 0.169s | 約 10% | 240 → 184 |
  | 10^18 | 0.189 / 0.187 / 0.187s | 0.167 / 0.168 / 0.169s | 約 10% | 37 → 31 |
  | 10^19 | 0.189 / 0.186 / 0.187s | 0.169 / 0.169 / 0.168s | 約 10% | 7 → 6 |
  | 2^64-10^11 | 0.188 / 0.186 / 0.187s | 0.170 / 0.169 / 0.169s | 約 10% | 7 → 4 |

- レジスタ 56、2 ブロック/SM、ローカルメモリ 0 (加算版と同じ)。
- CPU 版 (約 2〜4%) より効果が大きい。GPU では第1のパターンの L2 からの読み込みの待ちが大きかった
  (改良版7 の Nsight Compute で、閾値の判定 + 次のパターンの段階が待ちの標本の 36%、その大半がパターンの読み込み) ため。
- 10^17 以上では、GPU 版は引く実装の方が約 10% 速く、候補も少ない。

## 2026-12-14 (JST) sieve4n1lim: フルイを引いていく実装 (-DSIEVE_SUBTRACT、試作) [ClaudeCode加筆]

### 依頼 (CLAUDE.md「フルイを引いてく実装の可能性。」)
- uint8_t の表で、整数化した log を足すのではなく引いていく。初期値は奇数 x で log(x^2/2)*LOG_SCALE、偶数 x で log(x^2)*LOG_SCALE。
- パターン (5, 5^2, 13, 17, 29) はフルイにかけず、37..3733 のみ引く。パターンの最大値 d 以下 (少し緩める) なら候補。
- 効率が良ければ標準にし、加算の実装を削除したい。CUDA 版は対象外。

### 方式 (sieve4n1.c、-DLIMITED_SEARCH -DSIEVE_SUBTRACT のときのみ。既定のビルドは変更なし)
- 作り方: `make sieve4n1lim TUNE=-DSIEVE_SUBTRACT`。
- 区間の初期値は x の偶奇だけで決まる2周期の値 (パターンの memcpy をやめる)。
  偶数 x: ceil(2*log(xh^2+1)) + SUB_BIAS、奇数 x: ceil(2*log((xh^2+1)/2)) + SUB_BIAS (xh は区間末尾の x)。
  -O2 では自動ベクトル化されなかったので、AVX-512 (64バイト) / AVX2 (32バイト) の書き込みで埋める。
- 第1パス (配列・バケツ・QUEUE) の `+=` を `-=` に (マクロ SIEVE_OP)。引く値は従来と同じ ceil(2*log P)。
  パターン素数の P^1 (5 は 5^2 まで) のセルは従来どおり作らないので、13^2 や 5^3 などのセルは引かれる。
  そのため引かれずに残るのはパターン素数の部分 2^a*5^min(b,2)*13^min(c,1)*17^..*29^.. のみで、
  2 を初期値で除いた後の残りは必ず d = 5^2*13*17*29 = 160225 以下 (3733 以下の素数で割り切れる x の場合)。
- 判定: 残り <= SUB_BIAS + ceil(2*log d + 1) + SUB_MARGIN (= 64 + 25 + 1 = 90) を候補とする。
  AVX-512BW は `_mm512_cmple_epu8_mask`、AVX2 は min/cmpeq。
- 切り上げ・切り下げの検討:
  - 引く値を切り上げると、残りは真の値以下になり取りこぼしが無い (初期値の切り上げ +1 を判定値に含める)。
    ただし引き過ぎで下に折り返すおそれがあるので、バイアス SUB_BIAS=64 を足す。誤差はセル1個あたり 1 未満、
    セルは log(2^128)/log 5 = 55.1 個以下なので残り >= 64-55 > 0。初期値の上限は 178+64 = 242 <= 255。
    実測の最小値は 10^9 付近で 58、2^64 付近で 93 (折り返しなし)。
  - 切り下げ (-DSUB_FLOOR、比較実験用) は折り返さないが、誤差 (セルの個数分まで) の分だけ残りが大きくなり取りこぼす。
    10^9..3*10^9 で完全に分解できる x 180319 個中 506 個、10^12 付近で 15547 個中 75 個を取りこぼした。
    取りこぼさないには判定値をセルの個数 (最大 55) だけ緩める必要があり、切り上げ + バイアスと同じことになる。
- 最上位ビットによる判定 (bitmask): 「残り <= 判定値」⇔「最上位ビットが 0」にするにはバイアスを 127-25 = 102 にする必要があり、
  初期値 + バイアスが 255 を超えない x < 約 5*10^16 でしか使えない (それ以上は比較が必要)。
  CPU の uint8 版は AVX-512BW の符号なし比較 1 命令なので、bitmask にしても速くならない。実装していない。
- 加算との関係: C - (引いた和) <= D は (足した和) >= C - D と同じで、引くこと自体は加算と同じ費用。
  違いは (1) パターンの memcpy が2周期の値の書き込みになること、(2) 判定が「0.9*log(x^2+1)」から
  「パターン素数の積の最大値 d」に変わること、の2点。

### 測定 (このPC、AVX-512BW、max_prime=3733)
- 1スレッド、3*10^9 個の区間の時間 (sieve=):
  - 10^12 付近: 加算 1.388〜1.395s、引く 1.372〜1.380s (約 1% 速い)。候補 12715 → 40942 個。
  - 10^18 付近: 加算 1.386〜1.399s、引く 1.377〜1.381s (約 1% 速い)。候補 2 → 2 個。
  - 書き込みをベクトル化する前 (1バイト/8バイト単位) は逆に 3〜5% 遅かった。
- 8スレッドの候補の数 (-f なしの出力の行数) と complete_data で完全に分解できた数:

  | 範囲 | 加算の候補 | 引くの候補 | 完全に分解 (両方同じ) |
  |---|---|---|---|
  | 10^9 .. 3*10^9 | 203874 | 1910441 (9.4 倍) | 180319 |
  | 10^12 .. 10^12+2*10^10 | 85248 | 272318 (3.2 倍) | 15547 |
  | 10^15 .. 10^15+4*10^8 | 23 | 38 | 1 |
  | 2^64-10^10 .. 2^64-1 | 2 | 0 | 0 |

  完全に分解できる x の集合は加算と同じ (取りこぼしなし)。-f 付きの出力 (10^9..1.5*10^9) も加算と完全に一致した
  (第2パス後の正確な判定は従来どおり 0.9*log(x^2+1))。AVX2 / SIMD なしの版も AVX-512 版と出力が一致。
- complete_data の時間 (10^9..3*10^9): 加算 0.43s、引く 5.18s (出力ファイル 321KB → 3.2MB)。
  フルイ自体 (0.23s 程度) より後段の検査の方が大きくなる。

### 10^17 .. 2^64-1 での比較 (依頼者は 10^17 以上で実行する予定。10^17-1 までは別プログラムで計算済み)
- 1スレッド、3*10^9 個、各3回 (sieve=):

  | 開始 | 加算 | 引く | 候補 (加算 → 引く) |
  |---|---|---|---|
  | 10^17 | 1.417〜1.428s | 1.379〜1.388s (約 3% 速い) | 7 → 5 |
  | 10^18 | 1.401〜1.425s | 1.374〜1.390s (約 2% 速い) | 2 → 2 |
  | 10^19 | 1.427〜1.466s | 1.375〜1.388s (約 4% 速い) | 1 → 1 |
  | 2^64-3*10^9 | 1.398〜1.427s | 1.374〜1.378s (約 2% 速い) | 2 → 0 |

- 8スレッド、3*10^10 個 (加算と引くを交互に3回。各組の最初の1回はクロックが高く速く出るので除く):
  10^17: 加算 5.005〜5.139s、引く 4.912〜4.935s。2^64 付近: 加算 4.939〜5.038s、引く 4.821〜4.851s (約 2〜3% 速い)。
- 8スレッド、10^11 個 (complete_data で検査):

  | 開始 | 候補 (加算 → 引く) | 完全に分解 (両方同じ) |
  |---|---|---|
  | 10^17 | 240 → 184 | 5 |
  | 10^18 | 37 → 31 | 0 |
  | 10^19 | 7 → 6 | 0 |
  | 2^64-10^11 | 7 → 4 | 0 |

- この範囲では 0.9 基準の許容 (0.1*log(x^2+1) = 7.8〜8.9) に整数化の余裕 (判定値 -2、切り上げの誤差) が加わり、
  引く方の d 基準 (約 12、ただしパターン素数の部分を含む) と同程度かやや緩い。候補はむしろ引く方が少なく、
  complete_data の負担は増えない。完全に分解できる x の取りこぼしは無い。

### 結論
- 10^17 以上では、引く実装はフルイが約 2〜4% 速く、候補も同じか少ない。この範囲で使うなら引く実装の方が有利 (差は小さい)。
- 10^9 付近など小さい x では候補が大幅に増えるので不利 (上記)。
- 引くこと自体の得失は無い (加算と同型)。速くなった約 1% はパターンの memcpy を2周期の値の書き込みに替えた分。
- 判定が d = 160225 (log で約 12) 基準になるため、x が小さいほど候補 (壊れたデータ) が増える。
  0.9 基準では残りの許容が 0.1*log(x^2+1) (10^9 で約 4.1、2^64 で約 8.9) なので、x < 約 10^26 (実質全範囲) で引く方が緩い。
- 差が小さいため、依頼者の判断で加算の実装を標準のまま残す。引く実装はマクロ SIEVE_SUBTRACT を定義したときのみ有効
  (`make sieve4n1lim TUNE=-DSIEVE_SUBTRACT`)。

## 2026-12-13 (JST) GPU 版の改良版7: 閾値の判定と次の区間のパターンのコピーを1つの段階に (GPU_FUSE_SCAN) [ClaudeCode加筆]

### 背景 (改良版6 の測定、cuda-log.txt と ncu-report*)
- RTX 3080: 一致検査 7 件全て OK。10^11 個 0.204〜0.205s (4.90e11 x/s、sieve4n1lim 8スレッドの約 27.5 倍。改良版5 から約 3%)。
  gpu_tune.sh の最速は既定の設定の 0.199s (GPU_SCAN_HIBIT=0 は 0.205s)。レジスタ 63、2 ブロック/SM。
- Nsight Compute: カーネル 1.21ms → 1.15ms。待ちの標本は k_small 38%、パターンのコピー 26% (L2 の読み込みの待ち)、
  閾値の判定 15% (共有メモリの読み込みの待ち)、閾値の判定の前の `__syncthreads` 9%、k_large 6%、次の区間の位置 4%。

### 方式 (sieve4n1lim_kernel.h、sieve4n1lim_gpu.cu、sieve4n1lim_gpu_emu.c、sieve4n1lim_gpu.h)
- 閾値の判定でスレッド tid が読む語と、パターンのコピーで同じスレッドが書く語はどちらも w = tid + k*GPU_NT。
  よって「語 w を判定し、次の区間のパターンを語 w に書く」を同期なしで1つのループにできる。
- `k_scan_next()` を追加: GPU_FUSE_CHUNK 語分の次の区間のパターン (2つのパターンの和 + 閾値の補正 b) を先に
  グローバル (L2) から読み、その後で共有メモリの語を判定 (最上位ビット → まれに `k_hits()`) してパターンを書く。
  L2 の読み込みの待ちと判定が重なる。次の区間がブロックの最後を超える場合 (has_next = 0) は書かない
  (閾値の表の範囲外を読まないため)。
- カーネルの順序: 最初の区間のみ k_pattern → 同期 → [k_small + k_large → 同期 → k_scan_next → 同期] を繰り返す。
  区間あたりの `__syncthreads` は 3 回から 2 回。
- 改良版6 の k_scan の候補の出力部分を `k_hits()` に分け、k_scan と k_scan_next で共用。
- 調整用マクロ `GPU_FUSE_SCAN` (既定 1。0 なら改良版6 と同じ)、`GPU_FUSE_CHUNK` (1〜16、既定 4) を追加。
  GPU_FUSE_SCAN=1 は GPU_SCAN_HIBIT=1 が必要 (#error で検査)。
- 模擬版は判定のスレッドの順を逆にして、スレッドの間で語を共有していないことも確かめる。

### その他
- sieve4n1lim_cuda.c: `# tune:` の行に GPU_FUSE_SCAN、GPU_FUSE_CHUNK を出力。
- gpu_tune.sh: FUSE1 (既定 4)、FUSE_LIST (既定 "0 2 4 8"。0 = 一体化しない、c = GPU_FUSE_CHUNK=c) を追加。
  改良版6 の測定で最速でなかった GPU_SMALL_UNROLL=4 と GPU_SCAN_HIBIT=0 を既定の試す値から外した。

### 確認
- 模擬版で `SPEED=0 ./gpu_test.sh ./sieve4n1lim_gpuemu` の 7 件全て OK。
- 設定 9 通り (既定、CHUNK=1、3、区間 2^16 + 1024 スレッド + CHUNK 8、2^12 + 1024 スレッド (1スレッド 1 語)、
  2^13 + 256 スレッド + PAT2=0、GPU_FUSE_SCAN=0、GPU_SPB=1 (毎区間 has_next=0)、GPU_SPB=3 + 区間 2^16) ×
  5 範囲 (1e9 付近、1e15 付近、2^64 付近、閾値 T が 127→128、128→129 になる付近) で sieve4n1lim と一致。
- `.cu` は g++ と仮のヘッダで構文を確認 (GPU_FUSE_SCAN=0/1、GPU_SCAN_HIBIT=0)。gpu_tune.sh は仮の nvcc で確認。
  RTX 3080 では未測定。

## 2026-12-13 (JST) GPU 版の改良版6: 閾値の判定を最上位ビットで行う (GPU_SCAN_HIBIT) [ClaudeCode加筆]

### 背景 (改良版5 の測定、cuda-log.txt と ncu-report*)
- RTX 3080: 一致検査 7 件全て OK。10^11 個 0.211s (4.74e11 x/s、sieve4n1lim 8スレッドの約 26.6 倍。改良版4 から約 28%)。
  gpu_tune.sh の最速は既定の設定の 0.202s (GPU_SMALL_UNROLL 1: 0.244s、4: 0.223s。GPU_TASK_HITS 16, 64: 0.234s)。
  レジスタ 63 (2 ブロック/SM の上限 64 の直前)、ローカルメモリ 0。
- Nsight Compute: カーネル 1.70ms → 1.21ms、命令数 408M → 306M。待ちの標本は k_small 34%、パターンのコピー 23%、
  閾値の判定 20%、閾値の判定の前の `__syncthreads` 9%、k_large 6%、次の区間の位置 4%。
- 閾値の判定の `__vcmpgeu4` は sm_86 では専用の命令がなく、LOP3 などの複数の命令になっていた。

### 方式 (sieve4n1lim_kernel.h、sieve4n1lim_gpu.h)
- 依頼したい内容5 の「上位ビットが立っていたら一定の値を超えている」判定。調整用マクロ `GPU_SCAN_HIBIT` (既定 1) を追加。
- k_pattern: 各バイトに b = 128 - T (T > 128 なら 0) を足す (区間 2^16 では前半と後半で別の T)。
  T は閾値の表 T8 の値 (`k_thr()` を追加し、k_pattern と k_scan で共用)。
- k_scan: 語 v の v & 0x80808080 が 0 なら候補なし。0 でない語 (まれ) だけ、バイトごとに max(T, 128) 以上かを調べる。
  T <= 128 ならバイト = S + 128 - T >= 128 ⇔ S >= T、T > 128 なら b = 0 でバイト = S >= T。判定の結果は以前と同じ。
- 桁上がりしないこと: x の和 S は x^2+1 を割る P^n ごとに ceil(2 log P) <= 2 log P + 1 を足したものなので
  S <= 2 log(x^2+1) + N (N <= log(x^2+1)/log 5 + 1)。T = floor(1.8 log(lo^2+1)) - 2 (lo は 32768 個の区間の先頭)。
  x < 2^64 (log(x^2+1) <= 88.73) で S - T <= 0.2*88.73 + 55.1 + 1 + 3 ≈ 77 < 128。よって T <= 128 では S + b < 256。
  T > 128 (x が約 4.8×10^15 以上) では b = 0 で、S <= 233 < 256 (従来どおり)。
- `GPU_SCAN_HIBIT=0` で改良版5 までの `__vcmpgeu4` の方式。

### その他
- sieve4n1lim_cuda.c: `# tune:` の行に GPU_SCAN_HIBIT を出力。
- sieve4n1lim_gpu.cu / _emu.c: k_pattern に区間の番号 g を渡す。
- gpu_tune.sh: 段階2 で HIBIT_LIST (既定 "0 1") を試す。改良版5 の測定で最速でなかった値を既定の試す値から外した
  (TASK_LIST "32"、UNROLL_LIST "2 4")。
- README.md / README_en.md: 方式の 4. を更新、GPU_SCAN_HIBIT を追加。スクリプトの実行後は out000.txt が残らないため、
  レジスタ数などは gpu_tune.sh の各行と gpu_profile.sh の出力の `# kernel:` の行で確認する旨を追記。

### 確認
- 模擬版で `SPEED=0 ./gpu_test.sh ./sieve4n1lim_gpuemu` の 7 件全て OK。
- 設定 6 通り (既定、区間 2^16 + 1024 スレッド、2^12 + 256 スレッド、GPU_SCAN_HIBIT=0、2^16 + GPU_SCAN_HIBIT=0、
  PAT2=0 + TASK_HITS=0) × 6 範囲 (1e9 付近、1e15 付近、2^64 付近、閾値 T が 127→128 になる 4.8178834×10^15 付近、
  128→129 になる 6.36×10^15 付近、1.8×10^19 付近) で sieve4n1lim と一致。
  既定の設定で 10^17 と 10^19 から各 10^10 個 (T > 128) も一致。RTX 3080 では未測定。

## 2026-12-13 (JST) GPU 版の改良版5: 小さい根の P^n と増分をレジスタに、内側のループの展開 [ClaudeCode加筆]

### 背景 (改良版4 の測定、cuda-log.txt と ncu-report*)
- RTX 3080: 一致検査 7 件全て OK。10^11 個 0.288〜0.297s (3.37e11 x/s、sieve4n1lim 8スレッドの約 19 倍。
  改良版3 から約 5%)。gpu_tune.sh の最速は既定の設定の 0.276s (GPU_BLOCKS_PER_SM=2 は 0.287s)。
- Nsight Compute: カーネル 1.77ms → 1.70ms。待ちの標本は k_small の仕事 33%、閾値の判定の前の `__syncthreads` 18%、
  パターンのコピー 14%、閾値の判定 14%、次の区間の位置 9.5%、k_large 9%。
- 次の区間の位置は剰余が消えたが、sm_m と sm_r を区間ごとにグローバルから読み、読んだ値を使う命令に
  待ち (long scoreboard) が約 1600 標本集中していた。
- k_small の内側のループは当たり1回あたり 7 命令 (SHL, LOP3 ×2, IADD, ISETP, ATOMS, BRA) で、
  分岐の解決と固定の待ちが目立っていた。

### 小さい根の P^n と増分をレジスタに (sieve4n1lim_kernel.h、.cu、_emu.c)
- 1スレッドが次の区間の位置を計算する根は i = tid + s*GPU_NT (s < GPU_SPT = ceil(GPU_MAX_SMALL/GPU_NT)、
  既定 2)。k_init (ブロックの開始時) で mr[s] = P^n | r<<16 を読み込み、k_small ではそれを使う
  (P^n < GPU_GSEG <= 2^16、r < P^n なので 16bit ずつに収まる)。レジスタの増加は GPU_SPT 個。
- k_init と k_small の引数に mr を追加。CUDA 版はカーネルの局所配列 (添字が定数なのでレジスタ)、
  模擬版は gpu_ctx の mr[GPU_NT][GPU_SPT]。GPU_TASK_HITS=0 の k_small では使わない。

### 内側のループの展開 (sieve4n1lim_gpu.h、sieve4n1lim_kernel.h)
- 調整用マクロ `GPU_SMALL_UNROLL` (1〜8、既定 2) を追加。j + (U-1)*step < GSEG の間は U 回分の atomicAdd を
  1回の判定で行い、残りを1回ずつ行う。j < 2^16、step < 2^17 なので桁あふれしない。1 なら改良版4 と同じ。
- 既定の 2 は未測定 (gpu_tune.sh で 1, 2, 4 を比べる)。レジスタが 64 を超えると 1 SM 1 ブロックになるので、
  `# kernel:` の行の registers/thread と active blocks/SM も確認が必要。

### sieve4n1lim_cuda.c
- `# tune:` の行に GPU_SMALL_UNROLL を出力。

### gpu_tune.sh
- 段階1 は GPU_SMALL_UNROLL=UNROLL1 (既定 2)。段階2 で UNROLL_LIST (既定 "1 2 4") を試す。
- 既定の試す値から、毎回遅かった GPU_PAT2=0, 2 と GPU_TASK_HITS=0, 8 を外した (PAT2_LIST "3"、TASK_LIST "16 32 64")。
  環境変数で指定すれば従来どおり試せる。

### 確認
- 模擬版で `SPEED=0 ./gpu_test.sh ./sieve4n1lim_gpuemu` の 7 件全て OK。
- 設定 8 通り (UNROLL=1、4、8 + TASK 8、TASK_HITS=0、区間 2^12 + 256 スレッド + UNROLL 3、2^16 + 1024 スレッド + UNROLL 4、
  2^16 + 128 スレッド (GPU_SPT=5)、2^13 + PAT2=0 + TASK 16) × 3 範囲で sieve4n1lim と一致。
- `.cu` は g++ と仮のヘッダで構文を確認。gpu_tune.sh は仮の nvcc で小さい範囲を確認。RTX 3080 では未測定。

## 2026-12-13 (JST) GPU 版の改良版4: 次の区間の位置の剰余をなくす、GPU_BLOCKS_PER_SM の既定を 1 に [ClaudeCode加筆]

### 背景 (改良版3 の測定、cuda-log.txt と ncu-report*)
- RTX 3080: 一致検査 7 件全て OK。10^11 個 0.305〜0.315s (改良版2 の 0.418s から約 27% 短縮、sieve4n1lim 8スレッドの約 18 倍)。
  gpu_tune.sh の最速は GPU_BLOCKS_PER_SM=1 の 0.287s。GPU_TASK_HITS は 32 が最速 (0 = 改良版2 の方式は 0.390s)。
- Nsight Compute: カーネル 2.51ms → 1.77ms、命令数 559M → 412M、`__syncthreads` の待ち 5.0 → 3.0 サイクル/命令。
- 今回から得られた SASS の命令ごとの集計を処理の段階ごとにまとめると、待ちの標本は k_small の仕事 31%、
  k_small/k_large の後の `__syncthreads` 20%、パターンのコピー 13%、閾値の判定 13%、
  **次の区間の位置の計算 11%**、k_large 8%。次の区間の位置は m-1-(GSEG-1-o) mod m で、32bit の剰余
  (逆数の近似を含む 20 命令以上) を使っていた。また根 550 個を 512 スレッドで計算するため 38 スレッドだけが2回計算し、
  直後の `__syncthreads` の待ちも増やしていた。

### 次の区間の位置 (sieve4n1lim_kernel.h、sieve4n1lim_cuda.c、sieve4n1lim_gpu.h、.cu、_emu.c)
- 次の区間の位置は o' = (o - GSEG) mod m。根ごとの定数 r = (-GSEG) mod m (0 <= r < m) をホストで求めて表 `sm_r` にし、
  カーネルでは v = o + r (< 2m)、v >= m なら v - m とする (比較1回)。GPU_TASK_HITS=0 (改良版2 の方式) の
  warp 単位の根も同じ式に変更。表は gpu_tables / kparams の `sm_r` (uint32、小さい根の個数分) で、GPU に転送する。

### GPU_BLOCKS_PER_SM の既定 2 → 1 (sieve4n1lim_gpu.h)
- RTX 3080 の測定で 2 回 (r2469: 0.392s 対 0.418s、r2478: 0.287s 対 0.297s) とも 1 の方が速かった。
  どちらも実際に同時に動くブロックは 2 ブロック/SM で、違いは __launch_bounds__ によるレジスタの割り当てと
  1回の起動のブロック数 (SM 数 × GPU_BLOCKS_PER_SM × GPU_WAVES)。マクロの説明を「目安」に変更。
- gpu_profile.sh の GPU_TUNE の既定を `-DGPU_BLOCKS_PER_SM=1` から空 (既定の設定) に変更。

### 確認
- 模擬版で `SPEED=0 ./gpu_test.sh ./sieve4n1lim_gpuemu` の 7 件全て OK。
- 設定 7 通り (GPU_TASK_HITS=0、GPU_TASK_HITS=0 + GPU_MID=32768、GPU_TASK_HITS=8、区間 2^12 + 256 スレッド、
  2^16 + 1024 スレッド、2^13 + PAT2=0 + TASK 16、GPU_BLOCKS_PER_SM=2) × 3 範囲で sieve4n1lim と一致。
- `.cu` は g++ と仮のヘッダで構文を確認。RTX 3080 では未測定。

## 2026-12-13 (JST) GPU 版の改良版3: 小さい根の仕事を均等に割り当てる、gpu_profile.sh の行ごとの集計 [ClaudeCode加筆]

### 背景 (Nsight Compute の測定、ncu-report.txt)
- 依頼者の RTX 3080 で gpu_profile.sh (r2475、GPU_BLOCKS_PER_SM=1、1e15 から 2×10^9 個) を実行した結果:
  - ローカルメモリ 0 バイト (r2472 の修正が有効)、レジスタ 64、2 ブロック/SM。
  - 命令の発行は 50% のサイクルのみ (発行可能な warp は平均 0.88 個/スケジューラ)。ALU 38%、LSU 37%、
    L1 37%、L2 24%、DRAM 0.07% で、演算・メモリの帯域ではなく待ちで律速されている。
  - 待ちの内訳 (1命令あたり 15.5 サイクル): `__syncthreads` 5.0 (32%)、分岐の解決 2.9 (18%)、
    固定の待ち 2.6 (17%)、グローバルの読み込み 1.7 (11%)。
  - warp の中で有効なスレッドは平均 18.5/32 (分岐の不一致)。分岐の効率 87.5%。
  - 共有メモリの atomicAdd は 15.2M 命令で 45.1M wavefront (衝突 25.0M)。共有メモリ全体の余分な wavefront は 43% だが、
    共有メモリの経路の使用率は 23% で飽和していない。
  - グローバルへの書き込みの効率 8/32 バイトは候補の出力 (件数が少ない) なので影響はない。
- 根の表から1区間あたりの反復回数を数えると、k_small の最も重い warp は 103 回、平均 50 回、全スレッドに均等に
  配った場合 45 回。スレッド単位の根 (P^n >= 512) は P^n の昇順なので、先頭の warp に当たりの多い根
  (m≈512〜600、1区間 64 回) が集まり、末尾の warp は 0〜3 回で終わる。warp 単位の根 (82 個) の割り当ても
  warp ごとに 25〜40 回と偏る。これが `__syncthreads` の待ちと分岐の不一致の原因と判断した。

### sieve4n1lim_gpu.h
- 調整用マクロ `GPU_TASK_HITS` (既定 32) を追加。0 なら改良版2 の方式 (GPU_MID)。
- struct gpu_tables に仕事の表 `tk` (3 × ntk × GPU_NT 語) と `ntk` (1スレッドの仕事の個数) を追加。
  スレッド tid の k 番目の仕事は tk[(3k+0)*GPU_NT+tid] = a*P^n、tk[(3k+1)*GPU_NT+tid] = s*P^n (間隔)、
  tk[(3k+2)*GPU_NT+tid] = 根の番号 | 加算値<<16。同じ k の仕事が連続して並ぶので、warp の読み込みはまとまる。
  空きは a*P^n = GPU_GSEG (当たり無し)。

### sieve4n1lim_cuda.c (ホスト)
- `build_tasks()` を追加。根 i (P^n = m) の区間あたりの当たり h = GPU_GSEG/m を s = ceil(h/GPU_TASK_HITS) 個の仕事
  (a = 0..s-1。当たり o + (a + s*q)*m) に分け、見積もり h/s の大きい順に、合計の最も小さいスレッドへ割り当てる (LPT)。
  既定 (区間 2^15、512 スレッド) で仕事 1024 個、1スレッド 2 個、1スレッドの当たりは最大 51.7、平均 45.1
  (改良版2 は最も重い warp で 103 回)。
- `# tune:` の行に GPU_TASK_HITS と、仕事の個数・1スレッドの仕事の個数・当たりの最大と平均を出力
  (GPU_TASK_HITS=0 のときは従来どおり GPU_MID と warp/スレッド単位の根の個数)。

### sieve4n1lim_kernel.h
- GPU_TASK_HITS > 0 の k_small: 各スレッドが担当の仕事 k = 0..ntk-1 について、j = sin[i] + a*P^n から
  間隔 s*P^n で atomicAdd する。次の区間の位置は根 i ごとに1つのスレッド (i = tid, tid+GPU_NT, ...) が
  閉じた式 m-1-(GSEG-1-o) mod m で sout[] に書く (改良版の warp 単位の根と同じ式)。
- GPU_TASK_HITS = 0 では従来の k_small (GPU_MID で warp/スレッド単位) をそのまま使う。

### sieve4n1lim_gpu.cu / sieve4n1lim_gpu_emu.c
- 仕事の表を GPU に転送 (d_tk) して kparams に渡す / 解放する。模擬版はホストの表をそのまま使う。

### gpu_tune.sh
- 段階2 で GPU_MID の代わりに GPU_TASK_HITS (TASK_LIST、既定 "0 8 16 32 64"。0 は改良版2 の方式) を試す。
  段階1 は GPU_TASK_HITS=TASK1 (既定 32)。環境変数 MID1, MID_LIST は TASK1, TASK_LIST に変更。

### gpu_profile.sh
- ncu-report.txt のソースの部分は `--page source --csv --print-source cuda | head -200` で、.cu の先頭 200 行の
  ソースの文字だけ (数値の列なし) が出ており、カーネル本体 (sieve4n1lim_kernel.h) の行ごとの数値が得られなかった。
- `--print-source cuda` と `--print-source sass` の CSV の全体を `出力名-cuda.csv`、`出力名-sass.csv` に保存し、
  出力名.txt には「Warp Stall Sampling (All Samples)」の多い順の上位 60 行 (割合、命令数、共有メモリの余分な
  wavefront、分岐の不一致などの列) を python3 で表示する。数値の列が無い場合は列名の一覧を表示する。
  python3 が無い場合は CSV の先頭を表示する。既存の出力の検査に2つの CSV を追加。

### 確認
- 模擬版 (sieve4n1lim_gpuemu) で `SPEED=0 ./gpu_test.sh ./sieve4n1lim_gpuemu` の 7 件全て OK。
- 設定 8 通り (GPU_TASK_HITS=1/8/64/0/1000、区間 2^12 + 256 スレッド、2^16 + 1024 スレッド、2^13 + PAT2=0 + TASK 16) ×
  3 範囲 (1e9+7..1.2e9+1、1e15 から 1e9 個、2^64 付近) で sieve4n1lim と一致。
- `.cu` は g++ と仮のヘッダで構文を確認 (カーネルの起動の <<<>>> 以外)。gpu_profile.sh は仮の nvcc / ncu で確認。
- RTX 3080 での速度は未測定 (gpu_test.sh と gpu_profile.sh の実行をお願いしたい)。
- 注意: 区間 2^12 + 256 スレッドでは仕事の大きさ 32 に対して平均の当たりが 11 回と少なく、最大 29.9 回と偏る。
  小さい区間では GPU_TASK_HITS を小さくする必要がある (gpu_tune.sh で確認)。

## 2026-12-13 (JST) gpu_profile.sh: 新しい ncu の結果ファイル (.ncu-repz) に対応 [ClaudeCode加筆]

- 依頼者の環境の ncu は結果を圧縮形式 `prof.ncu-repz` で書くため、`prof.ncu-rep` をコピーする所で失敗していた。
  また失敗しても処理を続け、エラーのみの ncu-report.txt を作って `# saved:` と表示していた。
- 結果ファイルを prof.ncu-rep と prof.ncu-repz の順に探し、見つかった方を `出力名.ncu-rep` / `出力名.ncu-repz` に
  コピーし、それを --import に使う。見つからない場合やコピーに失敗した場合はエラーで終了する。
- 既存の出力の検査に `出力名.ncu-repz` を追加。仮の ncu (.ncu-repz を書く) で動作を確認。


## 2026-12-13 (JST) GPU 版のローカルメモリの修正と Nsight Compute 用スクリプト gpu_profile.sh [ClaudeCode加筆]

### 背景
- 改良版2 (r2469) の RTX 3080 での測定: 既定で 10^11 個 0.418s (2.39e11 x/s、sieve4n1lim 8スレッドの 13.4 倍)。
  第2のパターンは約 2%、区間 2^16 は効果なし。atomicAdd の回数・区間の大きさ・ブロック数を変えても速さが
  ほとんど変わらないため、推測での改良をやめ、Nsight Compute で待ちの原因を測ることにした (依頼者の指示)。
- gpu_tune.sh の出力で、全ての設定にローカルメモリ 16 バイト (local=16) が使われていた。

### sieve4n1lim_gpu.cu
- 小さい根の位置2組を指すポインタの配列 `uint16_t *soff[2]` を変数 cur で選んでいたため、配列がローカルメモリに
  置かれていた (改良版2 で動的な共有メモリにした際に入った)。先頭のポインタ soff0 に cur*GPU_MAX_SMALL を足す形に変更。
  計算の内容は変わらない。

### gpu_profile.sh (新規)
- GPU_TUNE (既定 -DGPU_BLOCKS_PER_SM=1、gpu_tune.sh で最速) で一時ディレクトリにコンパイル (-lineinfo) し、
  `ncu --set full --import-source yes -k sieve_kernel -c 1` で最初のカーネル起動 (1ユニット、約 11.4 億個) を測定。
  範囲は 1e15 から 2×10^9 個 (カーネル2回分)。--import-source が無い古い ncu では外して再実行。
- 結果を `出力名.ncu-rep` にコピーし、`ncu --import ... --page details --print-details all` (各セクションの表) と
  `--page source --csv --print-source cuda` (ソースの行ごとの集計、先頭 200 行) を `出力名.txt` に保存。
- 作成中に範囲の既定値 M を 1e18+2e9 と書き誤り、確認の実行 (仮の nvcc / ncu による CPU 模擬) が巨大な範囲になったため
  途中で停止した。M を 1000002e9 (= 1e15+2e9) に修正。


## 2026-12-13 (JST) GPU 版の改良版2: GPU_MID の既定 512、区間 2^16、第2の初期値パターン (37,41,53) [ClaudeCode加筆]

### 背景
- 改良版 (r2466) の RTX 3080 での測定: 既定 (GPU_MID=1024) で 10^11 個 0.448s (2.22e11 x/s、sieve4n1lim
  8スレッドの約 12.5 倍)。gpu_tune.sh で最速は GPU_MID=512 の 0.412s。区間 2^14, 2^13 は遅く (0.504s, 0.780s)、
  1 SM のブロック数を増やしても効果がなかった (区間ごとの固定の作業の割合が大きいと推定)。
- 依頼者の指示で (a) GPU_MID の既定を 512 に、(b) 区間 2^16 を可能に、(c) 第2の初期値パターンを追加。

### (a) GPU_MID の既定 1024 → 512 (sieve4n1lim_gpu.h)

### (b) 区間 2^16 (GPU_GSEG_BITS=16) を可能に
- 共有メモリを静的な配列から動的な確保 (extern __shared__、GPU_SMEM_BYTES = 区間 + 小さい根の位置2組) に変更。
  64KB は静的な共有メモリの上限 48KB を超えるため。cudaFuncAttributeMaxDynamicSharedMemorySize を設定し、
  起動時と cudaOccupancyMaxActiveBlocksPerMultiprocessor に GPU_SMEM_BYTES を渡す。
- 閾値の表: 従来は GPU の区間の番号を GPU_T8_SHIFT (= 15 - GPU_GSEG_BITS) で右シフトして引いていた。
  区間の位置 (gseg << GPU_GSEG_BITS) を 2^15 で割った番号で引く形に一般化し (GPU_T8_SHIFT を削除、
  GPU_CPU_SEG_BITS=15 を追加)、区間 2^16 では前半 (語 < 8192) と後半で別の閾値を使う。
  ホストは表の最初の番号 c0 を struct gpu_unit で渡し、最後の番号は「最後の GPU の区間の末尾」を含むようにした。
- 小さい根の位置 (uint16) は P^n < 65536 なので区間 2^16 でも収まる。

### (c) 第2の初期値パターン (GPU_PAT2、既定 3)
- 37, 41, 53 (5,13,17,29 の次の 4n+1 型素数) の先頭 GPU_PAT2 個の P^1 を、根の代わりに周期 37*41*53 = 80401 の
  パターンで扱う。k_pattern で第1のパターンと語ごとに足す (値は 29 以下と 24 以下で、和はバイトに収まり桁上がりしない)。
- x 1個あたりの atomicAdd が 2/37+2/41+2/53 ≈ 0.14 回 (全体の約 16%) 減る代わりに、4x ごとに語の読み込みが1回増える。
- 37^2 などの P^n (n>=2) は従来どおり根として扱う。
- パターンの 0..3 バイトずらした4組は、従来 GPU 側 (.cu と模擬版) でそれぞれ作っていたのを、ホスト側
  (make_shift4) で作って struct gpu_tables (pat4, pat2_4) で渡す形にした。
- kparams に step = GSEG mod period、step2 = GSEG mod period2 を追加 (区間ごとの pbase の更新。周期が区間より
  短い場合 (GPU_PAT2=1 の 37 など) にも正しい)。

### その他
- ログ: pattern primes に " + 37,41,53"、tune の行に GPU_PAT2、kernel の行の共有メモリは GPU_SMEM_BYTES。
- GPU_MID=0 のときの「常に偽の比較」の警告を回避。
- gpu_tune.sh: 段階1 の区間を 14 15 16 に、段階2 を GPU_MID (256,512,1024) × GPU_PAT2 (0,2,3) に変更
  (GPU_WAVES は 4 のみ。前回の結果で 8 は遅かったため)。

### 検証 (模擬版)
- gpu_test.sh の一致検査 7 件が全て OK (既定の設定)。
- 区間/スレッド数/GPU_MID/GPU_PAT2 の組 (16/512/512/3, 16/1024/1024/0, 16/256/256/2, 15/512/512/1, 13/256/0/3,
  12/512/32768/2, 14/512/512/0) で、1e9+7..1.2e9+1、1e15 から 10^9 個、2^64-1e9..2^64-1 で sieve4n1lim と一致。
  16/512/512/3 と 13/256/0/1 は 2^64-1e10..2^64-1 (2 件) でも一致。
- .cu は仮のヘッダで区間 2^15 と 2^16 の g++ の構文検査のみ。gpu_tune.sh は仮の nvcc で流れを確認。


## 2026-12-13 (JST) GPU 版の改良 (小さい根のスレッド単位の処理) と調整用スクリプト gpu_tune.sh [ClaudeCode加筆]

### 背景
- RTX 3080 での測定 (r2463): 一致検査は全て OK、1.27×10^11 個/秒で sieve4n1lim (8スレッド) の約 7 倍。
  ただし 1 SM・1 クロックあたり約 1 個で、机上の見積もり (7〜13 個) の 1/10 程度だった。
- 原因の候補: (1) 共有メモリの atomicAdd の衝突・待ち、(2) P^n > 1024 の小さい根 (約 390 個) は1区間の当たりが
  32 回未満で warp の多くの lane が空回り、(3) 1 SM に 2 ブロック (1024 スレッド) しか置けず待ち時間を隠せない。
- 依頼者の指示で、(2)(3) に対する改良と、設定値を一通り試すスクリプトを作成した。

### カーネルの変更 (sieve4n1lim_kernel.h)
- k_small: 小さい根の先頭 nsw 個 (P^n < GPU_MID) は従来どおり warp 単位、残り (P^n >= GPU_MID) は
  1スレッドが1つの根を受け持ち、off, off+P^n, ... に加算して、次の位置 (最後の位置+P^n-GSEG) を書く。
  2つの処理は同じ __syncthreads() の区間で行う (warp 単位の根を処理し終えた warp から順にスレッド単位の根に進む)。
- 新しいマクロ GPU_MID (既定 1024。0 なら全てスレッド単位、GSEG 以上なら全て warp 単位 = 試作版と同じ)。

### その他の変更
- sieve4n1lim_gpu.h: GPU_MID を追加。GPU_KL の既定を ceil(2560/GPU_NT) に (大きい根の個数は区間 2^12..2^15 で
  2504..2534。GPU_NT を変えたとき GPU_KL を合わせる必要がなくなった)。GPU_MAX_SMALL を 1024 → 576
  (小さい根は 526..556 個。共有メモリを 4KB → 2.3KB に減らし、区間を小さくしたときに 1 SM のブロックを増やせる)。
  struct gpu_tables に nsw を追加。API に gpu_kernel_info() (1 SM に置けるブロック数、レジスタ数、ローカルメモリ) を追加。
- sieve4n1lim_gpu.cu: 共有メモリを最大に取る設定 (cudaFuncAttributePreferredSharedMemoryCarveout =
  cudaSharedmemCarveoutMaxShared) を追加。gpu_kernel_info() は cudaOccupancyMaxActiveBlocksPerMultiprocessor と
  cudaFuncGetAttributes で求める。
- sieve4n1lim_cuda.c: 小さい根を P^n の昇順に並べ替えて nsw を求める。ログに `# tune:` (調整用マクロの値、
  warp 単位とスレッド単位の根の数) と `# kernel:` (ブロック数/SM、レジスタ数、ローカルメモリ、共有メモリ) の行を追加。
- sieve4n1lim_gpu_emu.c: nsw と gpu_kernel_info() に対応。
- 作成中に、warp 単位のループの上限を nsmall のままにして、スレッド単位の根を2回加算する誤りがあった
  (模擬版の一致検査で候補の配列があふれて発見、修正済み)。

### gpu_tune.sh (新規)
- 段階1: GPU_GSEG_BITS (13,14,15) × GPU_NT (256,512,1024) × GPU_BLOCKS_PER_SM
  (共有メモリ 100KB/SM とスレッド 1536/SM の上限から求めた最大値とその1つ下) を GPU_MID=1024 で測定。
- 段階2: 段階1 の最速の組で GPU_MID (0,256,512,2048,4096,32768) × GPU_WAVES (4,8) を測定。
- 各設定は gcc (ホスト側) と nvcc (.cu) で一時ディレクトリにコンパイルし、1e9..1.2e9 で sieve4n1lim と出力が
  一致することを確かめてから、1e15 から 10^11 個のフルイの時間 (out000.txt の sieve=) を REPEAT 回測って最小値をとる。
- 速い順の表と、最速の設定の `make cuda GPU_TUNE="..."` を表示。試す値は環境変数で変更できる。

### 検証 (模擬版)
- gpu_test.sh の一致検査 7 件が全て OK。
- 模擬版を GPU_GSEG_BITS/GPU_NT/GPU_MID の組 (13/256/0, 14/1024/32768, 15/128/256, 12/512/4096, 14/256/1024) で
  コンパイルし、1e9+7..1.2e9+1 (28304 件) と 1e15 から 10^9 個 (56 件) で sieve4n1lim と一致。
- gpu_tune.sh は nvcc の代わりに模擬版をコンパイルする仮の nvcc で、段階1・2 と表示までの流れを確認。
- .cu は仮のヘッダで g++ の構文検査のみ (nvcc でのコンパイルと RTX 3080 での速度は未確認)。


## 2026-12-12 (JST) sieve4n1lim の GPU (CUDA) 版 sieve4n1lim_cuda を試作 [ClaudeCode加筆]

### 背景
- CUDA 移植の検討 (RTX 3080 想定) で、共有メモリに区間を置く方式なら CPU 4コアの 10〜30 倍程度と見積もった。
  依頼者が RTX 3080 を用意できるため、まず sieve4n1lim (uint8、u=1、max_prime=3733) の CUDA 版を試作した。
- 作成した PC には NVIDIA の GPU も CUDA Toolkit も無いため、GPU 側を CPU で模擬する版も作り、
  計算手順の正しさはそれで確かめた。RTX 3080 での動作・速度は未確認。

### 新規ファイル
- `sieve4n1lim_gpu.h`: ホスト側と GPU 側の間の API (gpu_count, gpu_info, gpu_create, gpu_launch, gpu_wait,
  gpu_destroy, gpu_error) と調整用マクロ (GPU_GSEG_BITS=15, GPU_NT=512, GPU_BLOCKS_PER_SM=2, GPU_WAVES=4,
  GPU_SPB=64, GPU_KL=8, GPU_MAX_SMALL=1024)。
- `sieve4n1lim_kernel.h`: カーネル本体。CUDA ブロックの処理を __syncthreads() で区切った段階ごとの関数
  (k_init, k_pattern, k_small, k_large, k_scan) に分け、CUDA 版と模擬版で同じソースを使う。
- `sieve4n1lim_gpu.cu`: CUDA の実装 (カーネル sieve_kernel、メモリ確保、ストリーム2本の作業領域)。
- `sieve4n1lim_gpu_emu.c`: 同じ API の CPU 模擬。段階ごとに tid = 0..GPU_NT-1 を順に実行する。
  CUDA ではブロックの実行順が不定なので、模擬ではブロックを逆順に実行し、出力が順不同でも正しく扱えることを確かめる。
- `sieve4n1lim_cuda.c`: ホスト側 (引数、根とパターンの作成、ユニットの割り当て、ログ、出力、-f の素因数分解)。
  sieve4n1.c から必要な関数 (parse_num、powmod32、hensel_lift、build_roots/build_pattern 相当、
  output_candidate) を写した。
- `gpu_test.sh`: sieve4n1lim との一致検査 (既定と -f、7範囲) と速度測定 (各 10^11 個、3範囲)。

### カーネルの方式
- 区間 GSEG = 32768 個の x を uint8_t で共有メモリ (32KB) に置く。uint8 の値は 32bit 語に4つ詰め、
  加算は 32bit の atomicAdd に (add << 8*b) を足す。LOG_SCALE=2 で和の上限は約 233 < 256 なので
  バイト間の桁上がりは起きない (sieve4n1lim の直接比較と同じ根拠)。
- 1ブロック (512 スレッド) が連続した最大 GPU_SPB=64 区間を順に処理する。1 SM に 2 ブロック (共有メモリ約 36KB/ブロック)。
- ブロック開始時 (k_init): 各根の最初の位置 (L mod P^n から) を求める。64bit の割り算はここだけ。
- 区間ごと:
  1. k_pattern: 初期値パターン (2, 5^2, 13, 17, 29、周期 320450) を GPU のメモリからコピー。
     区間の先頭 mod 周期 が4の倍数とは限らないので、0..3 バイトずらしたパターン4組 (約1.4MB) を用意し、
     32bit 語単位で読む。
  2. k_small: P^n < 32768 の根 (556 個)。1つの warp が1つの根を受け持ち、lane i が off + (i+32j)·P^n に加算。
     次の区間の位置 m-1-((GSEG-1-off) mod m) を別の配列に書く (同じ warp の他の lane がまだ読むため、
     共有メモリ上の位置の配列を2組にして区間ごとに入れ替える)。
  3. k_large: P^n > 32768 の根 (2504 個)。区間に高々1回しか当たらないので、各スレッドが最大 GPU_KL 個の根の
     次の位置をレジスタに持ち、位置 < GSEG なら加算して位置 += P^n - GSEG、そうでなければ位置 -= GSEG。
  4. k_scan: 4バイトずつ __vcmpgeu4 で閾値と比べ、候補の x を atomic カウンタで出力用の配列に書く。
- 閾値 T8: sieve4n1lim -t2 は n から数えた 32768 (SEG2_SIZE) 個ごとの区間の先頭の x で T8 を決める。
  GPU 版もホストで同じ計算 (log(lo^2+1)*0.9*2 の floor - 2) をして表にし、GPU に渡す。GPU の区間は
  n から数えた 2^GPU_GSEG_BITS 個ごとなので、必ず1つの CPU の区間に含まれる。これにより既定の出力
  (粗い判定の候補 x:.) が sieve4n1lim と完全に一致する。

### ホスト側
- 第1引数のスレッド数 = GPU を操作するホストのスレッド数。スレッド k は GPU (k-1) mod GPU数 を使い、
  out%03d.dat に出力する (complete_data がそのまま使える)。
- 範囲をユニット (GPU 0 の SM 数 × 2 × 4 × 64 区間。RTX 3080 では 68×512 区間 = 約 11.4 億個) に分け、
  スレッドが atomic カウンタで取る。範囲が狭い場合はスレッド数で等分する。
- 各スレッドは作業領域2組 (ストリーム2本) を交互に使い、次のユニットを GPU で計算している間に、
  前のユニットの候補を qsort して出力する (ユニットの順に処理するので各ファイル内は x の昇順)。
- 候補の配列の大きさ: ユニットの x の個数 / 256 (最低 65536)。n >= 10^9 での候補の割合は 1.5×10^-4 以下。
  超えた場合はエラーで終了する (out000.txt に正常終了の行は書かれない)。
- -f: 候補 x について、x mod p で割れる素数を探し、x^2+1 を 128bit で割って重複度を求める
  (フルイのセルと同じく P^n < 2^64 の n まで)。正確な判定 (float の log の和 > log(x^2+1)*0.9) と出力は
  sieve4n1.c と同じ。log の和の加算順は CPU 版 (当たった順) と異なり素数の昇順なので、判定の境界ちょうどの x では
  float の丸めで結果が変わる可能性がある (CPU 版の -t1 と -t2 の間でも同様。検査した範囲では一致)。
- ログ: GPU の名前・SM 数・Compute Capability・メモリ、根の数 (小さい/大きい)、ユニットの大きさ、
  `# speed: x/s`、正常終了の行 `# exit status: normal end`。GPU のエラーは `# error:` と標準エラーに出して終了。

### Makefile
- `make cuda` → sieve4n1lim_cuda (CUDA_ARCH ?= sm_86、NVCCFLAGS ?= -O3 -arch=$(CUDA_ARCH) -lineinfo)。
  ホスト側は gcc、.cu は nvcc でコンパイルし nvcc でリンク。
- `make gpuemu` → sieve4n1lim_gpuemu (-DGPU_EMULATION、gcc のみ)。
- どちらも all には含めない。GPU_TUNE で調整用マクロを渡せる。clean と svn:ignore に追加。

### 検証 (模擬版 sieve4n1lim_gpuemu)
- sieve4n1lim と出力 (並べ替え後) が一致: 1e9..1.1e9 (15003 件)、1e9+7..1.3e9+1 (2スレッド、41091 件)、
  1e12..1.01e12 (42558 件)、1e15..1.00002e15 (1112 件)、2^64-1e10..2^64-1 (2 件)、
  -f: 1e9..1.1e9 (13487 件) と 2^64 付近。各ファイルが x の昇順であること、正常終了の行も確認。
- 調整用マクロを変えた版 (GPU_GSEG_BITS=13、GPU_NT=256、GPU_KL=12、GPU_SPB=7、SM 数 3) でも一致
  (閾値の表の対応 GPU_T8_SHIFT と、ユニット・ブロックの端の処理の確認)。
- complete_data で模擬版の出力を処理できることを確認 (normal 13487 件は sieve4n1lim と同じ)。
- .cu は nvcc が無いため、CUDA の宣言を模した仮のヘッダで g++ の構文検査のみ行った。


## 2026-12-12 (JST) complete_data (-f なしで生成したデータの素数一覧の復元) を追加、out000.txt に正常終了の行 [ClaudeCode加筆]

### 背景 (依頼内容)
- `-f` なしで実行した sieve4n1* の出力 (`x:.` / `x/u:.`) から素数一覧を復元するプログラム complete_data がほしい。
- 計算が正常に終わったかを判定できるよう、sieve4n1* は正常終了時に out000.txt の最終行へ終了を示す行を書く。
- ファイル名 out000.txt と終了を示す行は、マクロ/ヘッダファイルで共有する。

### 依頼者との確認事項
1. 終了を示す行は他のログ行と揃えて `#` 付きの `# exit status: normal end` とした。
2. out000.txt の max_prime (`# threads=` の行の `max_prime=`) と引数が異なる場合は、警告を出して続ける。
3. 出力 (normal.dat / broken.dat) は x (同じ x なら u) の昇順に並べ替える。
4. README.md / README_en.md に complete_data の章 (10章) を追加。

### 新規ファイル: sieve4n1_common.h
- sieve4n1.c と complete_data.c で共有する定義:
  `LOG_FILE` ("out000.txt")、`DAT_FILE_FMT` ("out%03d.dat")、`MAX_THREADS` (999)、
  `EXIT_STATUS_LINE` ("# exit status: normal end")、`MAX_PRIME_MIN` (101)、`MAX_PRIME_LIMIT` (65536)。
- これらの定義を sieve4n1.c から削除し、`#include "sieve4n1_common.h"` に置き換えた (値は変わらない)。

### sieve4n1.c の変更
- 子スレッドの出力ファイルを閉じるとき、`ferror()` も検査するようにした (以前は fclose の失敗のみ)。
  失敗した場合は `# error: writing outNNN.dat failed` をログに出し、io_error を立てる。
- ログの最後 (`# time:` の次) に、io_error が無い場合のみ `# exit status: normal end` を出力する。
- out000.txt 自体の書き込みエラー (ferror / fclose の失敗) は標準エラーに出し、終了コード 1 とする。
  出力ファイルの書き込みエラーがあった場合も終了コード 1 (以前はどちらも 0 で終了していた)。
- フルイの処理や出力 (outNNN.dat) は変更なし。

### 新規ファイル: complete_data.c (プログラム complete_data、シングルスレッド)
- 使い方: `complete_data スレッド数 max_prime`、`-h` でヘルプ。ヘルプと引数のエラーは sieve4n1 と同様に、
  LC_ALL / LC_MESSAGES / LANG が ja で始まれば日本語、それ以外は英語。
- 処理の順序:
  1. 引数の検査 (スレッド数 1〜999、max_prime 101〜65536)。
  2. normal.dat / broken.dat が既に存在すればエラー (入力を読む前に検査。作成時も O_EXCL で作る)。
  3. out000.txt があれば、空行を除いた最終行が `# exit status: normal end` か検査し、違えばエラー。
     `# threads=` の行の `max_prime=` の値が引数と異なれば警告 (標準エラー) を出して続ける。
     out000.txt が無ければ検査しない。
  4. out001.dat 〜 outNNN.dat を全て読む (無ければエラー)。受け付ける行は `x:.` と `x/u:.` のみ (空行は無視)。
     `:` の後が数字で始まる行 (-f 付きのデータ) は「-f 付きで生成したデータが含まれています」、
     その他の形式の誤りもファイル名と行番号を付けてエラーで停止する。x, u は 2^64-1 まで。
  5. 全ての行を x, u (同じなら入力のファイル番号・行番号) の昇順に qsort で並べ替える。
  6. x^2+u^2 (u が無い行は u=1) を __uint128_t で計算し、2 と max_prime 以下の 4n+1 型素数で割る
     (x^2+u^2 を割る奇素数は gcd(x,u)=1 なら 4n+1 型のみ)。各素数 p について
     (x mod p)^2 + (u mod p)^2 ≡ 0 (mod p) を 64bit で判定し、割れる場合のみ 128bit の割り算を行う。
  7. 残りが 1 なら normal.dat に `x:p1,...,pn.` (u があれば `x/u:...`、-f の出力と同じ形式)。
     残りがあれば broken.dat に `外れ率:ファイル名:行数:x:p1,...,残りの値.`。
     外れ率 = log(残り)/log(x^2+u^2) * 100 を `%.2f` で出力 (当初 1- を付けていたが依頼者の訂正により削除) (long double の logl で計算)。
     残りの値は 128bit の10進で出力。
  8. broken.dat の最後と標準出力に `# total:`、`# normal: 件数 (割合%)`、`# broken: 件数 (割合%)`。
- 終了コード: 正常 0、エラー 1 (書き込みエラーも 1)。

### Makefile
- `all` に complete_data を追加。sieve4n1 / sieve4n1u / sieve4n1lim は sieve4n1_common.h にも依存。
- complete_data のターゲット (`$(CC) $(CFLAGS) -o complete_data complete_data.c -lm`)、clean にも追加。
- svn:ignore に complete_data を追加。

### 検証
- sieve4n1 (4スレッド, 1e12 から 1e7 個)、sieve4n1u (u=7, 3スレッド, 1e9 から 1e7 個)、
  sieve4n1lim (2スレッド, 1e9 から 1e8 個) を -f なしで実行し complete_data を実行。
  normal.dat は同じ範囲を -f 付きで実行した出力 (並べ替え後) と完全に一致した。
  sieve4n1 / sieve4n1u は全件 normal、sieve4n1lim は 15003 件中 1516 件が broken
  (log の倍率が粗いための余分な候補。-f 付きの出力 13487 件と normal の件数が一致)。
- 外れ率を手計算で確認 (例: 1000144582, 残り 4153 → 20.10)。normal.dat / broken.dat が x の昇順であることを確認。
- エラーの確認: normal.dat が既にある、最終行が無い out000.txt、outNNN.dat が無い、-f 付きのデータ、
  不正な行、引数の範囲外。max_prime が out000.txt と異なる場合の警告。out000.txt が無い場合は検査なしで動作。
- out000.txt の最終行が `# exit status: normal end` であることを sieve4n1 / sieve4n1u / sieve4n1lim で確認。

## 2026-12-12 (JST) struct sievel_cell の log_prime (float) を整数の加算値 add に置き換え [ClaudeCode加筆]

### 背景 (依頼者の指摘)
- log_prime (float) をそのまま使っていたのは -t0 (デバッグ用) のみで、-t1/-t2 では使うたびに
  to_slot() (LOG_SCALE 倍して切り上げ) で整数に変換していた:
  配列で直接フルイにかけるセル (P^n <= SEG_SIZE) は区間ごとにセル1つにつき1回、QUEUE のセルは当たるたびに1回。
  バケツ (-t2) は登録時に変換済みの値を持っていた。

### 変更内容 (sieve4n1.c)
- struct sievel_cell と struct root の `float log_prime` を削除し、`slot_t add` (= to_slot(log P)) を追加。
  slot_t が uint16 / uint8 なら整数、SLOT_BITS=32 (float 版) なら float。構造体の大きさは 24 バイトのまま。
- build_roots() で根を作るときに1回だけ to_slot() で変換する。push_first()、place_cells_bucket()、
  buckets_add_cell() は add をそのまま受け渡す。
- 第1パス: 配列のセルは `c->add`、QUEUE のセルは `slot[i] += c.add` (to_slot() の呼び出しをなくした)。
- -t0 (run_queue_only): log(P) を毎回計算する代わりに、正確な判定用に既にある log の表 logtab[P] (float) を引く
  (引数 logtab を追加)。log(P) を毎回呼ぶより速く、値は従来の log_prime と同じ (float)log(P)。
- slot_t と to_slot() の定義 (SLOT_BITS / LOG_SCALE / LANE_* のブロック) を構造体の定義より前に移動した。

### 動作確認
- r2455 版と出力が一致: sieve4n1 (1e9..1.1e9, 1e15..+2e8 は max_prime 65536、2^64 付近は 1000、1e15..+1e8 は 3733)、
  sieve4n1u (u=7)、sieve4n1lim、float 版 (-DSLOT_BITS=32)。それぞれ -t0/-t1/-t2、-f あり/なし。
- 速度 (1スレッド、1e15 から、AC 電源、旧版と交互に3回の最小値): sieve4n1 -t1 2.134s → 2.119s、
  -t2 2.187s → 2.207s、sieve4n1lim -t2 0.947s → 0.928s、-t0 (2e7 個) 1.915s → 1.929s。いずれも誤差の範囲で、
  遅くなっていない (-t0 も表を引くため遅くならない)。

## 2026-12-12 (JST) max_prime=3733 限定版 sieve4n1lim を追加 (uint8 の配列) [ClaudeCode加筆]

### 背景・検討 (CLAUDE.md「max_primeを限定した場合の最適化の再考」)
- max_prime を 3733 (4n+1 型素数 256 個) に限定し、u=1 の場合について、特に uint8_t の配列が使えるかを再検討した。
- 以前 uint8 を不採用にした理由: 和が 256 で折り返すことを前提に `(和 − T) mod 256 < 128` で判定したため、
  T より 128 以上小さい和の x も候補になり、10〜80 倍遅くなった (LOG_SCALE=8)。
- 新しい方式: LOG_SCALE を 2 にすれば和は 255 を超えない。各当たりの加算値は ceil(2·log P) < 2·log P + 1、
  当たりの数は 1 (素数2) + log(x^2+1)/log 5 <= 56 なので、和 < 2·log(2^128) + 56 = 233.4。
  折り返しがないので v >= T の符号なし比較で判定でき、AVX-512BW では 64 要素ずつ判定できる (uint16 は 32 要素)。
  この上限は max_prime に依存しない。
- 試作の測定 (1スレッド、2e9 個、3回の最小値、AC 電源、max_prime=3733):
  | | -t1 | -t2 |
  |---|---|---|
  | uint16 (sieve4n1) | 1.32s | 1.03s |
  | uint8 (試作) | 1.05s | 0.95s |
  1e9, 1e12, 1e15, 2^64 付近で同じ傾向。uint8 で区間 32KB (-t1) 1.02s、-t2 の SEG2_BITS=14/16/17 は遅い。
  パターンは 4_2 (2,5^2,13,17,29) が引き続き最速 (3_1, 4_3, 5_1, 5_2 と比較)。
- max_prime=65536 で uint8 を使った場合: -t1 2.15s → 1.98s、-t2 2.16s → 2.19s と効果が小さいため、
  sieve4n1 (uint16) は変更しない。max_prime=3733 では大きい素数の QUEUE の処理が減り、配列の処理の割合が
  増えるため uint8 の効果が大きい。
- その他: 素数の番号が 8 ビットに収まるが、使えるのは -f の第2パスのみで既定の速度には効かない。

### 変更内容 (sieve4n1.c)
- マクロ `LIMITED_SEARCH` を定義したときのみ有効。プログラム名 `sieve4n1lim`。EXTENDED_SEARCH との同時指定は #error。
  - `LIM_MAX_PRIME` (3733)。max_prime が 3733 以外ならエラー (日本語/英語)。
  - SLOT_BITS の既定を 8 にする (-DSLOT_BITS=16 で uint16 にもできる)。
  - 既定の方式を -t2 にする (`int method = 2`)。
  - ヘルプ: max_prime の説明 (3733 のみ、uint8 の配列)、既定の方式の表示 (-t2 に "(既定)") をマクロ
    H_MAXP_*, H_DEF1_*, H_DEF2_* で切り替える。
- SLOT_BITS=8 の処理を作り直した (sieve4n1lim 以外でも -DSLOT_BITS=8 で使える。旧方式は削除):
  - LOG_SCALE の既定を 8 から 2 に変更。
  - 粗い候補判定: 折り返し前提のバイアス方式をやめ、`v >= T8` (T8 = floor(閾値·LOG_SCALE) − 2) の直接比較にした。
    AVX-512BW (`_mm512_cmpge_epu8_mask`、64要素)、AVX2 (`max_epu8` と `cmpeq`、32要素)、それ以外は1要素ずつ。
    新しいマクロ SCAN_SIMD8 (512 / 256 / 0)。-DNO_SIMD で無効化。
  - main() で LOG_SCALE·log(2^128) + 56 <= 255 を検査し、超える場合はエラー終了 (LOG_SCALE を -D で変えた場合)。
  - ログの `threshold scan=` に `AVX-512BW (uint8 compare)` などを表示。
- uint16 版のコメントの uint8 に関する記述を整理。冒頭コメントに sieve4n1lim の概要を追加。

### その他
- Makefile: `sieve4n1lim` ターゲット (`-DLIMITED_SEARCH`) を追加。`make` で3つとも作る。clean も対象に追加。
- svn:ignore に sieve4n1lim を追加。
- bench.sh:
  - オプション `-L`: sieve4n1lim を測定する (`-DLIMITED_SEARCH` でビルド、パターンの大きさの計算は 1 バイト/要素、
    max_prime は 3733 のみ)。推奨値の表示は `make clean; make sieve4n1lim TUNE="..."`、実行例は `./sieve4n1lim ...`。
  - n, m に指数形式 (例 1e15) を指定できるようにした (従来は数字のみの検査でエラーになっていた)。
  - ヘルプ (日本語/英語) を更新。
- README.md / README_en.md: 9章「sieve4n1lim」を追加。コンパイルの節、ファイル一覧を更新。

### 動作確認
- -f の出力が sieve4n1 (max_prime=3733) と完全に一致: sieve4n1lim (AVX-512)、AVX2 ビルド (-mno-avx512bw)、
  SIMD なしビルド (-march=native なし)、-DSLOT_BITS=16 ビルドの各 -t0/-t1/-t2 で、1e9..1.1e9、1e12..+1e8、
  1e15..+1e8、2^64 付近。既定の出力は -f の x を全て含む (取りこぼしなし)。
- 判定係数 0.6 のテスト用ビルド (-DTHRESHOLD_RATIO=0.6) で候補を増やし、2^64 付近 (45 件) と 1e15 付近 (2610 件) で
  同様に一致を確認 (AVX-512 と SIMD なし)。
- max_prime=65536, 3000 はエラー (日本語/英語)、-DLOG_SCALE=3.0f はエラー終了、EXTENDED_SEARCH との同時指定は #error。
- sieve4n1 (uint16) と sieve4n1u の出力は r2450 版と一致 (1e15 付近、-t1/-t2、-f あり/なし)。
- 速度 (AC 電源、3回の最小値、max_prime=3733、1e15 から): 1スレッド 2e9 個 sieve4n1 -t1 1.32s / -t2 1.03s、
  sieve4n1lim -t1 1.05s / -t2 0.95s。4スレッド 8e9 個 sieve4n1 -t2 1.28s、sieve4n1lim -t2 1.17s。
- `bench.sh -L -m basic -r 1 -g 65536 -b 15 -p 4_2 -j "1 4" 1e15 1000000200000000 3733` で推奨値と
  `make sieve4n1lim TUNE=...` が表示されることを確認。-L で max_prime=65536 はエラー。

## 2026-12-12 (JST) max_prime の下限を 101 に変更 [ClaudeCode加筆]

### 背景
- 小さい素数は小型の配列の初期化 (初期値パターン) に使うため、max_prime の最小値を 101 とする
  (依頼者の指示。CLAUDE.md も「最小101。最大2^16。」に修正済み)。

### 変更内容
- sieve4n1.c (sieve4n1 / sieve4n1u):
  - 新しいマクロ `MAX_PRIME_MIN` (101)。max_prime が 101 未満ならエラー
    (`max_prime は 101 以上 65536 以下の整数で指定してください` / `max_prime must be an integer in [101, 65536]`)。
  - ヘルプ (日本語/英語) の max_prime の説明を「101 以上 65536 以下」に変更。
  - 不要になったコードの削除: パターン素数の個数 `npat` を `np < PATTERN_PRIMES ? np : PATTERN_PRIMES`
    (p≡1 mod 4 の素数が PATTERN_PRIMES 個より少ない場合、つまり max_prime < 37 の場合の処理) から
    `PATTERN_PRIMES` に簡略化した。max_prime >= 101 なら素数表の先頭は必ず 5,13,17,29,37 (以下 41,53,...)
    なので、パターン素数 (最大5個: 5,13,17,29,37) は常に揃う。
- bench.sh: ヘルプの max_prime の説明を「101 以上 65536 以下」に変更。
- README.md / README_en.md: 引数の表の max_prime の説明に下限 101 と理由を記載。

### 影響の調査
- 小さい max_prime に依存していたのは上記の npat の1か所のみ。ログの `pattern primes=` の表示
  (npat > 1 ? ",13" ... の条件) は PATTERN_PRIMES (0〜5, -D で変更可) に合わせるため残した。
- 初期値パターンの素数 2,5,5^2,13,17,29 (PATTERN_PRIMES=4 の既定) は全て max_prime 以下になり、
  「max_prime 以下の素数でフルイにかける」という仕様と常に一致する (従来は max_prime < 29 などで npat が
  減っていたため、こちらも矛盾はなかった)。
- -t0 は従来どおりパターンを使わない (npat=0)。
- max_prime = 101 付近では、n >= 10^9 (x^2+1 >= 10^18) で 101 以下の素数だけで分解できる x は極めてまれで、
  1e9..2e9 でも出力は 0 件だった (仕様どおりで、プログラムの問題ではない)。
- 以前の動作確認で使っていた max_prime=13, 100 などの条件は使えなくなった。

### 動作確認
- max_prime=100, 65537 はエラー (日本語/英語)、101 は受け付ける。
- r2450 版と、-t0/-t1/-t2、-f あり/なし、max_prime=101, 1000, 65536、範囲 1e9..2e9 で出力が一致。
  sieve4n1u (u=7, 1e15..1e15+1e8, max_prime=101, 65536, -t1/-t2) も一致。
- -DPATTERN_PRIMES=0 と 5 のビルドでも r2450 版と出力が一致 (max_prime=101, 65536)。

## 2026-12-12 (JST) フルイの開始値 n の下限を 10^9 に変更 [ClaudeCode加筆]

### 変更内容
- sieve4n1.c (sieve4n1 / sieve4n1u):
  - 新しいマクロ `N_MIN` (10^9)。第2引数 n が 10^9 未満ならエラー
    (`n は 10^9 以上 2^64-1 以下の整数 (または 1e15 のような指数形式) で指定してください` /
    `n must be an integer in [10^9, 2^64-1] (or in a form like 1e15)`)。`1e9` も指定できる。
  - ヘルプ (日本語/英語) の n の説明を「10^9 = 1000000000 以上」に変更。
- bench.sh: ヘルプの n の説明を「10^9 以上」に変更。
- README.md / README_en.md:
  - 引数の表の n の説明を変更。
  - 例を 10^9 付近の実際の出力に差し替え (従来の 2..20 や u=2 の 3..17 の例は実行できなくなったため):
    既定の出力 `sieve4n1 2 1e9 1000010000 65536`、`-f` の出力 `sieve4n1 -f 1 1e9 1000010000 65536`、
    sieve4n1u の `-f 1 1e9 1000010000 65536 2`、ログの例。
  - 粗い判定の説明を「n >= 10^9 では正確な判定とほぼ同じ集合になる」に変更。

### 最適化方針の再検討 (n >= 10^9 による影響)
- 粗い判定 (区間先頭の閾値): 区間内の閾値の変化は log で 2·SEG_SIZE/x <= 1.3e-4 程度になり、
  正確な判定とほぼ一致する。x が小さいときの余分な候補 (2..1e6 で約25% 増、max_prime が小さいと数千倍)
  はなくなる。確認: 1e9..1e9+2e5 (max_prime 65536、x^2+1 および u=2,15,511) と 1e9..2e9 (max_prime 1000)
  で既定の出力と -f の出力の x が完全に一致。
- 折り返し検査 (all_cand): uint16 では n >= 10^9 で起きない。安全策として残した (コストは区間ごと1回の計算のみ)。
- uint8 の配列: 不採用の理由は log の和の幅 (最大 88.7) が uint8 に収まらないことで、x の下限とは無関係のため
  引き続き不採用。
- 配列の大きさ、パターン素数、-t1/-t2、スレッドへの割り当て、第2パスの省略: x の下限に依存しないため変更なし。
  -t1/-t2 の優劣は x の大きさで変わる (1e12 付近は -t1、1e15 付近は -t2) ので、範囲に合わせて bench.sh で選ぶ。
- LOG_SCALE (256) は 512 程度まで上げられる (和 − T の幅が小さくなるため) が、粗い判定がすでに正確な判定と
  ほぼ一致しているため効果が小さく、変更しない。
- sieve4n1u の「x > u」の検査は u < 512 なので常に成り立つが、害はないので残した。
- CLAUDE.md の出力フォーマットの例 (2:5. 〜 9:2,41.) と依頼内容7の例 (3/2:13. 〜) は、n >= 10^9 のため
  このプログラムでは再現できない。

### 動作確認
- n=999999999 と n=2 はエラー (日本語/英語)、n=1e9 は受け付ける。
- 1e9..1e9+2e5 (m=1000200000) で総当たり (Python の試し割り) と照合:
  x^2+1 と x^2+u^2 (u=2, 15, 511) の -t0/-t1/-t2 の -f の出力が完全に一致し、既定の出力の x も一致。

## 2026-12-12 (JST) フルイの範囲を n <= x < m に変更 (終了値 m を含まない) [ClaudeCode加筆]

### 背景
- 他のプログラムの都合により、第3引数 m を「終了値 (含まない)」とし、フルイの範囲を m-1 までにする
  (依頼者の指示。CLAUDE.md も「m-1までがフルイの範囲。n < m。」に修正済み)。

### 変更内容
- sieve4n1.c (sieve4n1 / sieve4n1u):
  - 引数の検査 (n >= 2、m <= 2^64-1、n < m) の後で、内部の終了値 e を m-1 にする。以降の処理
    (ブロック分割、フルイ、オーバーフロー回避の判定) は従来どおり閉区間 [s, e] で行うため変更なし。
    n < m なので範囲は空にならない (n = m-1 なら x = n の1個)。最大の x は 2^64-2 になる。
  - 新しい変数 m_arg (指定された m、ログ表示用)。
  - ログの行を `# threads=... n=... m=... max_prime=...  (sieve range: n <= x <= m-1 の値)` にした。
  - ヘルプ (日本語/英語): `(n <= x < m)`、m の説明に「m は含まず m-1 までをフルイにかける」を追加。
- bench.sh: 個数を m-n+1 から m-n に変更 (1秒あたりの x の個数の計算に使用)。ヘルプの範囲を `n..m-1`、
  m の説明に「m は含まない」を追加。
- README.md / README_en.md: `(n ≤ x < m)`、m の説明、ブロックの説明の範囲 `n..m-1`。
  例の引数を、従来と同じ範囲になるよう `sieve4n1 2 2 21 65536` (x=2..20)、
  `sieve4n1u -f 1 2 18 65536 2` (x=3..17) に変更し、ログの例も新しい形式にした。

### 影響
- 従来と同じ範囲を処理するには m に「従来の e + 1」を指定する。従来の e = 2^64-1 (x = 2^64-1 を含む)
  は指定できなくなった (m の上限が 2^64-1 のため、最大の x は 2^64-2)。
- ログの `n=... m=...` の行に `(sieve range: ...)` が付いた。

### 動作確認
- `sieve4n1 -f 1 2 20 65536` の出力が x=19 まで、`2 3` は x=2 のみ、`2 2` はエラー (n < m)。
- -t0/-t1/-t2、-f あり/なしで、新版の `2 1000000` と r2437 版の `2 999999`、新版の
  `18446744073700000000 18446744073709551615` と r2437 版の `... 18446744073709551614` の出力が一致。
- sieve4n1u `-f 1 2 17 65536 2` の最後の行が 15/2 (x=16 は gcd(16,2)≠1、x=17 は範囲外)。
- `bench.sh -m basic -r 1 -t 1 -g 65536 -p 4_2 -j 1 2 1000002 100` で count=1e+06 と表示されることを確認。

## 2026-12-12 (JST) 引数の名前を s, e から n, m に変更 [ClaudeCode加筆]

### 背景
- 指数形式 "仮数e指数" の `e` と、終了値の引数名 `e` がヘルプ上で紛らわしいため (依頼者の指摘)、
  開始値を n、終了値を m と表記する。

### 変更内容 (表記のみ。動作は変更なし)
- sieve4n1.c (sieve4n1 / sieve4n1u):
  - ヘルプ (日本語/英語): 使い方 `スレッド数 n m max_prime` / `threads n m max_prime`、
    説明 `(n <= x <= m)`、引数の説明 `n`, `m`、`n < m`、指数形式の説明 `n, m は指数形式...`。
  - 引数エラーのメッセージ: `n は 2 以上...`, `m は 2^64-1 以下...`, `n < m となるように...`
    (英語も `n must be ...`, `m must be ...`, `n must be less than m.`)。
  - ログ: `# threads=... s=... e=... max_prime=...` を `# threads=... n=... m=... max_prime=...` に変更。
  - ソース内の変数名 s, e (範囲の開始・終了) は変更していない (表示のみの変更。parse の箇所に
    「第2引数 n (変数 s)、第3引数 m (変数 e)」とコメントを追加)。
- bench.sh: ヘルプ (日本語/英語) の引数名と範囲 `n..m`、ログ `# n=... m=...`、推奨値の表示
  `(n=... m=... max_prime=...)` を変更。内部の変数名 S, E は変更なし。
- README.md / README_en.md: `(n ≤ x ≤ m)`、使い方、引数の表、指数形式の説明、ログの例、ブロックの説明の
  範囲 `n..m` を変更。
- 過去の CHANGELOG / LOG の記載 (s, e 表記) はそのまま。

### 影響
- out000.txt のログの `s=`, `e=` が `n=`, `m=` になったため、ログをこの名前で読み取る外部のスクリプトが
  あれば修正が必要。bench.sh は `# time:` 行のみを読むため影響なし。

### 動作確認
- ヘルプ (日本語/英語)、エラーメッセージ (`n < m`、`n must be ...`)、ログの `n=2 m=20` を確認。
- bench.sh の構文検査 (bash -n) とヘルプ表示を確認。

## 2026-12-12 (JST) 引数 s, e で指数形式 "仮数e指数" を受け付ける [ClaudeCode加筆]

### 変更内容 (sieve4n1.c、sieve4n1u も同じ)
- 新しい関数 parse_num(): 10進の整数、または "仮数e指数" (`e` / `E`) を解析する。
  - 仮数は 0〜2^64-1 の整数 (parse_u64 で解析。符号・空白・小数点は不可)。
  - 指数は 0〜19 の整数 (符号不可)。
  - 仮数×10^指数 を __uint128_t で1桁ずつ計算し、2^64-1 を超えた時点でエラー。
  - CLAUDE.md の最低限の仕様 (仮数 1〜2^64-1、指数 0〜19、プラス記号なし) を満たす。
    仮数 0 も受け付けるが、s >= 2、s < e の検査でエラーになる。
- 第2引数 s、第3引数 e の解析を parse_u64() から parse_num() に変更。
  スレッド数、max_prime、u は従来どおり整数のみ。
- s, e のエラーメッセージに「(または 1e15 のような指数形式)」/「(or in a form like 1e15)」を追加。
- ヘルプ (日本語/英語) に指数形式の説明を追加。
- README.md / README_en.md の引数の説明に指数形式を追加。

### 動作確認
- 受け付ける例: `1e15`、`12e3`、`13E3`、`1e19`、`1844674407370955161e1` (=18446744073709551610)、
  `18446744073709551615e0`。ログの `s=`, `e=` で値を確認。
- エラーになる例: `2e19`、`5e19` (2^64-1 超過)、`1e20`、`0e20`、`1e63` (指数が 19 超過)、`1e-3`、`+1e3`、`1e`、`e3`、`1.5e3`、
  `1e3x`、`1e3e2`、`0e5` (s < 2)。日本語のエラーメッセージも確認。
- `sieve4n1 4 1e15 10000001e8 65536` の出力が `sieve4n1 4 1000000000000000 1000000100000000 65536` と一致。
- sieve4n1u でも `-f 1 3 17e0 65536 2` で正しく動作。

## 2026-12-11 (JST) 依頼内容7: x^2+u^2 のフルイ (sieve4n1u, -DEXTENDED_SEARCH) [ClaudeCode加筆]

### 数学的根拠
- gcd(x,u)=1 のとき、x^2+u^2 を割る奇素数 P は P≡1 (mod 4) 型のみ
  (P | x^2+u^2 なら u は P で割れず (x/u)^2 ≡ -1 (mod P))。素数 2 は x, u が両方奇数のとき
  ちょうど1回 (x^2+u^2 ≡ 2 (mod 4))、u が偶数なら x は奇数なので割らない。
- t^2 ≡ -1 (mod P^n) の根 t について (t·u)^2 + u^2 = u^2 (t^2+1) ≡ 0 なので、
  x^2+u^2 ≡ 0 (mod P^n) ⇔ x ≡ ±t·u (mod P^n) (P∤u のとき u は可逆なので解はこの2個のみ)。
  よって sieve4n1 の根を u 倍 (mod P^n) するだけで、同じフルイ (-t0/-t1/-t2、パターン、バケツ、
  マルチスレッド) がそのまま使える。
- P | u の素数は、x^2+u^2 ≡ x^2 (mod P) なので P | x のとき (gcd(x,u)≠1) にしか当たらない。
  セルもパターンの印も作らない。
- gcd(x,u)≠1 の x は、共通の素因数 (P≡3 (mod 4) 型を含む) をフルイで数えないため log の和が
  足りず普通は候補にならないが、念のため出力時に gcd(x,u)=1 を検査して除く。
- x < 2^64, u < 512 なら x^2+u^2 <= (2^64-1)^2 + 511^2 < 2^128 なので __uint128_t で計算できる。

### 変更内容 (sieve4n1.c)
- マクロ `EXTENDED_SEARCH` を定義したときのみ有効。プログラム名 (PROGRAM_NAME) は `sieve4n1u`。
- `U_VAL`: sieve4n1u ではグローバル変数 `g_u` (第5引数)、通常版では定数 1。
  通常版では u に関する計算がコンパイル時に畳み込まれ、x^2+1 の場合と同じコードになる。
- build_roots(): P | u の素数を飛ばす。根を `t·u mod P^n` と `P^n - t·u mod P^n` にする (128bit 乗算)。
- build_pattern(): パターン (2,5^2,13,17,29) の条件を x^2+u^2 ≡ 0 (mod m) にした。
  素数 2 は x, u が両方奇数のときのみ。P | u のパターン素数は印を付けない。
- 閾値: log(x^2+1) を log(x^2+u^2) に (粗い判定の区間先頭の閾値、折り返し検査の上限、
  第2パスの正確な判定、-t0 の判定)。-t0 の素数2の調整は x, u が両方奇数のときのみ。
- output_candidate(): 検算を x^2+u^2 で行う。
- 新しい関数 x_wanted(): sieve4n1u では x > u かつ gcd(x,u)=1 のときのみ 1 (通常版は常に 1)。
  既定の候補出力、第2パスの出力、-t0 の出力の3か所で検査し、出力件数 (output=) もこれで数える。
- 新しい関数 print_x(): 行頭を "x:" (通常版) / "x/u:" (sieve4n1u) で出力する。
- main(): sieve4n1u は位置引数 5 個 (NPOS)。第5引数 u は 1 < u < 512 (U_MAX)、範囲外は
  日本語/英語のエラー。ログに `# extended search: x^2+u^2 with u=...` の行を追加し、
  `# output:` 行と件数の行の表記を `x/u:` にした。
- ヘルプ: 通常版と異なる部分をマクロ (H_USAGE_U, H_EXPR, H_X, H_DESC_*, H_ARG_U_*) にし、
  sieve4n1u では使い方に u、説明に「x > u かつ gcd(x,u)=1 のみ出力」、引数 u、出力形式 `x/u:...`、
  判定の式 log(x^2+u^2) を表示する。通常版のヘルプは変更前と同じ。
- 冒頭コメントに依頼内容7の概要を追加。

### その他
- Makefile: `sieve4n1u` ターゲットを追加 (`-DEXTENDED_SEARCH`)。`make` (all) で両方作る。clean も両方消す。
- svn:ignore に sieve4n1u を追加。
- README.md / README_en.md: 8章「sieve4n1u: x^2+u^2 のフルイ」を追加 (使い方、出力形式と例、数学的根拠)。
  コンパイルの節とファイル一覧も更新。

### 動作確認
- 総当たり (Python で x^2+u^2 を試し割りし、gcd(x,u)=1, x>u, log の和 > 0.9·log(x^2+u^2) の x を列挙)
  との照合。範囲 2..200000 (u=2, 5, 26, 65, max_prime 65536、u=15, max_prime 100)、2..100000 (u=511, max_prime 13):
  -t0/-t1/-t2 の `-f` の出力が総当たりと完全に一致。既定の出力は全行 `x/u:.` の形式、重複なし、
  `-f` の x を全て含む。
- 1e15..1e15+3e8 (u=2, 25, 511) と 2^64 付近 (u=2, 7, 510): 3方式の `-f` の出力が一致し、
  全ての行で素因数の積 = x^2+u^2、gcd(x,u)=1 を確認。
- CLAUDE.md の例 (u=2, x=3..17) と同じ出力になることを確認。
- 通常版 sieve4n1: r2437 版と -t0/-t1/-t2、-f あり/なしで、2..1e6、2^64 付近、1e15 付近、
  2..1e5 (max_prime 13) の出力が一致。
- 速度 (AC 電源、4スレッド、1e15..1e15+1e10、各5回の最小値):
  sieve4n1 -t1 4.49s / sieve4n1u (u=2) -t1 4.51s、-f 付き 5.45s / 5.61s。-t2 は 4.49s / 4.52s。
  通常版の速度は変更前と同じ (変更前と交互に実行して差なし)。
  - 注: この PC は連続実行すると数秒でクロックが下がる (最初の1回は 3.2s、以後 4.5s 前後)。
    短い測定や順番による差に注意が必要。
  - 第2パス省略の効果 (前回の変更) を AC 電源で再測定: -t1 5.45s → 4.49s (約18% 短縮)、
    -t2 5.05s → 4.49s (約11% 短縮)。前回 (電源状態不明) の 18% / 13% とほぼ同じ。

## 2026-12-11 (JST) 既定 (-f なし) の出力を "数字:..." から "数字:." に変更 [ClaudeCode加筆]

### 変更内容
- 依頼者の指示により、`-f` を指定しない場合の候補の出力をドット3個の `数字:...` から
  ドット1個の `数字:.` に変更した (例 `47:.`)。`-f` 指定時に max_prime を超える素因数が残った場合の
  出力 `47:.` との区別はしない。
- sieve4n1.c: process_segment (-t1/-t2) と run_queue_only (-t0) の出力の書式を `"%llu:.\n"` に変更。
  ヘルプ (日本語/英語) の出力形式、ログの表記 (`# output: candidates only: x:.  (factor them later)`、
  `output=N (x:., not factored)`)、コメントも合わせて変更。
- README.md / README_en.md: 出力形式の説明、出力例、ログ例を変更。
- README.md / README_en.md の `47:.` の例を削除した (依頼者の指示)。通常の閾値 0.9 では、-f で素因数が残る x を
  再現できる引数の例が見つからなかったため。max_prime を超える素因数 q が残るには
  q < (x^2+1)^0.1 が必要で、x < 2^64 では q < 約7200 に限られる (max_prime >= 7200 では起きない)。
  2..1e12 (max_prime 300) などを探索したが見つからなかった。既定の出力が `数字:.` で、事後に再検査する
  前提のため、例の記載は不要と判断された。

### 動作確認
- -t0 / -t1 / -t2 で、既定の出力が全行 `数字:.` の形式であること、x の集合が変更前と同じであること、
  `-f` の出力が -t0 -f と一致することを確認。

## 2026-12-11 (JST) 作者名の変更、README.md / README_en.md の追加 [ClaudeCode加筆]

### 変更内容
- sieve4n1.c、bench.sh の著作権表示の作者名を `Ryuji Matsumoto` から
  `松元隆二 (MATSUMOTO Ryuji) <matsumoto.ryuji959(AT)mail.kyutech.jp>` に変更した
  (コメントのみ。プログラムの動作は変更なし)。Makefile には作者名の記載がないため変更していない。
- README.md (日本語) を新規作成 (svn add)。内容:
  1. 必要なパッケージの導入 (`sudo apt install build-essential`、bench.sh が使うコマンド、`__uint128_t` の検査)
  2. コンパイルの方法 (`make`、`-march=native` の注意、`CFLAGS` / `CC` の変更、bench.sh と `TUNE` による調整、
     TUNE で指定できるマクロの表)
  3. 使い方と引数 (位置引数、`-t0/-t1/-t2/-f/-h`、ヘルプの言語の判定、実行例)
  4. 出力ファイルと形式 (out000.txt / outNNN.dat、既定の `数字:...`、`-f` 時の `数字:素因数,....`、
     `数字:.`、判定の基準、ファイル内の順序と全体の並べ替え方、ログの例)
  5. 子スレッドへの割当方針 (共有の前計算、ブロックの大きさの決め方、atomic カウンタによる動的割り当て、
     ブロックごとのフルイ位置の再計算、スレッドごとの出力ファイル、親スレッドの役割)
  6. アルゴリズムの概要、7. ファイル一覧
- README_en.md を新規作成 (svn add)。README.md の英訳。
- 論文 atan-factor-x21.pdf の URL (https://www.pluto.ai.kyutech.ac.jp/~matumoto/atan-factor-x21.pdf) を
  README.md / README_en.md (リンク) と sieve4n1.c の冒頭コメントに記載した。

### 動作確認
- README の記載内容 (引数の範囲、ロケールの判定順、ブロックの大きさ、出力例、ログ例) をソースと実行結果で確認した。
  出力例・ログ例は `sieve4n1 2 2 20 65536` と `sieve4n1 -f 2 2 20 65536` の実際の出力。
- 作者名変更後に `make` と `bash -n bench.sh` が通ることを確認。

## 2026-12-11 (JST) 第2パス (素因数の収集) を省略し、候補を "x:..." と出力する [ClaudeCode加筆]

### 背景
- 依頼者の判断: 第2パス (候補に当たる素数を集めて素因数分解し、"x:p1,...,pn." を出力する処理) は、
  出力ファイルから後で計算できるため、本プログラムでは省略する。
- 省略時の出力は `数字:...` (数字、コロン、ドット3個。例 `47:...`)。

### 変更内容 (sieve4n1.c)
- 新しいグローバル変数 `g_factor_output` (0: 候補のみ、1: 素因数を出力)。main() でスレッド起動前に設定する。
- 新しいオプション `-f`: 従来どおり第2パスを行い、素因数 (`x:p1,...,pn.` / `x:.`) を出力する。
  `-t方式` と同様、位置引数の前後どこにでも指定できる。
- 既定 (`-f` なし) の動作:
  - -t1 / -t2 (process_segment): 閾値の走査 (第1パス) で得た候補 `cand_pos[]` をそのまま
    `x:...` と出力し、第2パス (配列の候補番号への書き換え memset、全セルの再フルイ、QUEUE/バケツの
    当たりの収集、counting sort、パターン素数の割り算、float による正確な判定、128bit 検算) を全て省略する。
  - 候補は「粗い判定」のまま: 区間先頭の x で計算した整数化した閾値 (整数化の誤差の余裕込み) を使うため、
    取りこぼしは無いが、正確な判定 (log の合計 > log(x^2+1)*0.9) では除かれる x も含まれる。
    x が大きい範囲 (1e15 付近など) では閾値の区間内の変化が小さく、`-f` と同じ集合になる。
    x が小さい範囲 (区間先頭の log(x^2+1) が小さい) や max_prime が小さい場合は余分な候補が増える
    (例: 2..1e5, max_prime=13 で -f は 8 件、-t1 既定は 32264 件、-t2 既定は 16133 件)。
  - -t0 (QUEUE のみ): もともと x ごとに float で正確に判定しているため、判定はそのままで、
    素因数の代わりに `x:...` を出力する (-t0 の既定の出力 = -t0 -f の出力の x の集合)。
  - セル位置の更新 (next_off[]) やバケツ・QUEUE の状態は第1パスで進むため、第2パスを省いても
    次の区間以降に影響しない。
- ログ:
  - 冒頭に出力モードを表示する行を追加
    (`# output: candidates only: x:...  (factor them later)` /
     `# output: factors (-f): x:p1,...,pn.  or  x:.  if a factor > max_prime remains`)。
  - 既定ではスレッドごと・合計の行を `output=N (x:..., not factored)` とし、complete / with cofactor は表示しない
    (素因数分解をしていないため)。`-f` の時は従来どおり。
- ヘルプ (日本語/英語): 使い方に `[-f]`、オプション `-f` の説明、出力形式 (既定 `x:...`、-f 時 `x:p1,...,pn.`) を追加。
- bench.sh は変更なし。sieve4n1 を既定 (候補のみ) で起動するため、測定値は第2パスを含まない時間になる。

### 動作確認
- -t0 / -t1 / -t2 それぞれ、範囲 2..1e6 (max_prime 65536)、2..1e5 (max_prime 13)、
  18446744073700000000..2^64-1、1e15..1e15+1e7 で:
  - `-f` の出力は -t0 -f の出力と一致 (従来の出力と同じ)。
  - 既定の出力は全行 `数字:...` の形式、重複なし、`-f` で出力される x を全て含む。
  - -t0 は既定と -f で x の集合が一致。2..1e6 では -t1 既定 176872 件、-t2 既定 156926 件 (-f は 141885 件)。
- 速度 (4スレッド、1e15..1e15+2e9、max_prime 65536、出力 10357 件はどちらも同じ):
  - -t1: -f 0.795s → 既定 0.655s (約18% 短縮)
  - -t2: -f 0.748s → 既定 0.654s (約13% 短縮)

## 2026-12-11 (JST) bench.sh を -t2 (バケツ方式) に対応 [ClaudeCode加筆]

### 変更内容
- 測定する方式を `-t "1 2"` (既定は両方) で指定できるようにした。
  - `-t1` (Segmented sieve) の配列の大きさは従来どおり `-g` (SEG_SIZE、既定 65536 131072 262144)。
  - `-t2` (バケツ方式) の区間の大きさは新しいオプション `-b` (SEG2_BITS、区間 = 2^SEG2_BITS、
    10〜18、既定 14 15 16)。
- 組合せを内部で「方式:配列の大きさ:パターン」(例 `1:65536:4_2`, `2:15:4_2`) で表し、
  段階1は (方式, 配列の大きさ) × パターンの全組合せ、段階2は上位3つ × スレッド数、
  段階3は段階2で選んだ方式・配列の大きさ・スレッド数でパターンの全組合せを測定する。
  -t1 と -t2 が同じ表で比較され、上位に入った方式が段階2・3に進む。
- ビルド時の -D オプション (`cfg_flags`):
  -t1 は `-DSEG_SIZE=...u`、-t2 は `-DSEG2_BITS=...`。SEG2_BITS が 17 以上で 2^SEG2_BITS が
  sieve4n1.c の SEG_SIZE の既定値 65536 を超える場合は、`-DSEG_SIZE=2^SEG2_BITS` も付ける
  (sieve4n1.c は SEG2_SIZE <= SEG_SIZE を要求するため)。段階3のパターンの大きさもこの値で計算する。
- 実行時は `sieve4n1 -t方式 ...` で起動する。
- 推奨値の表示に方式 (`-t1 (Segmented sieve)` / `-t2 (バケツ方式)`) を追加し、配列の大きさは
  `SEG_SIZE=65536` / `SEG2_BITS=15 (32768)` の形で表示する。実行例にも `-t方式` を付ける。
- `-m pattern` では `-t` (既定 1)、`-j` (既定 物理コア数) と、-t1 なら `-g` (既定 65536)、
  -t2 なら `-b` (既定 15) に値を1つずつ指定する。
- ヘルプ (日本語/英語) を更新。方式 1, 2 以外や SEG2_BITS の範囲外はエラー。

### 動作確認
- `./bench.sh -r 1 -g 65536 -b "15 17" -p "3_1 4_2" -j "1 4" -M 2 1e15 1e15+4e8 65536` (約18秒):
  段階1で -t2 2^15 が最速となり段階2・3に進み、推奨は -t2, SEG2_BITS=15, 2,5^2,13,17,29, 4スレッド
  (2.58e9 x/秒)。-b 17 では `-DSEG_SIZE=131072u` が付くことを確認。
- `-m pattern -t 2 -b 16 -j 2` (英語表示)、`-m basic -t 1 -g 131072` を確認。
- 不正な方式 (`-t 3`)、範囲外の SEG2_BITS (`-b 20`)、pattern モードで複数の方式を指定した場合のエラーを確認。

## 2026-12-11 (JST) 案3: バケツ方式 (-t2) を追加 [ClaudeCode加筆]

### 目的
第1パス (配列への加算) が全体の 54〜63% を占めており、その原因が「配列 (128KB) が L1 に入らず
L2 へのランダムアクセスになること」ではないかと考え、primesieve 等で使われるバケツ方式を実装した。
依頼者の指示により、従来の `-t0` / `-t1` はそのまま残し、`-t2` として追加した (既定は `-t1` のまま)。

### 方式
- 区間の大きさを `SEG2_SIZE` = 2^`SEG2_BITS` (既定 2^15 = 32768、`-DSEG2_BITS=n`) にする。
- セルを P^n の大きさで3種類に分ける (`place_cells_bucket()`):
  - P^n <= SEG2_SIZE: 配列側。`-t1` と同じく区間内を直接フルイにかける。
  - SEG2_SIZE < P^n <= `BUCKET_MAX` (既定 2^20): バケツ。
  - P^n > BUCKET_MAX: 従来どおり QUEUE (ヒープ)。区間あたり当たりはごく稀。
- バケツ (`struct buckets`): 循環バッファ b[0..nb−1]。b[(cur + k) & (nb−1)] に「k 区間先で当たるセル」を入れる。
  nb は BUCKET_MAX/SEG2_SIZE+2 以上の 2 の累乗 (既定 64)。
  要素は 32bit に詰め、下位 SEG2_BITS ビットが区間内の位置、上位ビットがセル番号 (`bentry_t`)。
  セル番号から P^n・P・加算値を引く配列を別に持つ。
- `process_segment()` に引数 `bk` を追加 (`-t1` は NULL で従来どおり):
  - 第1パス: 現在の区間のバケツの各要素について `slot[位置] += 加算値` を行い、同時に
    次の位置 (位置 + P^n >= SEG2_SIZE なので必ず後の区間) のバケツへ移す。e を超えたら捨てる。
  - 第2パス: 現在の区間のバケツの要素を候補と照合して素因数を集める (第1パスでは消さずに残してある)。
  - 区間の最後に現在のバケツを空にして cur を進める。
- `run_segmented()` に区間の長さとバケツを引数で渡すようにした (`-t1`: SEG_SIZE と NULL、`-t2`: SEG2_SIZE とバケツ)。
- 各スレッドがバケツを1組持ち、ブロックごとに空にして初期セルを入れ直す。
- ログに `bucket sieve: array for p^n <= 32768, buckets for p^n <= 1048576, ...` を出力。
- ヘルプに `-t2` を追加。`-t` の値の検査を 0, 1, 2 に変更。

### 開発中の改良
- 最初の版 (要素 8 バイト、移し替えは第2パスの後、バケツ番号は `% nb`) は -t1 より遅かった
  (2^14 で 1e15: 2.84s vs 2.67s、2^64: 2.69s vs 2.15s)。
- 要素を 32bit に詰め、移し替えを第1パスと同時に行うようにした: ほぼ変化なし。
- バケツ数を 2 の累乗にして剰余 `% nb` (当たりごとの割り算) をビットマスクに変えた: 2^15 で 1e15 が -t1 より速くなった。

### 速度 (sieve 時間, max_prime=65536, i5-1135G7, 3回測定)
1スレッド:
| 範囲 | -t1 | -t2 (2^15, 既定) | -t2 (2^16) |
|---|---|---|---|
| 1e12..1e12+2e9 | 4.31〜4.34s | 4.44〜4.54s (+4%) | 4.27〜4.31s (−1%) |
| 1e15..1e15+2e9 | 2.67〜2.68s | 2.50〜2.52s (−6%) | 2.62〜2.66s (−1%) |
| 2^64−2e9..2^64−1 | 2.15〜2.19s | 2.19s (±0%) | 2.10〜2.12s (−2%) |

4スレッド (1e15..1e15+8e9): -t1 4.42s、-t2 (2^15) 4.15s (−6%)、-t2 (2^16) 4.34s (−2%)。
2^13 (16KB) は 1e15: 3.08s、2^14 (32KB) は 2.74〜2.77s で -t1 より遅い。

### 効果が小さかった理由 (処理段階ごとの測定, 1e15..1e15+2e9, 1スレッド, 2^14 の版)
- 配列への加算 (P^n <= 16384 の分) は 1.63s で、-t1 の第1パス全体 (P^n <= 65536) の 1.84s と大差がない。
  L2 へのアクセスの待ち時間は CPU のアウトオブオーダー実行で隠れており、L1 に収めても速くならない。
  第1パスの時間は主に「当たりの回数」(x 1個あたり約 1.1 回、1回 約 0.8ns) で決まっている。
- バケツの処理は 0.9s で、当たり (x 1個あたり約 0.13 回) 1回あたり約 3.3ns と、配列への加算の約4倍かかる
  (要素の読み出し、セル情報の参照、次のバケツへの書き込み)。
- 区間を小さくすると、配列側のセル約 2,000 個のループの準備と位置の更新が区間ごとにかかる。
- 一方、区間が小さいと候補を含む区間が減るため、第2パス (候補がある区間だけ全セルで再フルイ) は
  0.52s → 0.18s に減った。2^15 で速くなったのは主にこの効果。

### 検証
`-t0` (3スレッド) の出力と、`-t2` (1スレッド / 4スレッド)、`-DSEG2_BITS=13 -DBUCKET_MAX=2^17` (3スレッド)、
`-DNO_SIMD -DSEG2_BITS=16` (2スレッド)、`-t1` (3スレッド) の出力を全行比較し一致:
2..1e6 (max_prime 65536 / 100)、2..1e5 (max_prime 5)、2..100、12345678901..+1e6、
2^64−9.5e6..2^64−1、1e15..1e15+1e8。`-DTHRESHOLD_RATIO=0.6` で `47:.` も従来どおり。

## 2026-12-11 (JST) 高速化: セル位置更新の割り算の削除、閾値の走査の SIMD 化 [ClaudeCode加筆]

### 背景
処理段階ごとの時間を測定した (rdtsc、1スレッド、max_prime=65536、x=1e15 付近) ところ、
第1パス 54%、閾値の走査 12%、セル位置の更新 14%、第2パス+出力 15% だった (詳細は LOG.txt)。
検討した最適化案のうち、依頼者の指示で次の2つを実装した。

### 1. セル位置の更新で 64bit の割り算をなくした
- 従来は区間の最後に、配列側の各セル (約6,500個) について
  `次の位置 = x + ((len − 1 − i0) / P^n + 1) × P^n` を 64bit 割り算で求めていた。
- 第1パスのループ `for (; i < len; i += step)` を抜けた時点の i が、まさに次の区間以降で
  最初に当たる位置なので、これを `next_off[k]` (uint32、i < len + step <= 2×SEG_SIZE) に保存し、
  区間の最後に `x = lo + next_off[k]` とするだけにした。
- e を超えるかの判定は `next_off[k] > e − lo` で行う (lo + off のオーバーフローを避ける)。
  削除時は small[] と next_off[] の両方で最後の要素と入れ替える。
- 第2パスはセルの x (この区間の開始位置) を使うので影響しない。

### 2. 閾値の走査を SIMD 化した (依頼内容5 の bitmask 判定の拡張)
- uint16 の配列について、コンパイル時に使える命令で自動選択する (`SCAN_SIMD`):
  - AVX-512BW: 32要素ずつ `_mm512_add_epi16` でバイアスを足し、`_mm512_movepi16_mask` で
    各要素の最上位ビットを 32bit のマスクとして取り出す。
  - AVX2: 16要素ずつ `_mm256_add_epi16` で足し、`_mm256_movemask_epi8` のバイト単位のマスクから
    各要素の上位バイトのビット (奇数番目、`& 0xAAAAAAAA`) を取り出す。
  - どちらも無い場合や `-DNO_SIMD` 指定時は従来の SWAR (uint64_t で4要素ずつ)。
- マスクが 0 でなければ `__builtin_ctz` で立っているビットの位置を順に取り出して候補にする
  (位置は昇順なので候補の順序は従来と同じ)。要素ごとの再判定が不要になった。
- 加算は mod 2^16 で、SWAR の `lane_add` と同じ結果になる。
- 区間の長さが SIMD の幅の倍数でない端数 (最終区間など) は SWAR で処理する。
- `-march=native` でビルドするとその CPU で使える命令が選ばれる。ログ out000.txt に
  `# threshold scan=AVX-512BW` 等を出力する。

### 速度 (sieve 時間, max_prime=65536, i5-1135G7)
1スレッド (2回測定):
| 範囲 | r2432 | SWAR のみ (1 のみ) | AVX2 | AVX-512 |
|---|---|---|---|---|
| 1e15..1e15+2e9 | 3.305s / 3.305s | 3.117s / 3.098s | 2.710s / 2.607s | 2.643s / 2.626s |
| 2^64−2e9..2^64−1 | 2.829s / 2.937s | 2.502s / 2.556s | 2.162s / 2.134s | 2.146s / 2.289s |
| 2..1e8 | 1.618s / 1.616s | 1.597s / 1.605s | 1.561s / 1.575s | 1.592s / 1.601s |

- 1 (割り算の削除) で 6〜12%、2 (SIMD) を合わせて 1e15 付近で約 20%、2^64 付近で約 24% 高速化。
- AVX2 と AVX-512 の差はほとんど無い (走査は全体の一部で、どちらでも十分速くなるため)。
- x が小さい範囲は第2パスと出力が支配的なので、ほぼ変わらない。

4スレッド (1e15..1e15+1e10 / 2^64−1e10..2^64−1, 交互に3回):
r2432: 4.910/5.813s, 6.564/5.616s, 6.467/5.581s。新: 5.485/4.570s, 5.425/4.511s, 5.438/4.512s。
ノートPCの温度による速度低下で1回目の r2432 だけ速いが、落ち着いた状態で約 17〜20% 高速化。

### 検証
`-t0` (3スレッド) の出力と、AVX-512 / AVX2 (`-mno-avx512f`) / SWAR (`-DNO_SIMD`) /
`-march=x86-64` (SIMD 無し) / SLOT_BITS=32 / SLOT_BITS=8 / SEG_SIZE=131080 (32 の倍数でなく端数処理が働く)
の各ビルドの出力 (3スレッド) を全行比較し一致:
2..1e6 (max_prime 65536 / 100)、2..1e5 (max_prime 5)、12345678901..+1e6、
2^64−9.5e6..2^64−1、1e15..1e15+1e8。`-DTHRESHOLD_RATIO=0.6` で `47:.` も従来どおり。

## 2026-12-11 (JST) ベンチマークスクリプトの追加 [ClaudeCode加筆]

### 背景
これまでの測定で、小型の配列の大きさ (SEG_SIZE)、初期値パターン、スレッド数の最適値は
CPU (キャッシュの大きさ、コア数) に依存することが分かった。またフルイの範囲 (s, e) や
max_prime によっても変わる。そこで、指定した条件で実測して推奨値を表示するスクリプトを用意した。

### bench.sh (新規)
- 使い方: `./bench.sh [-m モード] [-r 回数] [-j "スレッド数"] [-g "SEG_SIZE"] [-p "パターン"] [-M MB] s e max_prime`
  - s, e, max_prime は sieve4n1 と同じ意味で、全ての測定で同じ範囲 s..e を処理する。
  - 例: `./bench.sh 1000000000000000 1000001000000000 65536` (1e15 から 1e9 個、全体で約3分)
- 段階1: 1スレッドで SEG_SIZE (既定 65536, 131072, 262144) × 代表的なパターン (既定 3_1, 3_3, 4_1, 4_2)
  の全組合せを測定する。パターンの表記 a_b は PATTERN_PRIMES=a, PATTERN_POW5=b。
- 段階2: 段階1の上位3組合せについて、スレッド数 (既定 1, 2, 4, ..., 物理コア数, 論理コア数) を変えて測定する。
  スレッドを増やすと L2/L3 の取り合いで最適な組合せが変わるため、上位3つを残している。
  最速から 2% 以内のもののうちスレッド数が最も少ないものを選ぶ (測定誤差の範囲であり、CPU を他の作業に残せる)。
- 段階3: 段階2で選んだ SEG_SIZE・スレッド数で、小型の配列を初期化する素数 (初期値パターン) の全組合せを測定する。
  PATTERN_PRIMES = 0..5 (2 に 5, 13, 17, 29, 37 を順に追加) × PATTERN_POW5 = 1..3
  (PATTERN_PRIMES=0 は 5 を使わないので1通り。計16通り)。
  周期 = 2 × 5^k × (他の素数の積)、パターンの大きさ = (周期 + SEG_SIZE) × 2 バイト (uint16) を表示し、
  -M (既定 64MB) を超えるパターンは測定しない (2,5^3,13,17,29,37 は 113MB のため既定ではスキップ)。
- モード (-m): `all` (段階1〜3、既定)、`basic` (段階1〜2)、`pattern` (段階3のみ。-j と -g に値を1つずつ、
  省略時はスレッド数 = 物理コア数、SEG_SIZE = 65536)。
- 性能は「1秒あたりに処理した x の個数」(= (e−s+1) / sieve 時間) で比較し、
  各測定は -r 回 (既定2回) 繰り返して最小時間を採用する。
- 推奨値: 推奨する SEG_SIZE・パターン・スレッド数、全測定の最速値、`make TUNE="..."` のビルド方法、実行例を表示する。
  段階3を行った場合は、段階3 (と段階2の同じスレッド数) の結果のうち最速のものを推奨する。
- 各組合せは作業ディレクトリ (mktemp -d、終了時に削除) に `gcc -O2 -march=native -D...` でビルドし、
  sieve4n1 を実行して out000.txt の `# time: ... sieve=` を読む。
- ヘルプ・エラーは環境変数が日本語なら日本語、それ以外は英語。推奨値の表示も同様。
- 経緯: 最初は「開始値と1スレッドあたりの個数」をオプションで与える形だったが、依頼者の指示で
  フルイの開始値・終了値・max_prime を引数で与える形に変更した。また初期値パターン用に
  bench_pattern.sh を別に作ったが、依頼者の指示で bench.sh に統合し (段階3、-m pattern)、
  bench_pattern.sh は削除した (コミット前)。

### Makefile
- `TUNE` 変数を追加し、コンパイル時に `$(CFLAGS) $(TUNE)` として渡す。
  例: `make TUNE="-DSEG_SIZE=131072u -DPATTERN_PRIMES=4 -DPATTERN_POW5=2"`

### 測定例 (Intel Core i5-1135G7, 4コア8スレッド)
- `./bench.sh 1000000000000000 1000001000000000 65536` (旧版で同じ条件、約2分):
  推奨 SEG_SIZE=131072, パターン 2,5^2,13,17,29, 4スレッド (2.16e9 x/秒)。
  ただし同じ設定でも 10〜30% ばらつく測定があった (ノートPCの温度による速度変化と思われる)。
- 段階3相当 (4スレッド, SEG_SIZE=65536, 1e15 から 2e9 個, 繰り返し1回, 約20秒):
  2 のみ 1.70e9 x/秒 → 2,5^2,13,17,29 で 2.06e9 x/秒 (最速)。
  4スレッドでは 2,5^3,13 (134KB) や 2,5^2,13,17,29,37 (22.7MB) もほぼ同等 (差 1% 程度)。

## 2026-12-11 (JST) 依頼したい内容6: マルチスレッド版 [ClaudeCode加筆]

### 方針 (依頼者の回答による)
- プログラムはマルチスレッド版のみとした。stdout に出力するシングルスレッド版は廃止
  (1スレッドで実行したい場合はスレッド数に 1 を指定する。出力はファイルになる)。
- 範囲 s..e はブロックに分け、空いたスレッドに順に割り当てる (動的割り当て)。

### 出力ファイル (カレントディレクトリ)
- `out000.txt`: 親スレッドのログ (全行 `#` 始まり、英語)。
  `open(O_CREAT | O_EXCL)` で作成し、既に存在する場合はエラー終了する
  (エラーメッセージは日本語/英語)。存在確認と作成が1回の操作なので競合がない。
- `out001.dat`, `out002.dat`, ...: 子スレッド 1, 2, ... の計算結果 (`x:素因数,...` 形式のみ、ログ行なし)。
  `fopen("w")` で作成 (既存なら上書き。out000.txt が無いことで新しい実行であることを確認済みとみなす)。
  1MB の出力バッファを設定。
- スレッド数は 1〜999 (ファイル名が3桁のため `MAX_THREADS`)。
- 各 .dat ファイルの中は x の昇順 (各スレッドはブロック番号を増加順に取るため)。
  ファイル間では範囲が入り組むので、全体を x 順にするには `sort -t: -k1,1n` 等で並べ替える。

### 実装
- 共有データ (最初に1回だけ作成し、全スレッドで読み出し専用):
  - `build_roots()`: 全ての P^n の根 (t, P^n, P, log P) の配列 `struct root`。
    従来の `build_cells()` から「根を求める部分」を分離したもの。初期値パターンの素数は除く。
  - 初期値パターン `pat` / `pat_mask` (依頼内容3) と log 表 `logtab` (依頼内容5)。
    `struct shared_ctx` の `tmpl` (struct seg_work) に持ち、各スレッドは構造体をコピーして
    ポインタを共有し、配列・候補・当たりのバッファだけを自分で確保する。
- ブロック:
  - 大きさ = 範囲 / (スレッド数 × 64) を SEG_SIZE 以上 `BLOCK_MAX` (2^26 = 約6,700万) 以下に制限し、
    SEG_SIZE の倍数に切り上げ。1スレッドあたり約64ブロック以上になり負荷が均等になる。
  - 子スレッドは `atomic_fetch_add` でブロック番号を1つずつ取り、
    `place_cells()` でブロック先頭以上の最初の位置にセルを置く (根ごとに剰余1回)。
    ブロック末尾 hi を従来の e として扱い、`run_segmented()` / `run_queue_only()` で処理する。
    セル配置のコストは 27,000 根で約 0.3ms、2^26 個のブロックの処理 (約 0.1 秒) に対し 0.3% 程度。
  - `-t0` (QUEUE のみ) も同じ枠組みで動く。
- 親スレッド:
  - 開始時刻、引数、根の数、パターン、ブロックの大きさと個数をログに出す。
  - `pthread_cond_timedwait` で子スレッドの終了通知を待ち、`PROGRESS_SEC` (60 秒) ごとに
    進捗 (処理済みブロック数、割合、経過時間、残り時間の見積もり) をログに出す。
    最初はポーリング (0.2 秒間隔) で実装したが、短い計算で待ち時間が無駄になったため条件変数に変更した。
  - 終了後、スレッドごとの処理ブロック数・出力件数・時間と、合計、終了時刻、時間をログに出す。
- Makefile: `LDLIBS` に `-pthread` を追加。
- ヘルプ: スレッド数の範囲と、出力ファイルの説明を追加。

### 速度 (1e15..1e15+5e9, max_prime=65536, Intel Core i5-1135G7 4コア8スレッド)
| スレッド数 | sieve 時間 | 1スレッド比 |
|---|---|---|
| r2429 (シングルスレッド版) | 8.552s | |
| 1 | 8.264s | 1.00 |
| 2 | 4.301s | 1.92 |
| 4 | 2.309s | 3.58 |
| 6 | 2.982s | 2.77 |
| 8 | 3.086s | 2.68 |

- 物理コア数 (4) までほぼ線形に速くなる。ハイパースレッディングで 4 を超えると逆に遅くなる。
  同じコアの2スレッドが L2 (1.25MB) を取り合うため (パターン 1.47MB + 配列 128KB/スレッド)。
- パターンを小さくした版 (2,5^3,13,17, 483KB) では 4スレッド 2.405s / 8スレッド 2.398s で、
  8スレッドの低下は無くなるが速くもならない。よって既定は変えず、スレッド数は物理コア数を推奨とした。
- SEG_SIZE=32768 は P>32768 が QUEUE 側に回るため大幅に遅い (4スレッド 10.5s)。

### 検証
- 旧シングルスレッド版 (r2429) の出力と、マルチスレッド版の全 .dat を連結して x 順に並べたものを比較し一致:
  2..1e6 (4スレッド, max_prime 65536)、2..1e6 (3スレッド, max_prime 100)、
  12345678901..+1e6 (8スレッド)、2^64-9.5e6..2^64-1 (2スレッド)、2..100 (5スレッド)、
  `-t0` 2..1e6 (4スレッド)、`-t0` 2..3e5 (3スレッド, max_prime 1000)、1e15..1e15+1e8 (4スレッド)。
- `-DTHRESHOLD_RATIO=0.6` で `47:.` の出力も一致 (-t1 3スレッド, -t0 2スレッド)。
- out000.txt が存在する場合のエラー (日本語/英語)、スレッド数 1000 のエラーを確認。
- `-DPROGRESS_SEC=1` で進捗ログが1秒ごとに出ることを確認。

## 2026-12-11 (JST) 依頼したい内容5: "小型の配列" の整数化と bitmask 判定 [ClaudeCode加筆]

### 概要
"小型の配列" を float (4バイト) から uint16_t (2バイト) に変更し、閾値判定を
uint64_t 単位の bitmask (SWAR) で4要素ずつ行うようにした。uint8_t も実装・測定したが不採用。
`-t1` のみの変更で `-t0` は従来どおり。

### 整数化
- `SLOT_BITS` (既定 16、`-DSLOT_BITS=32/16/8`) で配列の型を選ぶ (32 は float)。
- 加算する値は `to_slot(log P) = ceil(log(P) × LOG_SCALE)`。切り上げにより
  整数の和 >= LOG_SCALE × (真の log の和) となり、候補の取りこぼしが起きない。
- `LOG_SCALE` は uint16 で 256 (既定)。x < 2^64 では log(x^2+1) <= 88.73 なので、
  和は最大 256×88.73 + 素因数の個数 ≒ 22,770 で、バイアスを足しても 65,535 に収まる。
  LOG_SCALE=64 でも速度は同じ (1e15: 3.355s vs 3.348s)。
- 初期値パターン (依頼内容3) も slot_t 型で作る。

### bitmask (SWAR) による閾値判定
- 区間先頭の閾値 thr_lo = log(lo^2+1)×0.9 から T = floor(thr_lo × LOG_SCALE) − 2 (丸め誤差の余裕) とし、
  `和 >= T  <=>  (和 + 2^15 − T) の最上位ビットが立つ` を利用する。
- 配列を uint64_t として読み、要素間で桁上がりしない加算
  `lane_add(a, b) = ((a & ~H) + (b & ~H)) ^ ((a ^ b) & H)` (H = 0x8000800080008000) で
  4要素にバイアスを一度に足し、`& H` が 0 なら4要素とも候補でないので読み飛ばす。
- 0 でない場合のみ要素ごとに調べ、候補の位置を `cand_pos[]` に記録する。
- SWAR の効果: 要素ごとの単純なループ (-O2) に比べ約 7% 速い (1e15: 3.564s → 3.312s)。

### 候補判定の流れの変更
- 従来 (float) は候補判定時に x ごとの正確な閾値で判定していた。整数の和は近似値なので、
  1. 粗い判定 (区間先頭の閾値、整数) で候補を選ぶ
  2. 第2パスで候補の素因数を集める
  3. 素因数の float の log の和 (`logtab[]` 表引き) > log(x^2+1)×0.9 で正確に判定して出力
  の順にした。正確な判定は依頼内容1 (`-t0`) と同じ基準なので、出力は従来と一致する。
- 粗い判定の後、配列を候補番号の表 (`slot[i]` = 候補番号+1、非候補は 0) に書き換えて第2パスで使う。
  slot_t で表せない個数の候補がある場合 (uint16 で 65,535 個以上、uint8 で 255 個以上) は
  書き換えず、`find_cand()` (`cand_pos[]` の2分探索) で候補番号を求める。
- 候補の x は `cand_x[]` をやめ、区間内位置 `cand_pos[]` (uint32) で持つ。
- ログの最終行に `coarse candidates=` (粗い判定を通った個数) を追加。

### uint8_t について (不採用)
- x < 2^64 では log の和が最大 88.7 あり、uint8 (0..255) に収めるには LOG_SCALE <= 2.8 となり
  精度が足りない。そこで和が 256 で折り返すのを許し、`(和 − T) mod 256 < 128` で判定する方式を試した。
- しかし折り返しのため、和が T より 128〜256 単位小さい x (LOG_SCALE=8 なら log で 16〜32 小さい) も
  候補として誤検出され、ほとんどの x が候補になってしまう。
- さらに、x が小さい区間では区間内で閾値が大きく変わり、正しい候補が折り返しで取りこぼされた。
  `over` の検査を入れ、折り返しが起き得る区間は全要素を候補にして正しさは保ったが、
  2^64 付近ではほぼ常にこの状態になる。
- 測定 (sieve 時間): LOG_SCALE=8 で 2..1e8: 8.8s, 1e12..+5e8: 22.7s, 1e15..+2e9: 143s,
  2^64−2e9..2^64−1: 236s。LOG_SCALE=7 でも 1e15 で 79s。uint16 より 10〜80 倍遅く実用にならない。
- コードは `-DSLOT_BITS=8` で残してある (正しい結果は出るが遅い)。

### 速度 (シングルスレッド, max_prime=65536, sieve 時間)
| 範囲 | r2427 (float) | float (新しい流れ) | **uint16 (既定)** | 改善 |
|---|---|---|---|---|
| 2..1e8 | 1.374s | 1.465s | 1.417s | 3% 遅い |
| 1e12..1e12+5e8 | 1.380s | 1.540s | 1.203s | 13% |
| 1e15..1e15+2e9 | 4.036s | 4.167s | 3.303s | 18% |
| 2^64−2e9..2^64−1 | 3.564s | 3.455s | 2.834s | 20% |

- x が小さい範囲 (2..1e8) は候補が多く、粗い判定 → 第2パス → 正確な判定の流れの分だけ 3% 遅い。
  大きな x の探索が目的なので uint16 を既定にした。
- 配列が 256KB → 128KB になり、第1パスのランダムアクセスが L1/L2 に収まりやすくなったのが主な効果。

### 検証
`-t0` と SLOT_BITS=32/16/8 の全ビルドで出力を全行比較し一致:
2..1e6 (max_prime 65536 / 100)、2..1e5 (max_prime 5 / 13)、12345678901..+1e6、
2^64−9.5e6..2^64−1、1e15..1e15+1e7。

## 2026-12-11 (JST) 依頼内容3 追加検討: パターンに 5^2 を入れる [ClaudeCode加筆]

### 実装
- `PATTERN_POW5` (既定 2、`-DPATTERN_POW5=1..3`) を追加。5 を 5^k までパターンに入れ、
  5^1..5^k のセルを作らない (`build_cells()` の除外条件を拡張)。
- パターンの各ビットに「法」(`pat_mod[]`: 2, 5, 25, 125, 13, ...) を持たせ、
  r^2+1 ≡ 0 (mod 法) なら log(素数) を加算・ビットを立てる。5 と 25 の両方のビットが立てば
  素因数リストに 5 が2回入るので、重複度も正しく得られる。
  `pat_prime[]` / `pat_mod[]` を最大8ビットに拡張 (uint8 のマスクに収まる)。
- 周期は 2 × 5^k × (他のパターン素数の積)。ログ表示は `pattern primes=2,5^2,13,17,29`。

### 速度 (シングルスレッド, max_prime=65536)
表記 a_b = PATTERN_PRIMES=a, PATTERN_POW5=b。パターンの大きさ = (周期 + 65,536) × 4 バイト。

| 設定 | パターン | 周期 | パターンの大きさ | 1e12..+5e8 | 2..1e8 | 1e15..+2e9 (3回) |
|---|---|---|---|---|---|---|
| 2_2 | 2,5^2,13 | 650 | 265KB | 1.434s | 1.416s | |
| 2_3 | 2,5^3,13 | 3,250 | 275KB | 1.442s | 1.397s | |
| 3_1 | 2,5,13,17 | 2,210 | 265KB | 1.424s | 1.374s | |
| 3_2 | 2,5^2,13,17 | 11,050 | 306KB | 1.371s | 1.393s | 4.061 / 4.024 / 4.036s |
| 3_3 | 2,5^3,13,17 | 55,250 | 483KB | 1.372s | 1.400s | 4.023 / 4.029 / 4.017s |
| 4_1 (旧既定) | 2,5,13,17,29 | 64,090 | 507KB | 1.386s | 1.392s | 4.066 / 4.108 / 4.072s |
| **4_2 (新既定)** | 2,5^2,13,17,29 | 320,450 | 1.47MB | 1.357s | 1.384s | 3.971 / 4.000 / 3.987s |
| 4_3 | 2,5^3,13,17,29 | 1,602,250 | 6.4MB | 1.451s | 1.480s | |

- 5^2 を入れると 4_1 → 4_2 で約 2% 高速化。効果が小さいのは、5^2 のセルの当たりが
  1区間あたり 2×65536/25 ≒ 5,200 回で、第1パス全体の加算回数に比べて少ないため。
- 5^3 まで入れる (4_3) とパターンが 6.4MB になりキャッシュに収まらず遅くなる。
- 4_2 のパターン (1.47MB) は測定 CPU (i5-1135G7) の L2 (1.25MB/コア) を超えるが、
  memcpy による連続読み出しのためハードウェアプリフェッチが効き、最速だった。
  マルチスレッド時もパターンは全スレッドで共有 (読み出し専用) できる。
  L2/L3 が小さい CPU では 3_3 (483KB) がほぼ同等の速度で無難な選択肢。

### 検証
`-t0` と 2_2, 2_3, 3_1, 3_2, 3_3, 4_1, 4_2, 4_3 の全ビルドで出力を全行比較し一致
(2..1e6 の max_prime 65536 / 100、2..1e5 の max_prime 5、12345678901..+1e6)。

## 2026-12-11 (JST) 依頼したい内容3: 頻出素数を "小型の配列" の初期値に入れる [ClaudeCode加筆]

### 概要
素数 2, 5, 13, 17, 29 の P^1 はセルを作らず (QUEUE にも配列側にも入れない)、
これらの log の合計を周期パターンとして前計算し、区間ごとに "小型の配列" の初期値として
コピーするようにした (従来は memset で 0 クリアしていた)。`-t1` のみの変更で `-t0` は従来どおり。

### 実装
- `PATTERN_PRIMES` (既定 4、`-DPATTERN_PRIMES=0..5`): パターンに入れる P≡1 (mod 4) 素数の個数。
  P≡1 (mod 4) 型の素数表の先頭 (5, 13, 17, 29, 37) から順に使う。素数 2 は常に含める。
  max_prime がそれより小さい場合は max_prime 以下の分だけ使う。
- `build_pattern()`: 周期 period = 2 × (パターン素数の積) について、各剰余 r の
  - `pat[r]`: r^2+1 を割るパターン素数の log の合計 (float)
  - `pat_mask[r]`: r^2+1 を割るパターン素数のビット集合 (bit0 = 2, bit1 = 5, ...)
  を作る。`pat` は長さ period + SEG_SIZE にして周期的に延長しておき、区間先頭 lo に対して
  `memcpy(slot, pat + lo % period, len)` の1回で初期化できるようにした (折り返し処理不要)。
- `build_cells()` に `npat` 引数を追加し、primes[0..npat-1] の P^1 のセルを作らない。
  P^2 以上 (25, 169, 289, 841, ...) のセルは従来どおり作る (重複度の検出に必要)。
- 候補判定: 素数 2 もパターンに入ったため、奇数判定による log 2 の加算を削除。
- 素因数の取り出し: 第2パスはパターン素数の P^1 をたどらなくなったので、候補ごとに
  `pat_mask[x % period]` を引いてパターン素数を素因数リストに加える (候補1個につき割り算1回)。
- ログの配列情報の行に `pattern primes=2,5,13,17,29` を出力する。

### 速度 (シングルスレッド, max_prime=65536, 2回測定のうち2回目)
| PATTERN_PRIMES | 周期 | パターンの大きさ | 1e12..1e12+5e8 | 2..1e8 |
|---|---|---|---|---|
| r2426 (従来) | - | - | 1.783s | 1.471s |
| 0 (2のみ) | 2 | 256KB | 1.694s | 1.463s |
| 1 (2,5) | 10 | 256KB | 1.542s | 1.439s |
| 2 (2,5,13) | 130 | 257KB | 1.472s | 1.391s |
| 3 (2,5,13,17) | 2,210 | 265KB | 1.411s | 1.396s |
| 4 (2,5,13,17,29) | 64,090 | 507KB | 1.376s | 1.363s |
| 5 (…,37) | 2,371,330 | 9.3MB | 1.499s | 1.498s |

(周期は素数2を含めた積。パターンの大きさは (周期 + 65,536) × 4 バイト)

- 1e12 付近で従来比 約 23% 高速化 (1.783s → 1.376s)。遅くなることはなかった。
- 5 (37 を追加) はパターンが L2/L3 キャッシュに収まらず逆に遅くなる。
- 測定 CPU: Intel Core i5-1135G7 (L2 1.25MB/コア)。パターン 507KB + 配列 256KB が
  L2 に収まるため 4 が最速。L2 が小さい CPU では 3 の方が速い可能性がある。

### 検証
`-t0` (QUEUE のみ) と PATTERN_PRIMES=0..5 の全ビルドで出力を全行比較し一致:
2..1e6 (max_prime 65536 / 100 / 13 / 5)、12345678901..+1e6、2^64-1e5..2^64-1。
`-DTHRESHOLD_RATIO=0.6` で 2..60 max_prime=13 の `47:.` も従来どおり。

## 2026-12-11 (JST) オプション -t (方式の選択) を追加 [ClaudeCode加筆]
- デバッグ用に依頼内容1 の「QUEUE のみ」の方式を残し、`-t` で切り替えられるようにした。
  - `-t0`: QUEUE のみ (依頼内容1 の方式。遅いが単純なので検算用)
  - `-t1`: Segmented sieve + QUEUE (依頼内容2 の方式。未指定時の既定)
  - `-t0` / `-t1` のほか `-t 0` / `-t 1` の形も受け付ける。オプションは位置引数の前後どこでもよい。
  - 0, 1 以外の値、値なしの `-t`、未知のオプション (`-x` 等) は引数エラー (日本語/英語)。
- 実装:
  - `push_first()` / `build_cells()` に `small_limit` 引数を追加。P^n <= small_limit のセルを
    配列側、それ以外を QUEUE に入れる。`-t0` では small_limit=0 として全セルを QUEUE に入れる。
  - 依頼内容1 のメインループを `run_queue_only()` として関数化、依頼内容2 の区間ループを
    `run_segmented()` として関数化し、`main()` から方式に応じて呼び分ける。
  - 統計構造体 `struct stats` に `n_visit` (QUEUE 方式で訪問した x の個数) を追加。
  - ログの1行目に方式 (`method -t0: priority queue only (debug)` 等) を出力する。
  - ヘルプ (日本語/英語) に `-t0` `-t1` `-h` の説明を追加。
- 検証: `-t0`、`-t1`、r2425 (QUEUE 版) の3つで出力を全行比較し一致
  (2..1e6 の max_prime 65536 / 100、12345678901..+1e6、2^64-1e5..2^64-1)。

## 2026-12-11 (JST) 依頼したい内容2: Segmented sieve ("小型の配列") の導入 [ClaudeCode加筆]

### 概要
依頼内容1 では全てのセルを優先順位付きQUEUE (二分ヒープ) で管理していたため、
x 1個あたり平均数回のヒープ操作 (O(log 27000)) が必要だった。
エラトステネスのフルイの Segmented sieve と同様に、x の範囲を区間に分けて
"小型の配列" 上で直接フルイをかける方式に変更した。

### アルゴリズム
1. セルを P^n の大きさで2種類に分ける (`push_first()` で振り分け)。
   - P^n <= SEG_SIZE: 配列 `small[]` に置く (ヒープ順序は不要)。max_prime=65536 で 6,580 セル。
   - P^n >  SEG_SIZE: 従来どおり優先順位付きQUEUE に置く。同 2,249 セル。
     これらは1区間に高々1回しか当たらないので、QUEUE のコストは小さい。
2. 区間 [lo, lo+len-1] (len = SEG_SIZE、最終区間のみ短い) ごとに `process_segment()` で処理:
   - 第1パス: `small[]` の各セルについて `for (i = x-lo; i < len; i += P^n) slot[i] += log(P)`。
     QUEUE からは区間内の x を持つセルだけ pop して加算し、再 push (先頭置換)。
     QUEUE 由来の当たりは (位置, 素数) を `qhit` に記録しておく。
   - 候補判定: `slot[i] + (x が奇数なら log 2)` を、まず区間先頭の閾値 (わずかに緩めたもの) で
     粗く判定し、通ったものだけ x ごとに log(x^2+1)·0.9 で判定する。
     これにより log() の呼び出しは候補付近の x だけになる。
     判定結果は依頼内容1 と同じ基準なので、出力は完全に一致する。
   - 判定後、配列 `slot[]` を float から uint32 (候補番号+1、0 は非候補) に読み替えて再利用する
     (`union seg_slot`)。追加のメモリやキャッシュを使わない。
   - 第2パス (候補が1個以上ある区間のみ): `small[]` で同じ位置を再度たどり、
     候補位置に当たった素数を (候補番号, 素数) として集める。`qhit` からも同様に集める。
     候補番号ごとに counting sort して各候補の素因数リストを作り、従来の
     `output_candidate()` (128bit 割り算による検査、`x:.` 出力) に渡す。
   - 最後に `small[]` の各セルの次の位置を算術的に計算して更新し、e を超えるセルは削除する。
3. 区間の終端計算は `e - lo` を使い、e = 2^64-1 でもオーバーフローしないようにした。

### 素因数の取り出し方について (検討事項)
配列には log の合計しか残らないため、候補の素因数を知る方法が必要になる。
- 候補ごとに全素数 (3,257 個) で x mod P を調べる方法は、候補1個あたり数千回の割り算になり遅い。
- 第1パスで全ての当たりを記録する方法は、当たりの数 (x 1個あたり平均約2回) だけ
  メモリ書き込みが増え、候補でない x の分も記録することになる。
- 採用した方法: 候補がある区間だけ第2パスで再度フルイをかける。第2パスは第1パスと
  同程度のコストだが、書き込みは候補位置 (数%以下) だけで、実測でも十分速い。

### 区間サイズ
`SEG_SIZE` (既定 65536、`-DSEG_SIZE=...` で変更可)。x=2..1e8 で測定:
65536: 1.487s / 131072: 1.465s / 262144: 1.487s / 524288: 1.566s。
差は小さいので、配列が 256KB (float×65536) で L2 に収まり、P<=65536 の P^1 が全て
配列側に入る 65536 を既定にした。

### 速度 (シングルスレッド, max_prime=65536)
| 範囲 | 依頼内容1 (QUEUE) | 依頼内容2 (Segmented) | 比 |
|---|---|---|---|
| x=2..1e8 | 10.865s | 1.487s | 7.3倍 |
| x=1e12..1e12+1e8 | 9.762s | 0.359s | 27倍 |

x が小さい範囲は出力行数が多く (2..1e8 で 265 万行)、出力処理の比重が大きいため比が小さい。
x が大きくなると候補が減り、第1パスがほぼ全てになる (約 3.6ns/x)。
遅くなるケースは見つからなかった。

### 検証
依頼内容1 の版 (r2425) と出力を全行比較し一致:
2..30, 2..1e6 (max_prime 65536 / 100), 1e6..1.3e6 (1000), 12345678901..+1e6 (65536),
2^64-1e5..2^64-1 (300)。さらに `-DTHRESHOLD_RATIO=0.5` / `0.6` でビルドした両版で
`x:.` を含む出力も一致 (2^64-9.5e6..2^64-1 で 6,215 行が全て `x:.`、2..60 max_prime=13 で `47:.`)。

## 2026-12-11 (JST) 変更: 分解できなかった候補の出力形式 [ClaudeCode加筆]
- ゆるい基準 (log 合計 > log(x^2+1)·0.9) を通過したが、128bit の割り算で検査すると
  max_prime を超える余因数が残る x について、従来は余因数を最後の素因数として出力していた
  (例 max_prime=13 で `47:2,5,13,17.`)。
- 依頼者の別プログラムの仕様 (結果が怪しいときの出力) に合わせ、素因数を一切出力せず
  `47:.` のようにコロンの直後にドット1つだけを出力するよう変更した。
- これに伴い不要になった 128bit 整数の10進出力関数 `fput_u128()` を削除した。
- ヘルプ (日本語/英語) の出力形式の説明も変更した。
- ログの `with cofactor=` は、この `x:.` 形式で出力した件数を表す。
- 注: max_prime=65536 の場合、x<2^64 の全範囲で余因数は理論上残らない
  (許容される余因数は (x^2+1)^0.1 ≒ 7000 未満だが、余因数の素因数は 65536 より大きいため)。
  `x:.` が出るのは max_prime が小さい場合のみ。

## 2026-12-11 (JST) 依頼したい内容1: 優先順位付きQUEUEによるフルイ [ClaudeCode加筆]

### 新規ファイル
- `sieve4n1.c` : 本体 (シングルスレッド版)
- `Makefile`   : ビルド用。`check-int128` ターゲットで `__uint128_t` が使えるかをコンパイルして確認する。
  ソース側でも `__SIZEOF_INT128__` が未定義なら `#error` で停止する (二重チェック)。
- `COPYING`    : GPL v2 全文 (Ubuntu の /usr/share/common-licenses/GPL-2 をコピー)。
  ソース冒頭に「GPL v2 またはそれ以降」の告知と `SPDX-License-Identifier: GPL-2.0-or-later` を記載。

### アルゴリズム
1. エラトステネスのフルイで 2..max_prime の素数を求め、P≡1 (mod 4) 型のみ使う
   (P≡3 (mod 4) 型は x^2+1 を割らないため不要)。
2. 各 P について t^2≡-1 (mod P) の解 t を、平方非剰余 c から t=c^((P-1)/4) mod P で求める。
3. Hensel 持ち上げ `t' = t + j·P^k, j ≡ -((t^2+1)/P^k)·(2t)^{-1} (mod P)` で
   mod P^2, P^3, ... の解を求める。P^n < 2^64 となる全ての n について、解 t と P^n-t の
   2 個を QUEUE に push する (max_prime=65536 で合計 27,464 セル)。
   初期位置は s 以上で最初の x≡t (mod P^n)。e を超えるものは push しない。
4. QUEUE は x をキーにした最小ヒープ (二分ヒープ)。同一 x のセルを全て取り出し log(P) を合計する。
   P^k で割り切れる x には n=1..k の k 個のセルが届くため、log(P) を k 回足すと log(P^k) になる。
   取り出したセルの P を集めれば、重複度込みの素因数リストがそのまま得られる。
5. 素数 2 はQUEUEに入れず、この時点で調整する: x が奇数なら x^2+1≡2 (mod 4) なので
   2 がちょうど 1 回現れる → log 2 を加算し素因数リストに 2 を追加。
6. 合計 > log(x^2+1)·0.9 なら出力 (ゆるい基準)。
7. 取り出したセルは x に P^n を加えて再投入する。pop+push を別々に行わず、
   ヒープ先頭を置き換えて sift down 1 回で済ませている (結果は同じで約半分の手間)。
   x+P^n > e になるセルは捨てる。QUEUE が空になったら終了。
   QUEUE に入る x のみを訪問するので、どの素数でも割れない x は自動的に読み飛ばされる。

### 構造体の変更
依頼文の `struct sievel_cell {x, prime, log_prime}` には再投入時に加算する P^n が無かったため、
`uint64_t step` (= P^n) を追加した。並びは x, step, prime, log_prime で 24 バイト。

### 出力
- 形式: `x:p1,p2,...,pn.` (昇順、カンマ区切り、末尾はピリオド。CLAUDE.md の例に合わせた)
- 出力候補は 128bit 整数で x^2+1 を実際に割って検査する (候補だけなのでコストは小さい)。
  - 余りが 1 なら完全分解。
  - P^n ≥ 2^64 の重複度はセルが無いため、念のため割り算で重複度を補正する (極めて稀)。
  - max_prime を超える余因数が残った場合は `x:.` (コロンの後にドット1つのみ) と出力する。
    (下記「変更」参照)
- ログは `#` 始まりで stdout に出す (英語)。初期化情報、訪問した x の数、出力件数、
  完全分解件数、余因数付き件数、時間。
- 判定係数は `THRESHOLD_RATIO` (既定 0.9)。テスト用に `-DTHRESHOLD_RATIO=...` で変更可能。

### 引数・メッセージ
- `sieve4n1 スレッド数 s e max_prime`。スレッド数はシングルスレッド版では無視 (1以上の整数かは検査)。
- s≥2, s<e, e≤2^64-1, 2≤max_prime≤65536。10進整数のみ受け付け、符号や余分な文字はエラー。
- e は検索範囲に含む (s ≤ x ≤ e)。
- `-h` / `--help` でヘルプ。LC_ALL → LC_MESSAGES → LANG の順で最初に設定されているものが
  `ja` で始まれば日本語、そうでなければ英語。引数エラーも同様 (stderr)。

### 境界・オーバーフロー対策
- 初期位置計算は 128bit で行い、2^64 を超えたら push しない。
- 再投入判定は `step > e - x` で行う (`x > e - step` は step > e のときアンダーフローするため。
  開発中にこれで無限ループになったので修正した)。
- x^2+1 は `__uint128_t` で計算。閾値は double で log(x·x+1) を計算 (x≤2^64 でも double で表現可能)。
