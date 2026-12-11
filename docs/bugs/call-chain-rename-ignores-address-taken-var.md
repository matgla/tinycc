# call_chain_rename drops a write to an address-taken variable, so a callee reading it through a pointer sees the old value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `run_opt_pipeline`, judged "hit") · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`tcc_ir_opt_call_chain_rename` (run from `run_opt_pipeline`, `function_pipeline.c:100`) turns
`V = CALL f; PARAMVAL[0] V; CALL g; ...; V = CALL h` into `T = CALL f; PARAMVAL[0] T; ...`.  `V` is no longer written
by the first call.  When `&V` has escaped, `g` (or any later call) reads `V` through the pointer and sees the old
value.  The scan only looks for reads of `V`'s vreg in the instruction operands.

## Reproducer

`out/ccr_nested.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int src(int x) { return x * 7; }
int *gp;
__attribute__((noinline)) void use(int x) { printf("u %d %d\n", x, *gp); }
__attribute__((noinline)) int f(int a)
{
  int v = 1;
  int *pv = &v;
  gp = pv;
  v = src(a);
  use(v);
  v = src(a + 1);
  use(v);
  v = src(a + 2);
  use(v);
  return v;
}
int main(void) { int r = f(2); printf("%d\n", r); return 0; }
```

| level | output |
|---|---|
| clang / gcc / `tcc -O0` | `u 14 14`, `u 21 21`, `u 28 28`, `28` |
| `tcc -O1`, `-O2`, `-Os` | `u 14 1`, `u 21 1`, `u 28 28`, `28` |

`out/ccr_addr.c` is the same with an uninitialised-at-entry `v` (prints `268436807` instead of `11`).

IR of `f` at -O1: after `compact_nops_pre_jthread` every `CALL src` writes `V0` (`CALL src --> V0; PARAM0 V0`); after
`compact_nops_pre_slfwd` the first results go to temps (`CALL src --> T4; PARAM0 T4`). `call_chain_rename` runs between
the two dumps (function_pipeline.c:100) and has no knob, so the attribution rests on this rename's shape.

## Root cause

Pass: call_chain_rename (no TCC_DISABLE_PASS name). `source/opt/flat/fusion/call_chain_rename.c: tcc_ir_opt_call_chain_rename`, lines 53-57: the
candidate `V` is accepted when it is any VAR or TEMP with a non-lval dest.  Nothing asks whether the VAR's address is
taken.  Missing condition: **V is not observable through memory (its address is never taken; it is not volatile).**

A volatile `V` read after a `longjmp` out of `g` would follow from the same missing test (not run).

## Regression lock

none

## Likely fix

Skip a VAR whose live interval is marked address-taken (or volatile) before scanning.

**Fix complexity:** S
