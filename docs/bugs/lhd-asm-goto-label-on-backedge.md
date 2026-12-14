# loop_header_dup moves the `asm goto` label of a loop's last statement past the copied header test

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `lhd_try_backedge`) · **Reported by:** claude-sonnet-5-5

## Summary

`ssa:loop_header_dup` copies the header (prefix, CMP) in front of the back-edge JUMP and turns the JUMP into the inverted JUMPIF. An
`asm goto` label that stands on the back-edge JUMP (`end:;` at the end of the loop body) is found by the orig_index of the JUMP; the
rewrite gives that slot a fresh orig_index (`write_instr_at_nop`), so the label falls back to the index it was carried to (`jmp_pos`).
It now enters at the JUMPIF, behind the copied CMP: the branch reads stale flags. Same family as
[switch_head](switch-head-moves-asm-goto-label.md) and [licm](licm-hoist-moves-label.md). The branches the function does retarget
(`onto`) are only JUMP/JUMPIF; `ssa_opt_loop_header_dup` bails for computed goto and IJUMP but not for `func_has_asm_goto`.

## Reproducer

Program: `/home/mateusz/.cache/tinycc-review/batch2/lhd_try_backedge/out/a2.c` (also `a1.c`, prefix form `while (n-- > 0)`). `__asm__ goto("jmp %l0")` on the host, `b %l0` on ARM.

```c
__attribute__((noinline)) int f(const int *a, int n, int k)
{
  int s = 0, i = 0;
  while (i < n)
  {
    if (a[i] == k) { i++; JMP(end); }
    s += a[i];
    i++;
  end:;
  }
  return s;
}
// f(a, 8, 4) with a = {1..8}
```

Hosts and tcc -O0: `32` (and `36` for k = 100). tcc -O1, -O2, -Os: `6` (and `36`). With the pass off the results agree
(judge: no hit). a1.c: want `51 55 5`, got `6 55 0`.

## Root cause

`source/opt/ssa/loop/loop_bottom_test.c: lhd_try_backedge`, lines 1022-1074: the label's anchor is the old JUMP (`orig_index`); line 1071-1072
reuses the slot with `write_instr_at_nop` (fresh orig_index), so `label_resolve` (`source/ir/frame.c`) returns the stale index `jmp_pos` (JUMPIF),
not `be` (the copied CMP). `be` gets `is_jump_target` only `if (nonto)`.

**Missing condition:** a label (asm goto operand) that names the back-edge JUMP must follow the JUMP to `be`, or the loop must be refused (`ir->func_has_asm_goto`).

## Likely fix

Refuse when `ir->func_has_asm_goto` in `ssa_opt_loop_header_dup` (as for label addresses), or re-anchor labels whose anchor is `jmp_q->orig_index`
on the first copied instruction (`tcc_ir_keep_label_ahead`-style) and set `is_jump_target` on `be`.

**Fix complexity:** S

## Full program

```c
#include <stdio.h>
#if defined(__arm__)
#define JMP(l) __asm__ goto("b %l0" : : : : l)
#else
#define JMP(l) __asm__ goto("jmp %l0" : : : : l)
#endif
__attribute__((noinline)) int f(const int *a, int n, int k)
{
  int s = 0, i = 0;
  while (i < n)
  {
    if (a[i] == k)
    {
      i++;
      JMP(end);
    }
    s += a[i];
    i++;
  end:;
  }
  return s;
}
int main(void)
{
  int a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  printf("%d\n", f(a, 8, 4));
  printf("%d\n", f(a, 8, 100));
  return 0;
}
```

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output. Right with `TCC_DISABLE_PASS=ssa:loop_header_dup`, which the report had not shown.
