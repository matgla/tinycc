# 8. Code quality and NEON

[Plan index](README.md)

## Goal

`aarch64-tcc -O2` against gcc -O2 on the rig Pi, measured the way the x86_64
table was ([x86_64 code quality](../x86_64_target.md#code-quality-2026-11-26)):
`tests/benchmarks`, each benchmark x1000, best of three, geometric mean of tcc
time / gcc time over the benchmarks that run >= 0.05 ms, both binaries back to
back.  x86_64 went 4.95 -> 0.925; the target here is the same order of steps,
reusing what is ARM-shaped.

## Measuring on the shared Pi

- Build on the dev box, copy, run on the Pi (step 2's runner).
- Before each run: no board lock held (`scripts/rig/boards.py list`), note
  `systemctl is-active minecraft` and players online
  (`~/mc/rcon list`, read only); a run with players online is marked and
  repeated later if its numbers move.
- `taskset -c 3` on one core; no priority raise (no root), so best of three is
  the noise filter; compare binaries back to back.
- Record in a table here, one row per change, as x86_64 did.

## What A64 gets from the ARM side

The ARM backend's optimisations are hooks or Thumb-gated passes; each one
that is about the ISA family (not Thumb's 16-bit encodings) is turned on:

| ARM feature | A64 counterpart |
|---|---|
| barrel-shifted operands (`barrel_shift`) | shifted-register operands, `add x, y, z, lsl #3` |
| MLA / MLS fusion | `madd` / `msub`, `smaddl` / `umaddl` |
| UBFX / SBFX / BFI fusions, `shift_pair_ubfx` | `ubfx`/`sbfx`/`bfi`/`bfxil` |
| `cbz` hooks | `cbz`/`cbnz`, plus `tbz`/`tbnz` for `x & (1 << n)` |
| LDRD/STRD pairing (`try_ldrd_*`, `try_strd_*`) | `ldp`/`stp`, also for q registers |
| post-increment addressing | post-/pre-index `ldr`/`str` |
| `subs_eq_select_01`, conditional ops | `cset`, `csel`, `csinc`, `csneg`, `ccmp` chains |
| interleaved word copy / block copy | `ldp`/`stp` q pairs |
| rodata anchor | `adrp` once per page per function (an `adrp` CSE) |

Turning each on: a test in `tests/ir_tests` (codegen shape via `-S` or
`objdump` on the dev box) + the benchmark row.

## A64-specific

- [ ] `adrp` CSE: one `adrp` per 4 KB page in a function, `:lo12:` offsets
      after it.
- [ ] Constants: `movz`/`movk` cost model in rematerialisation
      (`remat_imm_cheap`: 1 insn for bitmask immediates and 16-bit chunks).
- [ ] `csel` for small diamonds (if-conversion at the IR level exists for
      ARM's IT; here: one `csel` per merged value, no predication).
- [ ] `ccmp` for `a && b` compares feeding one branch.
- [ ] Addressing: `[x, w, sxtw #2]` folds the int-index sign extension.
- [ ] Leaf functions without a frame record (`-fomit-frame-pointer`
      equivalent, Linux only; macOS keeps x29).
- [ ] `__int128` add/sub as `adds`/`adc`, `umulh` (step 6 items moved here
      for aarch64).

## NEON

The x86_64 vectorizer (`x86_64-vectorize.c`, 2.6K lines) holds both the loop
analysis and the SSE2 emitter, the sum idiom (`x86_64-sum-idiom.c`) likewise.

- [ ] Split: loop analysis, legality, run-time overlap checks, the
      `__tcc_vloop#k` call protocol -> `source/opt/flat/loop/vectorize.c`
      (target-neutral), the emitter behind a `VecTarget` interface (lane
      widths, available ops, register file, how to splat/reduce/compare).
      x86_64 output byte-identical after the split.
- [ ] NEON emitter: 128-bit v registers, `mul .4s` (no pmuludq detour),
      `addv`/`uaddlv` for reductions, `cmgt`/`cmeq`/`fcmgt` masks, `bsl`/`bif`
      for selects, `sxtl`/`uxtl`/`xtn` for widening/narrowing,
      `ld1`/`st1` (or `ldr q`/`str q`), two groups per turn.
- [ ] Sum idiom on NEON (`lib/aarch64_vsum.S`), `__tcc_strlen` NEON
      (`lib/builtin.c` asm or intrinsics-free C + asm, after step 9).
- [ ] Vectorizer tests `929`..`937` run on aarch64 (they are C programs with
      expects: correctness is free once the gate runs them).

## TODO (order)

- [ ] Baseline row: everything in frame slots (as x86_64's first row).
- [ ] Allocator with all 26 GPRs / 32 FP registers, caller-saved first.
- [ ] Shifted operands, MLA, bit-field fusions on.
- [ ] `ldp`/`stp` prologue, spills, copies.
- [ ] `cbz`/`tbz`, `csel`/`cset`, `ccmp`.
- [ ] `adrp` CSE, constant cost model.
- [ ] Post-index addressing in loops.
- [ ] Partial/full unrolling tuned (`TargetTuning` from step 0).
- [ ] Vectorizer split, NEON emitter, sum idiom.
- [ ] Profile the remaining worst three benchmarks against gcc's code.

## Done when

The table has its rows and the geomean is below 1.2 (x86_64 reached 0.925;
the first target is "no worse than x86_64 was before its vectorizer").
