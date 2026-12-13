# asm `adr` / `ldr` literal to an already-defined `label+N` drops the N

**Status:** ready to verify · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `relocate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A backward PC-relative reference `5b + 4` addresses `5:`. The forward form is right (`out/fwd.c`).

## Reproducer
Program `out/back.c`. Judge: o0. The hosts run a C model of the asm (`#else` branch); the expected values follow from
the asm: `5b + 4` is the word 22, `5b + 8` the word 33, so `22 + 33*100 = 3322`.

| build | output |
|---|---|
| hosts (C model) | `3322` |
| tcc -O0, -O1, -O2, -Os | `1111` (both loads read the word at `5:`) |

```c
#include <stdio.h>
__attribute__((noinline)) unsigned f(int a)
{
  unsigned r, u;
#ifdef __arm__
  __asm__ volatile("b 6f\n\t"
                   ".balign 4\n"
                   "5:\n\t"
                   ".word 11, 22, 33, 44\n"
                   "6:\n\t"
                   "ldr.w %0, 5b + 4\n\t"
                   "adr.w %1, 5b + 8\n\t"
                   "ldr %1, [%1]\n"
                   : "=&r"(r), "=&r"(u));
#else
  r = 22; u = 33;
#endif
  return r + u * 100 + a;
}
int main(void)
{
  printf("%u\n", f(0));
  return 0;
}
```

## Root cause
Pass: none (assembler; no relocation is made, so `relocate` is not involved). In `source/backend/arch/arm/thumb/arm-thumb-asm.c`, the `asm_sym_here`
branches compute `jump_addr = esym->st_value - aligned_ind - 4` without `e.v`: `thumb_adr_opcode` (line 2042),
`thumb_single_memory_transfer_literal_opcode` (line 2381), `thumb_cache_preload_opcode` (line 2462, by
reading only).
Missing condition: the offset to a symbol defined here must include the expression's addend.

## Regression lock
none

## Likely fix
Add `e.v` in the three places, as the b/bl path does (`e.v + esym->st_value`).

**Fix complexity:** S

## Fix (ready to verify)

- Problem: the three `asm_sym_here` branches in `source/backend/arch/arm/thumb/arm-thumb-asm.c`
  (`thumb_adr_opcode`, `thumb_single_memory_transfer_literal_opcode`, `thumb_cache_preload_opcode`)
  computed `jump_addr = esym->st_value - aligned_ind - 4` without the expression's addend `e.v`,
  so a backward PC-relative reference `5b + N` to an already-defined label addressed `5:` instead of
  `5: + N` (both loads read the word at the label).
- Change: add `e.v` in all three places — `jump_addr = e.v + esym->st_value - aligned_ind - 4;` —
  the same addend the b/bl path uses (`e.v + esym->st_value`). Forward references keep their
  greloca / `R_ARM_THM_PC12` path, which already carried the addend; no-addend references are
  unchanged (`e.v == 0`).
- Test: tests/ir_tests/1003_asm_backward_sym_addend_ldr_adr.c (fails on the unfixed compiler at
  -O0, -O1, -O2, -Os: `1111 900` vs expected `3322 900`). Its second function keeps the shapes that
  were already correct — backward without addend, forward with and without addend — and passes on
  the base, so a too-broad fix shows too.
- Code size: finish.py totals -O1 7289802 -> 7289802 (+0, +0.000%), -O2 6214502 -> 6214502
  (+0, +0.000%), -Os 6053738 -> 6053738 (+0, +0.000%); no function grew. The 9 "new" functions
  finish.py lists are the new test file's own (three functions at three -O levels), absent from the
  base CSV, hence outside the totals.
- Not covered: forward `adr` to a not-yet-defined label computes a wrong PC immediate — a separate
  known bug, docs/bugs/thumb-adr-forward-label-wrong-pc-immediate.md. The `pld`/`pli` literal form
  shares the fixed branch (the report lists it as by-reading-only) but the new test does not execute
  it; the full suite passes with it.
