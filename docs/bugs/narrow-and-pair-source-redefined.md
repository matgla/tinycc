# narrow_and merges a masked producer into the outer AND reading a parameter/variable source that was reassigned in between

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (Sonnet review of `opt_dsl_pair_find`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`narrow_and` rewrites `AND(T = AND(x,#m1)|SHR(x,#n), #m2)` into one `AND`/`UBFX` of `x` placed at the outer
instruction, and drops the single-use producer. Only the producer's result is a single-use TEMP; `x`, when it is a
PARAM/VAR vreg, may be assigned between the two instructions, and the rewritten instruction reads the new value.
-O0 is right; -O1, -O2, -Os wrong.

## Reproducer
`out/a2.c` (AND-AND path) and `out/a3.c` (SHR-AND path), both judged "hit" (`out/a1.c` holds both plus a control `g`):
```c
unsigned f(unsigned x, unsigned y){ unsigned t = x & 0xFFF0u; x = y*3u+1u; unsigned u = t & 0xFFu; return u + x; }
unsigned h(unsigned x, unsigned y){ unsigned t = x >> 4; x = y + 77u; unsigned u = t & 0xFFu; return u ^ x; }
// main: f(0xABCD,5) ; h(0xABCDE,5)
```
| | f | h |
|---|---|---|
| hosts, tcc -O0 | 208 | 159 |
| tcc -O1/-O2/-Os | 32 | 87 |
| tcc -O1, TCC_DISABLE_PASS=gen:narrow_and (or ssa:narrow) | 208 | 159 |

## Root cause
Pass `ssa:narrow`, generator `gen:narrow_and` (shown by the disabling runs), `source/opt/ssa/scalar/narrow.c` lines 58-144
(`RETIRE_PAIR(psrc1, 1)` + `REWRITE(..., set_src1_ref(psrc1), ...)` at lines 109-112 (AND/UBFX producer) and 140-141 (SHR producer)). `opt_dsl_pair_find` (opt_dsl_ssa.h:33-53) only vouches for the producer's
result vreg, nothing about the producer's operands; narrow_and tests `psrc1` for 64-bit width only (narrow_shr, line 49, at least excludes lval/local operands; it does not
exclude a reassigned PARAM/VAR vreg either).
(Inference, as in narrow-bfx-shift-source-redefined-between.md: the PARAM vreg `x` is not renamed in the SSA form this
generator sees, so `x = y*3+1` writes the same vreg the rewritten AND reads.)
Missing condition: `psrc1`, when not a single-def TEMP or immediate, is not redefined between producer and consumer.

## Regression lock
none

## Likely fix
Require `is_imm32(psrc1) || fold_single_def_temp(ctx, psrc1)` (as fold.c:764 does; `fold_single_def_temp` is static in fold.c:622, so it moves to a shared header) before the use_count==1 rewrites in narrow_and, or have PAIR optionally check stability of the producer's sources.

Related, same shape in another generator: docs/bugs/narrow-bfx-shift-source-redefined-between.md (`narrow_bfx_shift`);
one guard shared by the PAIR rewrites of narrow.c would fix both.

**Fix complexity:** S
