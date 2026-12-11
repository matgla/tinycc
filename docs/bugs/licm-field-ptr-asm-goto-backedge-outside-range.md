# ssa:licm_field_ptr misses the store of a loop block that lies past the loop's last jump: an `asm goto` there closes the loop again

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (function review of `fph_exec_check`) · **Reported by:** claude-sonnet-5-5

## Summary

`fph_exec_check` computes the natural loop from the CFG, and the CFG has the edges of an `asm goto`. A block that the loop leaves by a
forward `JMP` and that comes back by an `asm goto` naming the loop header is therefore part of the natural loop, but it lies after
`loop->end_idx` (the last backward `JMP`). `tcc_ir_hoist_invariant_field_ptr_loads` looks for writes only inside `[start_idx, end_idx]`,
so the store in that block does not kill the candidate. The load is hoisted in front of the header, the `asm goto` lands on the header
past it, and the loop reads the old value. Wrong code at -O1, -O2 and -Os.

(`loop_detect.c` widens `num_body_instrs` for forward jumps, but `end_idx` stays, and the write scan tests `idx > loop->end_idx`, so the
widening has no effect here; the program hits without any padding.)

## Reproducer

Program: `out/asmgoto_backedge.c` in the review directory (judge: hit). Judged with `-fno-pic -mno-sb-relative-got`.

```c
#include <stdio.h>
#ifdef __arm__
#define JMP "b.w %l0"
#else
#define JMP "jmp %l0"
#endif
struct S { int a; int b; };
__attribute__((noinline)) int f(struct S *p, int n, int k)
{
  int s = 0, i = 0;
top:
  do {
    s += p->a;
    i++;
    if (i == k) goto other;
  } while (i < n);
  return s;
other:
  p->a = 100;
  asm goto(JMP : : : : top);
  return -1;
}
int main(void)
{
  struct S x = {1, 2};
  int r = f(&x, 6, 2);
  printf("%d %d\n", r, x.a);
  return 0;
}
```

| level | output |
|---|---|
| tcc -O0, gcc -O2, clang -O2 (ASan, UBSan clean) | `402 100` |
| tcc -O1, -O2, -Os | **`6 100`** |

The same with `while (i < n)` instead of `do` (`out/a2.c`, 40 padding statements, `out/a4.c`) hits too. Right with
`TCC_DISABLE_PASS=licm_field_ptr`. The `asm goto` has to stay outside the loop: inside the body it is an `IR_HZ_ASM` write and kills every
candidate. A plain `goto` cannot do this: a backward `JMP` to the header is itself a latch and moves `end_idx`, one to the middle is
refused by the entry scan.

## Root cause

After `ssa:licm_global_load`, the loop is 2..10; the store is at 15, past it:

```
0002: T0 <-- P0 [ASSIGN]               header
0003: V0 <-- V0 ADD T0***DEREF***      the candidate read
...
0007: JMP to 14  if "=="               goto other
0010: JMP to 2  if "<S"                last backward jump: end_idx
0013: JMP to 18
0014: T3 <-- P0 [ASSIGN]               other: in the natural loop (asm goto below returns to the header)
0015: T3***DEREF*** <-- #100 [STORE]   never seen by fph_note_write
0016: VReg? <-- #0                     asm goto top
```

After `ssa:licm_field_ptr` the load `T4 <-- P0 LOAD_INDEXED #0` is at 2 and the header at 3; the `asm goto` resumes at 3 with the old `T4`.

`source/opt/flat/loop/licm.c`:

- `tcc_ir_hoist_invariant_field_ptr_loads` (1993-1999) calls `fph_note_write` only for `start_idx <= idx <= end_idx`.
- `fph_exec_check` (1713-1742) builds `in_loop` from every block that reaches a latch, and never asks that those blocks are inside that
  range. A latch is any block with an edge to `hb` that `hb` dominates: the block of `other` qualifies.
- The scan for entries from outside (1851-1866) knows JUMP, JUMPIF, SWITCH_TABLE and IJUMP, not INLINE_ASM with
  `tcc_ir_asm_goto_target`, so the asm edge into the header is not refused (same gap as
  `licm-global-load-ignores-asm-goto-entry.md` in docs/bugs, which says the field pointer
  sibling is safe because `fph_exec_check` asks the CFG; here the CFG accepts the loop).

Missing condition: **every block of the natural loop lies inside `[loop->start_idx, loop->end_idx]`, the range in which writes are
looked for** (equivalently: no `asm goto` outside the range names a label in `[header_idx, end_idx]`).

## Regression lock

None.

## Likely fix

In `fph_exec_check`, after `in_loop` is built: if some in-loop block has `start_idx < loop->start_idx` or `end_idx > loop->end_idx + 1`,
`fph_kill_all(...)` and return. Or put `tcc_ir_asm_goto_target` into the entry scan at 1856-1866 (this also fixes
[licm-field-ptr-asm-goto-in-preheader.md](licm-field-ptr-asm-goto-in-preheader.md)).

**Fix complexity:** S
