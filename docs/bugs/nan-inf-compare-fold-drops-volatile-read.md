# `volatile_float == NaN` / `> INFINITY` folds away the volatile read

**Status:** open · **Severity:** correctness (miscompile: a required volatile access is missing) · **Found:** 2026-12-16 (function review of gen_opif) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary
When one side of a comparison is a constant NaN (any relation) or an infinity (strict relation beyond it),
`gen_opif` pops both operands and pushes the answer. The other operand may still be an unloaded volatile
lvalue, so its read is never emitted.

## Reproducer
`out/volcmp.c` (ARM only, expected output stated). SysTick's COUNTFLAG (CSR bit 16) is cleared by reading CSR:
```c
#define CSR (*(volatile unsigned *)0xE000E010u)
#define CSRF (*(volatile float *)0xE000E010u)
__attribute__((noinline)) int kept(void) { return CSRF == 1.0f; }
__attribute__((noinline)) int vnan(void) { return CSRF == __builtin_nanf(""); }
__attribute__((noinline)) int vinf(void) { return CSRF > __builtin_inff(); }
/* for each: set COUNTFLAG, call, then print the result and (CSR >> 16) & 1 */
```
| | output |
|---|---|
| expected | `kept 0 flag 0`, `nan 0 flag 0`, `inf 0 flag 0` |
| tcc -O0, -O1, -O2, -Os | `kept 0 flag 0`, `nan 0 flag 1`, `inf 0 flag 1` |

Judge: o0 (`out/lv_vol.c`: no level differs from the wrong output). The IR of
`int f(void) { return v == __builtin_nan(""); }` with `volatile double v` is just `RETURNVALUE #0`
(`out/vol.c`, `out/vol.ir`).

## Root cause
`source/frontend/gen/op/float.c:gen_opif`, lines 158-164 and 180-185: `vtop -= 2` without looking at the
non-constant operand.

Missing condition: the non-constant operand is dropped only if evaluating it has no side effect (a volatile
lvalue must still be loaded).

## Regression lock
none

## Likely fix
Before popping, if the non-constant operand is a volatile lvalue, load it (`gv`, then discard), or skip the fold.

**Fix complexity:** S
