# source/backend/arch/arm/arm.c

## `arm_resolve_fpu`

- hash: cfde2c5050
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stub: ignores `mfpu` and always returns NULL (no FPU config).
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). NULL is the safe answer: the caller then sets `has_fpu = 0`, `fpu = NULL`.
**Tried.**  fpu1.c (opus verification; double/float + int division, -mcpu=cortex-m33): 2 of 2 lines ran, judge same.
**Open.**  `architecture_config.has_fpu` is therefore 0 even with -mfpu; consumers must use `tcc_target_has`/`feat` instead (not checked).

## `arm_target_init`

- hash: a2c4133116
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Resolves -mcpu/-march/-mfpu into a `thop_feat` set and fills `arm_target_dependent` and `architecture_config` (FP register count from the feature bits, `has_fpu`/`fpu` from `arm_resolve_fpu`).
**Needs.**
1. With -mcpu and no -march, march = the core's architecture (+ext tail kept); an explicit -march wins.
2. `mcpu_march` must outlive the call: `march_name` and the feat parse use it.
3. `thumb_march_for_mcpu` returning NULL (unknown core) must not be dereferenced (`strcspn(cpu_arch, ...)` at line 49).
4. `fp_reg_count` must match the FP features: d32 -> 64 S-slots, dp -> 32, sp-only -> 32, none -> 0.
5. `mcpu` must stay valid after the call (`mcpu_name = mcpu` stores the pointer).
**Checked by.**
1. lines 44-48 (and the warning, lines 49-51, is informational only).
2. line 43: `static` buffer.
3. NOTHING in this function: it relies on `tcc_error` (thumb.c: thumb_march_for_mcpu, line 251) not returning. Safe only if tcc_error aborts/longjmps; on a path that continues, line 49 passes NULL to strcspn, but only when march was given AND mcpu is unknown.
4. lines 72-75 (reads `feat` bits directly).
5. NOTHING here; caller arm-thumb-gen.c: arm_init passes `s->mcpu_str`, which lives as long as the TCCState.
**Tried.**  Read the conflict test (lines 49-50) for prefix confusion: `strncmp(march, cpu_arch, n)` with march shorter than the arch name differs at the NUL, so it warns; "armv8-m.main" against "armv8-m.main+dsp" does not warn. Only a warning, no codegen effect. The 3 open reports are about SSA fusions in the same file's generator tables, not about this function. fpu1.c (opus verification): 18 of 21 lines ran (not the conflict warning, 49-51), judge same.
**Open.**  Whether tcc_error returns in this fork (item 3); `-mfpu` combined with -mcpu feature tails (thumb_resolve_features) not examined here.

## `tcc_target_has`

- hash: 7ac204befb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps each capability enum to the matching 1-bit feature flag of the target (false for an unknown cap).
**Needs.**  none beyond the types (each flag is a 1-bit `uint64_t` field; bool conversion is exact).
**Checked by.**  n/a (trivial lookup; the enum list is all covered: DIV, FP_SP/DP/HP, DSP, SAT, BFX, COND_EXEC, MOVE_IMM_WIDE, VECTOR, SECURITY, POINTER_AUTH, LOB). `TCC_CAP_VECTOR` = `mve_int` only, `SECURITY` = `sec` only (not `sec_tt`): a naming choice, not a defect.
**Tried.**  nothing: no program can run it (opus verification: the only definitions are arm.c and x86_64.c; no caller of `tcc_target_has` anywhere in source/).
**Open.**  Unreachable today; a future caller is unchecked.
