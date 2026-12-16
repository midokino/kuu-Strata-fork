# kuu-Strata

**DeepSeek-V4.1-Flash on one 12 GB GPU — an unofficial Strata fork**

![kuu-Strata: kuu fast against ISTA's 2.25 bpw quant as is - code, mixed long jobs, 30K prompt read, AIME 2026, GPQA Diamond, HumanEval+](docs/img/kuu-strata-card.png)

kuu-Strata is an unofficial fork of [Strata](https://github.com/Niko1221/Strata) **v0.2.12** that keeps the DeepSeek-V4.1-Flash engine
(`src/dsv41`, `strata-dsv41.exe`, upstream's port of Project Maya's `maya-ds4`) and tunes it for **one 12 GB GPU and 64 GB of RAM**. Upstream removed DeepSeek in
0.2.14; this branch does not follow upstream after 0.2.12.

It is a hobby project: one PC, measured carefully, no support. It is not affiliated with Strata, Project Maya,
DeepSeek or ISTA-DASLab.

- **No binaries, no installer.** Build the engine from source ([Building](#building)) and run `serve/server.py` from
  this checkout with a model config ([Settings on the reference PC](#settings-on-the-reference-pc)).
- **Upstream's README** (the app, the installer, the other models) is kept as [README.upstream.md](README.upstream.md).
  Its download links install the current upstream Strata, which no longer has DeepSeek.
- The speedups are software only; the numbers below are from one PC and will differ on others.

## Result on the reference PC

![Memory layout and speed on the reference PC](docs/img/kuu-strata-summary.png)

Ryzen 7 9700X (105 W in BIOS) · RTX 5070 12 GB · DDR5-5600 64 GB (dual channel) · one PCIe 4.0 NVMe (Crucial P310 1 TB) ·
Windows 11 · model: ISTA-DASLab DeepSeek-V4.1-Flash-1017 GSQ-RCO **IQ2_XS (2.25 bpw)**, 5 of 6 experts, DSpark drafter
on, 128K context.

### Speed

| | upstream as installed (Strata 0.2.7, 10/29) | starting point (11/12: drafter on, 5 experts, nothing skipped) | kuu precise (11/20) | kuu fast, 11/24 engine | **kuu fast, 12/8 engine (default)** |
|---|---|---|---|---|---|
| short replies (4 kinds, averaged) | about 6.7 tok/s | 12.0 tok/s | 22.4 tok/s | 30.9 tok/s | **32.7 tok/s** |
| mixed long generations ("wide": prose, code, tool calls, translation, thinking) | — | about 10 tok/s | 21.1 tok/s | 30.7 tok/s | **31.7 tok/s** |
| code, temperature 0 | 4.6–4.9 tok/s | — | 24.2 tok/s | 35.8 tok/s | **36.4 tok/s** |
| prompt read, 4.6K tokens (1st / 2nd run) | 56–68 tok/s | 128 / 137 tok/s | 152 / 163 tok/s | 209 / 227 tok/s | **208 / 227 tok/s** |
| prompt read, 30K tokens | — | 414 / 431 tok/s | 442 tok/s | 792 tok/s | **729 tok/s** (674 / 784) |

The 10/29 column was measured while the engine inherited a low disk priority from the program that started it (upstream fixed
that later, #4733), so its prompt reads are lower than they should be; upstream's own DeepSeek doc gives about 4.7 tok/s
for an RTX 5070 with 64 GB of RAM, which matches its code speed. Generation speed moves 3–8 % from run to run, so every
column was measured in one session against itself, with the same scripts (short replies twice, the 30K prompt, "wide"
once at temperature 0 and once at 0.7, code six times).

The last column is the default today: kuu fast's skip settings plus the 11/30–12/7 changes (per-layer skip multipliers,
the shared-expert rescue, the answer opener, and the CUDA graph's row copies by a kernel; [below](#what-changed)). It was
measured on 12/8 after a restart, with about 55 GB of RAM free before the server started. **The 30K prompt read depends
on free RAM**: the same engine read it at 411–429 tok/s the night before, with about 6 GB more in use by other programs
(a browser, chat and game launchers), because the 36 GB RAM store and the prompt path then compete for memory. The two
30K runs (674 and 784) are within the spread seen on other days (680–790).

### Accuracy and quality

| | kuu precise | kuu fast, 11/20 engine | **kuu fast, 12/8 engine** | for comparison |
|---|---|---|---|---|
| AIME 2026 (30 problems, one run) | — | — | **29 / 30 (96.7 %)** | 100 %: DeepSeek's report, original weights |
| GPQA Diamond (198 questions, one run) | 89.4 % | 89.9 % | 88.6 % on the first 79 (70 / 79) | 90.40 %: ISTA-DASLab's card for this quant; 90.91 % original |
| HumanEval / HumanEval+ (EvalPlus 0.3.1, temperature 0, no thinking) | 95.7 / 89.6 % | 94.5 / 90.2 % | — | — |
| KL divergence against the BF16 model (wikitext-2, 20 × 512 tokens, a lower bound) | 0.315 | — | 0.391 | 0.280: this quant with 6 experts and nothing skipped |
| long Japanese answers that loop (60 runs, temperature 0) | — | — | 1 / 60 | 3–5 / 60 without the 12/6 shared-expert rescue |

**AIME 2026** (the 30 problems of AIME I and II 2026, MathArena's instruction "put your final answer within \boxed{}",
temperature 1.0, top_p 1.0, reasoning effort max, no thinking budget, up to 261,000 tokens on a 256K context, no tools,
one run on 12/8): **29 of 30**, 4.3 hours in all. Every answer ended on its own; the longest (problem 15) took 108K tokens
and 57 minutes, so a 128K context is not enough for it. The one miss (problem 13) was a slip of mental arithmetic early in
otherwise correct reasoning (503 × 19 written as 9577 instead of 9557), not a cut-off; the 12/1 engine got that problem
right. That 12/1 engine (without the shared-expert rescue) scored 28 / 30 at 128K, and missed problem 15 even at 256K.
DeepSeek's technical report gives 100 % for the original model at its highest effort.

**GPQA Diamond** (198 questions, the simple-evals / LightEval prompt, reasoning effort 50, temperature 1.0, 32,768
tokens for thinking and answer, no separate thinking budget, kuu precise, one run): **89.4 %** (177/198;
95 % interval 84.3–93.0 %; physics 94.2 %, chemistry 87.1 %, biology 78.9 %; 20 questions had their thinking closed near
the token limit, 10 of them still right). For reference, ISTA-DASLab's card gives 90.40 for this quant and 90.91 for the
original model (their run count and sampling settings are not published); one question's difference is well inside a
single run's noise. kuu fast on the 11/20 engine, KL three times kuu precise's against the unskipped quant, got
**89.9 %** (178/198) under the same conditions, thinking at 26.7 tok/s instead of 21.8: 169 questions right in both runs,
8 only in kuu precise, 9 only in kuu fast. On the 12/8 engine the run was stopped after 79 questions (70 right, 88.6 %;
on the same 79 questions the earlier kuu fast runs had 73 and 74, and a 79-question run at temperature 1.0 moves by about
3 questions). Code came out the same way on HumanEval+: one or two problems apart either way, although only 25 of the
164 solutions were word for word the same.

Two other GPQA runs, for context: with the server's thinking budget left at 4,000 tokens by a client setting, the same
setup scored 83.8 %; re-asking only that run's 32 misses without the budget turned 17 into right answers (92.4 %, an
upper bound, since re-asking only the misses also recovers the ones lost by chance). A benchmark with thinking should
always send its own thinking budget.

**KL against BF16**: [Basalt](https://huggingface.co/datasets/jesdga/basalt-kld-bases) published a BF16 reference for
DeepSeek-V4.1-Flash (wikitext-2, 512-token chunks, the first 256 tokens of each read as the prompt). On its first 20
chunks (5,100 scored tokens), with this engine's top-64 log-probabilities against the reference's top 256, which makes
it a lower bound of llama.cpp's KLD:

| | KLD (lower bound) | same top token | PPL ratio |
|---|---|---|---|
| this quant, 6 experts, nothing skipped | 0.280 | 86.5 % | 1.163 |
| this quant, 5 experts, nothing skipped | 0.284 | 85.9 % | 1.189 |
| kuu precise | 0.315 | 85.1 % | 1.218 |
| **kuu fast, 12/8 engine** | **0.391** | **82.9 %** | **1.301** |

For scale, Basalt's table for the same reference gives UD-Q2_K_XL 0.150, UD-IQ2_XXS 0.241, UD-IQ1_M 0.278 and GSQ-RCO
IQ2_XXS 0.431. So the 2.25 bpw quant itself sits near UD-IQ1_M on English text, and kuu fast's skipping adds about 40 %
of the quant's own loss on top. It is English encyclopedia text only; the per-language numbers below use the unskipped
quant as the reference, and the benchmarks above are what the skipping was judged by.

Earlier KL numbers in this README (11/20: kuu precise 0.057, kuu fast 0.183) were against the same quant with 6 experts
and nothing skipped, over 3 segments and 3,000 positions, and are not comparable with the table above. The 11/30–12/7
changes were judged on a "window 5" score against the same unskipped quant (Japanese, English and agent segments):
there, the 12/8 engine is at 0.140 overall and 0.069–0.075 on Japanese, against about 0.15 and 0.080–0.089 before the
12/6 shared-expert rescue.

## What changed

All engine changes are in `src/dsv41` and are environment variables, off unless set (one exception, noted). The
server's additions are keys of the model config, off unless set. They are grouped by who can use them:

- **[General](#general-speedups-any-platform)**: the engine's own logic, on any OS and any GPU backend. One needs a
  CPU with AVX-512 VBMI.
- **[Server](#server-any-platform)**: `serve/server.py` and the web app.
- **[CUDA (NVIDIA) only](#cuda-nvidia-only-speedups)**: CUDA kernels and CUDA graphs. On HIP or Metal builds they do
  nothing or are compiled out.
- **[Windows only](#windows-only-speedups)**: fixes and settings for how Windows handles files, video memory and
  process priority.

Everything was measured on one PC (Windows 11, RTX 5070). "Identical output" means the same token ids in `--score`
runs; "KL" is against the same model with 6 experts and nothing skipped, unless it says BF16.

### General speedups (any platform)

| setting | what it does | measured |
|---|---|---|
| `STRATA_DS4_RAM_SKIP_W=0.10`, `STRATA_DS4_DISK_SKIP_W=0.20` (upstream switches; kuu fast: `0.26`) | leave out CPU-lane experts lighter than 10 % of the token's route weight, and those under 20 % that are not in RAM | the main speedup (12 → 20 tok/s); KL 0.036 → 0.064 |
| `in_ram()` counts the RAM store | the disk rule sees the store's experts as in RAM | correctness; no speed change measured |
| `STRATA_DS4_DEFER=3`, `STRATA_DS4_DEFER_W=0.20` (kuu fast) | Expert Deferral (KTransformers, SOSP '25): light experts' output added one layer late, so the CPU overlaps the GPU's attention | part of kuu fast's +26–32 % on generation |
| `STRATA_DS4_PROMPT_SKIP=2` (upstream switch, kuu fast) | DeepSeek's own serving's long-prompt skip: past layer 20 only the last 128 rows | part of kuu fast's prompt-read gain |
| `DS4_MTP_VRAM_GB` (cap, default unlimited) + `--dspark on` | caps the DSpark drafter's experts in VRAM so the trunk keeps room (0.5 GB used), so the drafter can stay on | code +29 %, thinking +22 %, prompt reads unchanged |
| RAM store size classes per layer | the store's slots sized per layer instead of the largest layer's | more experts in the same RAM |
| `STRATA_DS4_DSPARK_LAZY=1` (from Project Maya's `DS4_DSPARK_LAZY`) | the drafter head stops at the first draft the confidence cut drops | +2–5 %, identical output |
| `STRATA_DS4_LM_AHEAD=1` | during a long prompt, read the next layer's likely experts ahead | 30K read +7 % |
| `STRATA_DS4_EG_RING=8` (after reading Xolotl's Engram prefetch) | the prompt path's Engram rows read ahead by a helper thread | 30K read +6 %, identical output |
| `--prefill-chunk 8192` + `STRATA_DS4_LEND_ALL=1`, `STRATA_DS4_LEND_ROOM=1.2` (11/24) | prompts in 8K chunks instead of 4K, so each layer's experts cross PCIe half as often. Upstream lends a chunk's buffers the tail of the VRAM expert slots only for MXFP4 packs; `LEND_ALL` does it for the i-quant packs too (without it, 8K chunks cost 160 of 288 VRAM experts and decode drops 15–20 %) | 30K read 50.5 → 42.1 s (+20 %), 4.6K +11 %; decode, short replies and "wide" unchanged |
| `STRATA_IQ_XXS_PERM=1` (11/23) — **CPU: AVX-512 with VBMI and VPOPCNTDQ** (Ryzen 7000 / 9000, Intel Ice Lake and later server or workstation parts; other CPUs keep the existing rows automatically) | the CPU lane's IQ2_XXS blocks (60 % of the expert bytes) decoded with permute instructions (`vpermb`, `vpermt2w`, `vpmultishiftqb`) instead of 32 table loads a block | −5.5 % time a token, identical output; the 1-token kernel 46 → 53 GB/s on 8 threads |
| `STRATA_DS4_IQ2Z=1` (12/16) — **CPU: AVX-512 with VBMI, BITALG, VNNI and GFNI** (written for and measured on Zen 5; other CPUs keep the existing rows automatically) | the CPU lane's IQ2_XXS, IQ2_XS and IQ2_S rows for calls of up to 8 tokens (`src/dsv41/iq2z_rows.cpp`): a block's 32 grid entries looked up together in registers, the signs of 64 values as one mask, after the manner of Project Maya's IQ2_XXS rows | bit-identical to ggml's `vec_dot`. 1-token kernel on 8 threads: IQ2_XXS 47 → 57 GB/s, IQ2_XS 33 → 57, IQ2_S 34 → 49. Generation 31.1 → 33.8 tok/s (+8–9 %, two runs each) on our current settings, where Maya's IQ2_XXS rows were already on. With `DEFER_BUDGET=1` the faster lane also defers a little more (KL against BF16 +3 %) |
| `STRATA_DS4_MAYA_IQ2XXS=1` (12/14) — **CPU: AVX-512 with VBMI, BITALG and VNNI** | the IQ2_XXS rows of Project Maya v1.2.16 (MIT) for calls of up to 6 tokens; `IQ2Z` goes first where both are on | bit-identical; 1-token kernel 47 → 52 GB/s. For a CPU without GFNI |
| the IQ2_XXS DSpark drafter (`tools/dsv41/drafter_pack.py`, [below](#the-dspark-drafter-in-iq2_xxs)) | the drafter requantized from 8 GB Q8_0 | 1–2 GB of RAM back, acceptance unchanged (86–88 %) |
| `STRATA_DS4_SKIP_LAYER_MUL="0-14:0.875,15-19:0.9,35-39:0.9,20-34:1.2"` (12/1; `_RAM` / `_DISK` / `_DEFER` variants scale one rule only) | per-layer multipliers on the skip and deferral thresholds: skip less in the first 20 layers and the last 5, more in layers 20–34. Chosen by a designed experiment (a definitive screening design over layer bands, then a central composite design around the best point, then checked again with drafts on) | the same speed; KL −18 % on Japanese and −17 % on English text, +3 % on agent turns |
| `STRATA_DS4_SKIP_SHARED=1` (12/6) | inside a verify window, a row's skip of an expert is taken back when another row of the window computes that expert anyway (its weights are already read, so it costs compute only) | KL −15 % on Japanese, −6 % overall; long Japanese answers that loop 4 / 60 → 1 / 60; speed unchanged (short replies −0.9 %, inside the noise). With it, raising the disk threshold to 0.27–0.28 for speed came out worse than without it, so the gain is kept as quality |
| `opener=N` in the engine's request (11/30; the server sends it with `answer_opener_noskip`, [below](#server-any-platform)) | the prompt's last token and the answer's first N tokens are computed with no skips and no deferral | long Japanese answers that began by copying the question and then looped: 22 → 8 of 30; speed unchanged |

The skip rules decide by the weight of an expert in a token's route and by whether the expert is in RAM, so what is
skipped depends on what the RAM store holds at that moment. In long Japanese answers, that made some answers start by
restating the question and fall into repeating whole sentences. The opener, the shared-expert rescue and the server's
loop rescue below are three answers to that; together the long-answer loops went from 3–5 in 60 to 1 in 60, against
0 in 12 with nothing skipped.

### Server (any platform)

Keys of the model config (the JSON next to `args` / `env`), read by `serve/server.py`. A config without them behaves as
upstream.

| config key | what it does | measured |
|---|---|---|
| `STRATA_DS4_SHARED_LEAST=128`, `STRATA_DS4_PREFIX_MIN=128`, `STRATA_DS4_PREFIX_KEEP=3` (in `env`) | keep a short shared system prompt's start in the prefix cache | agent tool-approval turns 12 s → 6 s |
| `"answer_opener_noskip": 1` (11/30) | sends `opener=1` with every request ([above](#general-speedups-any-platform)) | see above |
| `"answer_loop_stop": true` (11/30) | every 256 output tokens, look at the answer's last 600 characters; if 40 % or more of their 20-character pieces appeared earlier in the answer (code blocks left out), end the reply as `length`. Until 12/16 it was 60 %, and the earlier text was compared at every fifth character only, so a loop was seen only when its period happened to line up: on our 4,796 saved answers the fix finds 124 of 169 loops instead of 69, with no false alarm on the 3,946 clean ones. The web app says why under the reply and shows a "Loop" badge in the Monitor. It also stops repetition the user asked for ("write it 100 times") | ends a looping answer instead of filling the token limit |
| `"answer_loop_rescue": 2` (12/7; needs `answer_loop_stop`) | instead of ending, rewind the answer to just before the first copy of the repeated stretch (the first 40-character run in the last 1,800 characters that was written before) and let the model write on, up to N times; then end as above. Text already streamed is not taken back: a one-line note is streamed before the rewrite (the note is in Japanese in this version) | 30 loop-prone Japanese prompts: 6 rewinds, 5 of them then finished without a loop |
| `"strata_answer_prefix": "..."` (12/7, a request field) | the answer starts with this text (thinking off), for continuing a cut-off answer | — |

### CUDA (NVIDIA) only speedups

The build in this fork is CUDA only. These are CUDA kernels or CUDA graphs; a HIP or Metal build leaves them out or never
takes them.

| setting | what it does | measured |
|---|---|---|
| `STRATA_DS4_GRAPH=3` + `STRATA_DS4_SEQ_ALIGN=1` (11/23) | **CUDA graphs** for the decode layers. Every launch and copy of a layer is recorded once (a "tape") and replayed from a kept graph from then on; the values that change from step to step (positions, row lists, mailbox slots) live in fixed device slots, so one graph serves every step. A layer that cannot be recorded plays its tape as ordinary launches | −3.8 % time a token, identical output |
| `STRATA_DS4_MV_R=2` (11/23) | the dense Q5_K / Q6_K matrices (attention, shared experts) with 2 rows a warp, each column's activations loaded once for both. A verify window's 16-column GEMV was running at a third of the 1-column one's bandwidth | −3.2 % time a token, identical output |
| `DS4_FAST_ATTN=1` (11/24; upstream's switch, HIP only until now) | the chunked prompt's sparse attention on the tensor cores: upstream's RDNA4 WMMA scheme ported to `mma.sync` m16n8k16 (FP16 in, FP32 sums, sm_80 and later; 16 heads of one query a block, the softmax rescaled per head in registers). The sums' order differs from the scalar kernel's, so the output is not bit-identical | sparse attention 7.4 → 2.2 s, 30K read 41.6 → 36.6 s (−12 %); first-token KL against the scalar kernel inside the run-to-run spread of the scalar kernel itself (0.033–0.038 against 0.039) |
| `STRATA_DS4_ROUTER_BF16=1` (the idea of Project Maya's `MAYA_DS4_ROUTER_BF16`, own kernel) | keep the router in BF16 (as stored) instead of an F32 copy; the same sums | +19 experts in VRAM, identical output |
| the BF16 router in 4 × 8 tiles (11/24; **on by default**, `STRATA_DS4_ROUTER_TILE=0` turns it off) | over a prompt's chunk, one warp computes 4 router rows × 8 tokens, each value loaded once for the tile's 32 dots; every dot keeps the row-at-a-time kernel's own order (`DS4_ROUTER_TILE_CHECK=N` compares the two: 60 of 60 identical) | router 1.22 → 0.63 s on a 30K prompt (about −0.5 s), identical output |
| `STRATA_DS4_ROWS_KCOPY=1` (12/7; with `GRAPH=3`) | inside the decode graph, the row lists and the Engram rows go from host to device through a one-block copy kernel instead of memcpy nodes. On Windows (WDDM) each host-to-device memcpy node in a graph left the GPU idle for about 72 µs, about a tenth of the time in an Nsight Systems trace (look for the gaps around `CUPTI_ACTIVITY_KIND_MEMCPY`); on Linux the gain may be smaller | short replies +6.3 %, "wide" +7.4 % at temperature 0 and +3.4 % at 0.7, identical output |

### Windows only speedups

| setting | what it does | measured |
|---|---|---|
| `STRATA_DS4_DROP_SHARDS=1` | after the load, close the expert shards' buffered file handles and views, leaving unbuffered handles only. On Windows a file kept open buffered (or mapped) made the unbuffered reads of the same file slow (the code runs everywhere; the problem was found and measured on Windows) | prompt read +7–17 % |
| `--reserve-mib 200` (a setting) | keep 200 MiB of VRAM free. Below about 150 MiB, Windows (WDDM) silently moved VRAM into shared system memory: no error, just slower | avoids a silent slowdown |
| start the server at task priority 4, not 7 (Task Scheduler) | a scheduled task at priority 7 gives its process memory priority 2, and Windows trimmed the 36 GB RAM store out within about 10 minutes of idling | keeps the RAM store resident |
| the engine's I/O priority (upstream #4733, fixed in 0.2.10) | before 0.2.10 the engine inherited the I/O priority of the program that started it; started from a low-priority shell, every disk read ran at low priority | prompt reads about 1.5× (why the 10/29 column's prompt reads are low) |

Also on Windows: the weekly "Optimize Drives" task (re-trim of an SSD) runs while the PC is idle, and a benchmark that
overlaps it reads the experts from a busy SSD (on the reference PC: Mondays around 10–11 am).

### Measured and **not** adopted

(kept, off by default, so the numbers can be reproduced)

| setting | idea | result |
|---|---|---|
| `STRATA_DS4_DEFER_BUDGET=1`, `_DEFER_US_MAX` | defer only what fits the CPU's idle time, the budget learned online | KL 0.097 → 0.089 against plain deferral at the same cap, the same speed/KL line |
| `STRATA_DS4_WIN_CUT` | drop a verify window's tail rows when their new experts cost more than their chance of being accepted | +0.4 % |
| `STRATA_DS4_ACE=1`, `_NORM_DUMP`, `_NORM_FILE` | ACE-style skip (arXiv 2609.05228): weight × expert norm | no point beyond the plain rule's line |
| `STRATA_DS4_DRAFT_RAM_W` / `_DRAFT_DISK_W` | higher skip thresholds on draft rows only | big quality loss |
| others in `4d3b2d3a` | routing / budget variants F1, F2, E2, A2, A3 | none beat the plain rule |
| `STRATA_DS4_GRAPH=2` | per-layer stream capture | replaced by `GRAPH=3` |
| `STRATA_IQ_XXS_PERM=2` | the permute decode for IQ2_XS (a 16-register table) | +7–10 % on IQ2_XS calls in the bench, no change in total time |
| `DS4_GG_IQ512=1` | IQ2_S on AVX-512 | no change |
| `STRATA_DS4_CPU_LANE=smt` | the CPU lane on both threads of every core | −3–4 % per CPU-lane call, the same total time |
| GEMV through shared memory, hoisted sums, fewer registers | — | none beat `MV_R=2`; at 6 columns it is bound by instruction issue |
| `--prefill-chunk 12288` / `16384` | fewer chunks still | the lending room ends at 8K: 12K and 16K left 32 and 0 experts in VRAM, much slower |
| `DS4_RING_MB` 1200 / 2400 | a larger streaming ring for the prompt path | the ring's VRAM came out of the VRAM experts: slower |
| `DS4_FAT_ROWS=64` | busy experts as FP16 cuBLAS GEMMs | expert kernels 9.1 → 7.8 s, the prompt the same (it waits for PCIe, not for compute) |
| the layer-major state's copy out and copy in overlapped (two directions of PCIe at once) | — | no change |
| `STRATA_DS4_WSPLIT=1` (12/6) | split a verify window's rows in two halves, layer-interleaved, so the GPU's part of one half runs while the CPU lane computes the other's experts | 4–14 % slower in every setting (the halves read some experts twice); without skips the KL is the same split or not |
| `STRATA_DS4_AHEAD_KEEPSKIP` (12/6–7, a first cut) | with the router's lookahead on, keep judging the disk skip by whether the expert was in RAM before the lookahead read it | the read-ahead experts stay in the store and count as in RAM from the next token, so fewer SSD skips; on the same speed/KL line as the disk threshold |
| `DS4_AHEAD=1`, `DS4_AHEAD_EXTRA=-4` (the router's lookahead, top 1; 12/7) | read the next layer's most likely expert ahead | KL −11 % (−4.5 % against BF16) for 3.6–4.5 % less speed: not in the default, undecided. All of the lookahead's picks: 10–25 % slower (more reads than the SSD can serve) |
| `STRATA_DS4_AHEAD_NOREAD`, `STRATA_DS4_AHEAD_MEAS` (12/7, measurement) | how much of the SSD demand a lookahead could cover, by rank | the top pick covers 56 % at 3.1 reads a token, the top two 79 % at 8.3 (past the SSD's spare rate); one layer ahead hides about 0.8 ms of a 3 ms read: +0–2 % at best |
| `STRATA_DS4_STAT_LOG`, `STRATA_DS4_SKIP_TRACE`, `STRATA_DS4_PROF_MTP` (diagnostics) | per-request skip, store and wait counts in the engine log; per-layer skip records; the CPU lane's time split between the trunk and the drafter | the drafter uses 1–2 % of the CPU lane's time; the lane is idle 18–40 % of a token |

Where the time goes now: decode is two thirds the CPU lane's expert compute, at about 43–48 GB/s of the 9700X's ~60 GB/s
read limit before `IQ2Z` (12/16), which brings the 1-token kernel itself to 49–57 GB/s; waiting for the SSD is 2–6 ms of a token (6–15 %). A 30K prompt is about 26 s of experts crossing PCIe
(every chunk sends each layer's ~3 GB again) and about 10 s of the last 128 rows' experts read from the SSD at its limit,
and it slows down sharply when free RAM runs short. The next step is fewer bytes (a smaller quant), not faster kernels.

## Getting DSpark drafts on a 12 GB card

Upstream's `--dspark auto` measures a few answers at start and, on a 12 GB card, decides to leave the drafter off (the
DeepSeek doc says the same for an RTX 3060). Forcing it on made code about 30 % and thinking 10–20 % faster, but prompt
reading collapsed: a 4.6K-token prompt took 546 s. The drafter's 384 experts took VRAM first and left the trunk layers
no slots, so the chunked prompt path could not borrow room. Requantizing the drafter to 2 bits did not help (a drafter
expert is about as big as a trunk expert). The fix is an engine change: `DS4_MTP_VRAM_GB` caps the drafter's share of
VRAM (commit `19cbf656`). With 0.5 GB, the drafter stays on, code is +29 % and thinking +22 %, and prompt reads are what
they were. The IQ2_XXS drafter (next sections) then gives 1–2 GB of RAM back, which keeps long prompts fast when RAM is
tight. DSpark acceptance is 86–88 %.

## Where the changes are

The rest of the tree is upstream Strata v0.2.12 as released (`146df3c4`), apart from the READMEs and upstream's GitHub
automation (workflows, issue templates, funding links), which were removed, and four upstream tests adjusted to match. The changes are in 33 files:

- `src/dsv41/`: `ds4_model.cu` (most of it), `ds4_kernels.cu` / `.cuh`, `ds4_launch.h` (the graph tape), `ds4_iq.cu` / `.cuh`
  (the multi-row GEMV), `ds4_store.hpp`, `ds4_os.hpp`, `ds4_gg_cpu.cpp`, `ds4_gguf.cu`, `ds4_pool.hpp`, `ds4_model.hpp`,
  `ds4_main.cpp` (the `opener` request key and the STAT line)
- `src/dsv41/iq2z_rows.cpp` / `.hpp` (the AVX-512 rows of IQ2_XXS, IQ2_XS and IQ2_S), `src/dsv41/maya_iq1v_rows.cpp` and
  `src/dsv41/maya/` (Project Maya's rows, MIT), `CMakeLists.txt`
- `src/kernels/cpu/iq_avx512.cpp` (the IQ2_XXS permute decode)
- `serve/server.py` (the shared system-prompt cache settings, the opener, the answer loop stop and rescue, the answer
  prefix), `serve/web/app.js` and `serve/web/locales/*.json` (the loop stop's note and badge),
  `tools/dsv41/drafter_pack.py` (IQ1 requant options)
- tests: `tests/dsv41/ds4_gguf_test.cu` (`--bench-iqmv`), `tests/dsv41/gg_dot_bench.cpp` (`--calls K`, the CPU lane's call shape)

To see them against upstream:

```sh
git remote add upstream https://github.com/Niko1221/Strata
git fetch upstream tag v0.2.12 --no-tags
git diff v0.2.12 main -- src serve tools
```

## Building

Windows, CUDA 13, Visual Studio 2022 Build Tools, a llama.cpp checkout for ggml:

```bat
set STRATA_GGML_DIR=C:/path/to/llama.cpp
set DSV41_ARCH=120-real
packaging\build_dsv41_windows.bat C:/path/to/build-dir
```

Copy `strata-dsv41.exe` into a folder next to the release engine's DLLs (`cublas64_13.dll`, `cublasLt64_13.dll`) and point
the model config's `exe` / `lib_dirs` at it.

## The DSpark drafter in IQ2_XXS

The 8 GB Q8_0 drafter leaves too little RAM on a 64 GB machine. Requantizing DeepSeek's own drafter (the three shards
`model-00044..46-of-00048` of the official checkpoint) keeps the acceptance rate (86–88 %) and frees 1–2 GB:

```bat
python tools\dsv41\drafter_pack.py --dir <folder with the three shards>
python tools\dsv41\drafter_pack.py --dir <same folder> --requant iq2 --experts IQ2_XXS --dense Q8_0 --lib <llama.cpp>\ggml-base.dll --jobs 12
```

Then build a pack with it (`pack_gguf.py --drafter`) and copy the six `dspark_*` lines of `ds4.txt` from a working pack:
`pack_gguf.py --drafter` writes them as 0 and the drafter is then silently not loaded.

## Settings on the reference PC

Two presets in the model config: `args` and `env` for the engine, and three server keys at the top level of the same
JSON (the card at the top is kuu fast).

### kuu fast (the default)

```json
"answer_opener_noskip": 1,
"answer_loop_stop": true,
"answer_loop_rescue": 2,
"args": ["--max-context", "131072", "--eos", "1", "--vision", "off", "--dspark", "on", "--dspark-conf", "0.65", "--reserve-mib", "200",
         "--prefill-chunk", "8192"],
"env": {
  "DS4_MTP_VRAM_GB": "0.5",
  "STRATA_DS4_DISK_SKIP_W": "0.26",
  "STRATA_DS4_RAM_SKIP_W": "0.10",
  "STRATA_DS4_SKIP_LAYER_MUL": "0-14:0.875,15-19:0.9,35-39:0.9,20-34:1.2",
  "STRATA_DS4_SKIP_SHARED": "1",
  "STRATA_DS4_DEFER": "3",
  "STRATA_DS4_DEFER_W": "0.20",
  "STRATA_DS4_PROMPT_SKIP": "2",
  "STRATA_DS4_DROP_SHARDS": "1",
  "STRATA_DS4_DSPARK_LAZY": "1",
  "STRATA_DS4_LM_AHEAD": "1",
  "STRATA_DS4_ROUTER_BF16": "1",
  "STRATA_DS4_EG_RING": "8",
  "STRATA_DS4_GRAPH": "3",
  "STRATA_DS4_SEQ_ALIGN": "1",
  "STRATA_DS4_MV_R": "2",
  "STRATA_IQ_XXS_PERM": "1",
  "STRATA_DS4_LEND_ALL": "1",
  "STRATA_DS4_LEND_ROOM": "1.2",
  "DS4_FAST_ATTN": "1",
  "STRATA_DS4_ROWS_KCOPY": "1",
  "STRATA_DS4_IQ2Z": "1"
}
```

On a non-NVIDIA build leave out `GRAPH`, `SEQ_ALIGN`, `MV_R`, `DS4_FAST_ATTN` and `ROWS_KCOPY`; on a CPU without
AVX-512 VBMI `IQ_XXS_PERM` and `IQ2Z` turn themselves off. The speed settings (`DROP_SHARDS` down to `IQ2Z`) keep the output
the same or within run-to-run noise and go into kuu precise as well. The reference PC also sets `STRATA_DS4_SHARED_LEAST`,
`STRATA_DS4_PREFIX_MIN` (128) and `STRATA_DS4_PREFIX_KEEP` (3) for an agent's shared system prompt, and its launcher
sets `DS4_STORE_GB` (the RAM store's size) to the free RAM less 14 GB, at most 36.

What makes it "fast" is more skipping of light experts that are not in RAM, deferral of the light experts that remain,
and the shorter prompt skip; the per-layer multipliers, the shared-expert rescue and the opener (11/30–12/6) take back
part of the quality that costs, at the same speed. Against kuu precise it is about +30 % on generation and matched it on
GPQA Diamond (89.9 / 89.4 %) and HumanEval+ (base 94.5 / 95.7 %, plus 90.2 / 89.6 %); against the BF16 model its KL is
0.391 where kuu precise's is 0.315 ([above](#accuracy-and-quality)).

`answer_loop_stop` also ends repetition the user asked for; leave it out if that matters more than the occasional loop.
`--reserve-mib 200` and the 105 W BIOS setting depend on the machine: below 150 MiB the reference PC's VRAM spilled into
shared memory, which Windows does silently (slower, no error).

### kuu precise (closest to the unskipped model)

kuu fast with less skipping and no deferral. In `env`, change one value:

```json
  "STRATA_DS4_DISK_SKIP_W": "0.20",
```

and remove `STRATA_DS4_SKIP_LAYER_MUL`, `STRATA_DS4_SKIP_SHARED`, `STRATA_DS4_DEFER`, `STRATA_DS4_DEFER_W` and
`STRATA_DS4_PROMPT_SKIP` (kuu precise was measured without them; the multipliers were tuned for kuu fast). The server
keys can stay. `STRATA_DS4_DISK_SKIP_W=0.24` alone is a step in between (+18 % on mixed long jobs).

## Credits

- [Strata](https://github.com/Niko1221/Strata) by Niko1221 and the Strata contributors (MIT) — the engine this is built on.
- [Project Maya](https://github.com/mw00/project-maya) by Peasant Smith and the Project Maya contributors (MIT) — the DeepSeek
  engine itself (`src/dsv41` is upstream Strata's port of Maya's `maya-ds4`; notice in `third_party/project-maya`), and
  later the lazy drafter head, the BF16 router and several ideas measured here; see `NOTICE`.
- [Xolotl](https://github.com/Indras-Mirror/Xolotl) — the Engram prefetch idea; [Strata-xeno](https://github.com/xenodeve/Strata-xeno)
  — an earlier Expert Deferral attempt (#254).
- DeepSeek-V4.1-Flash by DeepSeek (MIT); the GSQ-RCO quants by ISTA-DASLab; the DSpark drafter GGUF by Unsloth.
- Basalt — the BF16 KL reference for DeepSeek-V4.1-Flash ([jesdga/basalt-kld-bases](https://huggingface.co/datasets/jesdga/basalt-kld-bases));
  MathArena — the AIME instruction.
- Papers: H. Chen et al., *KTransformers: Unleashing the Full Potential of CPU/GPU Hybrid Inference for MoE Models*,
  SOSP '25 (Expert Deferral); *ACE* (arXiv 2609.05228); EcoSpec (arXiv 2607.12696) and DraftExpert (arXiv 2607.24434)
  for the window cut.
- Written together with Claude (Anthropic); the commits say so.
