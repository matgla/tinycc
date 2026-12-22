# cross_jump_alloc merges a tail that begins with a flag consumer: the CMP that feeds it stays outside, and a codegen peephole fuses it with the consumer

**Status:** partially done · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_cross_jump_alloc`, `out/t14.c`, `out/t25.c`) · **Reported by:** claude-sonnet-5-5

## Summary

`tcc_ir_cross_jump_alloc` (and `tcc_ir_cross_jump` before register allocation) trims a candidate tail from the
front so that it never begins with a flag consumer (`SELECT`, `SETIF`, `ADC_USE`) whose producer lies outside
(`cross_jump.c:815-833`).  The trim runs *before* `cjl_verify` and `cjl_calls_whole` (`cross_jump.c:835-842`).
Those two cut the tail from the front again (`k = fail`, `k = cut`) and the flag trim is not run again.  When
the `CMP` of the two tails fails `cjl_verify` (its operands are two different parameters, not tail-local, not
a same-location pair) the tail is cut to start right after the `CMP`: it now starts with the `SELECT`, which
reads flags set before the tail.  The file header says that such a tail is not merged.

The merge is `B: CMP y,#7; JMP start_a`, `A: CMP x,#7; [start_a] SELECT ...`.  By itself that is correct (each
path sets its own flags).  But the code generator's SUBS+IT peephole (`codegen.c:5729-5760`, `CMP x,#K` followed
by `T <-- #0 SELECT #1`) looks at the next non-NOP instruction, does not look at `is_jump_target`, emits
`subs; it ne; movne` at A's CMP and skips the SELECT (`codegen_skip_select`).  The jump target `start_a` then
maps to the code after the fused sequence, and B's jump lands behind the computation of the select.  B reaches
the stores with a register nobody wrote.

## Reproducer

`-O1`, `-O2`, `-Os`, plain C, no undefined behaviour (`out/t14.c`):

```c
#include <stdio.h>
int g[3];
__attribute__((noinline)) int f(int k, int x, int y)
{
  int d;
  switch (k)
  {
  case 1:
    d = x != 7 ? 1 : 0;
    g[0] = d;
    g[1] = 5;
    g[2] = 6;
    break;
  case 2:
    d = y != 7 ? 1 : 0;
    g[0] = d;
    g[1] = 5;
    g[2] = 6;
    break;
  default:
    return -1;
  }
  return g[0] + g[1] + g[2];
}
int main(void)
{
  int ks[4] = {1, 2, 1, 2};
  int xs[4] = {7, 3, 5, 7};
  int ys[4] = {1, 7, 7, 8};
  for (int i = 0; i < 4; i++)
  {
    g[0] = g[1] = g[2] = 0;
    int r = f(ks[i], xs[i], ys[i]);
    printf("%d %d %d %d\n", r, g[0], g[1], g[2]);
  }
  return 0;
}
```

Expected (gcc, clang, tcc -O0):

```
11 0 5 6
11 0 5 6
12 1 5 6
12 1 5 6
```

tcc -O1, -O2, -Os:

```
11 0 5 6
13 2 5 6     <- k=2, y=7: d should be 0; d is r0 = k
12 1 5 6
13 2 5 6     <- k=2, y=8: d should be 1; d is r0 = k
```

Code of `f` after the pass (`TCC_DISABLE_PASS=cross_jump`, so only `cross_jump_alloc` merged):

```
   a:  subs r0, r1, #7        ; A: CMP + SELECT fused
   c:  it ne
   e:  movne r0, #1
  10:  ldr r3, [pc, #40]      ; <- start_a (the SELECT's slot), the jump target
  ...
  1e:  cmp r2, #7             ; B: CMP stays, SELECT is gone
  20:  b.n 10                 ; jumps behind the subs/it/movne
```

`out/t25.c` is the same fault with tails that end in `return` (RETURNVOID; the stores read a register that
was never set: `3` and `7` instead of `0` and `1`).  Both programs miscompile with either pass alone
(`TCC_DISABLE_PASS=cross_jump` leaves the `cross_jump_alloc` merge; `TCC_DISABLE_PASS=cross_jump_alloc`
leaves the `cross_jump` merge).  Disabling both gives the right answer.

## Root cause

`source/ir/cross_jump.c: tcc_ir_cross_jump_alloc`, lines 815-842 (the flag trim at 815-833 runs once, the
shrinking `cjl_verify` / `cjl_calls_whole` loop at 835-842 comes after it).  The same order in
`tcc_ir_cross_jump`, lines 402-421.  The second fault is `source/ir/codegen.c` lines 5729-5760 (and 5537,
`tcc_ir_ifconv_match_predicated_select`, which looks at the next SELECT the same way; read, not reproduced:
it needs a SELECT whose destination register is its else-arm's, which the allocator did not give in 8 tries): a fusion with the next
instruction that does not refuse when that instruction is a jump target.

Missing condition: after the tail was shortened by `cjl_verify` or `cjl_calls_whole`, its first instruction is
checked again for reading flags (`cj_reads_flags`) that no earlier instruction of the tail sets.

## Regression lock

none

## Likely fix

In both cross-jump functions run the flag trim and the verify/call loops in one loop until `k` does not change
(or, after the verify loop, drop leading instructions while `cj_reads_flags(first)` and no producer precedes it
in the tail).  Independently, the SUBS+IT and predicated-SELECT peepholes in `codegen.c` should refuse when the
SELECT has `is_jump_target`.

**Fix complexity:** S

## Fix (partially done)

- Problem: a cross-jump merge could leave a flag consumer (`SELECT`) as a jump
  target with its `CMP` outside the tail, and the codegen SUBS+IT peephole
  fused the kept copy's `CMP`+`SELECT`, moving the jump target behind the
  fused sequence, so the other path jumped past the select computation.
- Change: in `source/ir/codegen.c`, the SUBS+IT peephole and the
  predicated-SELECT fusion now refuse when the `SELECT` is a jump target
  (`is_jump_target` or `branch_target_reset`). The merge itself is left as
  is: an unconditional jump preserves the flags, so an unfused consumer at
  a jump target is correct, as the pre-fix disassembly of `obj_eq` and
  `di_ent_equal` (jumps to a shared `ite`) shows.
- Test: tests/ir_tests/1145_cross_jump_flag_trim_before_verify_shrink.c
  (fails on the unfixed compiler at -O1, -O2, -Os; passes at all four levels
  with the fix, including the return-tail shape).
- Code size: `python3 bench/finish.py` — no function grew at -O1, -O2 or
  -Os. (Re-running the flag trim after the verify/call shrink in
  `cross_jump.c` was tried first: it also fixes the test, but grows six
  functions, e.g. `obj_eq` 484 -> 490 and `di_ent_equal` 142 -> 150, whose
  pre-fix code was correct, so it was dropped in favour of the peephole
  guard.)
- Remaining: the trim ordering itself — `cj_trim_flags` (now inline in
  `tcc_ir_cross_jump` / `tcc_ir_cross_jump_alloc`) still runs before
  `cj_verify` / `cjl_verify` / `cjl_calls_whole`, so a merged tail can
  still begin with a flag consumer whose producer lies outside it. That
  is safe only while every codegen fusion that consumes the next
  instruction respects jump targets; a future fusion must check
  `is_jump_target` / `branch_target_reset` as the two guarded ones do.
