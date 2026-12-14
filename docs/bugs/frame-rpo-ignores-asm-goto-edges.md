# frame_rpo ignores the targets of `asm goto`: frame_colour shares bytes of two objects that are live together

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of frame_rpo) · **Reported by:** claude-sonnet-5-5

## Summary
frame_rpo builds the CFG from JUMP, JUMPIF and SWITCH_TABLE only. An INLINE_ASM that is an `asm goto` has edges to its labels
that are not in the graph, so the label is not a block leader, a back edge through it is not a back edge, and the lifetimes
frame_colour widens over loops miss it. frame_colour (frame.c ~3230) refuses functions with label addresses, IJUMP and returns-twice calls, but not `func_has_asm_goto`.

## Reproducer
`~/.cache/tinycc-review/batch2/frame_rpo/out/a1.c` (x86_64 and ARM asm spelled by #if): a loop whose only back edge is an
`asm goto` (`jnz`/`bne` to `back`); array `a` is read after the label, block-scope array `b` is written and read before it.
Expected `552` and `59`; -O0 correct; -O1, -O2, -Os print `912` and `75` (judge verdict: hit, hosts and tcc -O0 agree).
With TCC_DISABLE_PASS=frame_colour the difference is gone.

## Root cause
source/ir/frame.c: frame_rpo (lines 1129-1155 leaders, 1198-1213 successors) has no case for INLINE_ASM with
`tcc_ir_asm_goto_target(ir, q, k) >= 0` (as source/ir/cfg.c:88 has). Missing condition: every edge of the function, asm goto edges included, is a successor edge in frame_rpo (or the caller bails out on `ir->func_has_asm_goto`).

## Regression lock
none

## Likely fix
In frame_rpo add the asm goto targets as leaders and successors (also fall-through stays), or in frame.c's relayout next to `!ir->func_has_label_addr` add `&& !ir->func_has_asm_goto`.

**Fix complexity:** S

## Full program

```c
#include <stdio.h>
#if defined(__x86_64__)
#define JMP(l) __asm__ goto("jmp %l0" :::: l)
#define JNZ(c,l) __asm__ goto("test %0,%0\n\tjnz %l1" :: "r"(c) :"cc": l)
#else
#define JMP(l) __asm__ goto("b %l0" :::: l)
#define JNZ(c,l) __asm__ goto("cmp %0, #0\n\tbne %l1" :: "r"(c) :"cc": l)
#endif
__attribute__((noinline)) int f(int n, int k)
{
  int total = 0;
  int i = 0;
  int a[4];
  a[0]=n; a[1]=n+1; a[2]=n+2; a[3]=n+3;
  goto start;
back:
  total += a[i & 3];
  i++;
start:
  {
    int b[4];
    b[0]=k; b[1]=k+1; b[2]=k+2; b[3]=k+3;
    total += b[i & 3];
  }
  if (i < 4) { JNZ(1, back); }
  return total;
}
int main(void){ printf("%d\n", f(10, 100)); printf("%d\n", f(3, 7)); return 0; }
```

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output. Right with `TCC_DISABLE_PASS=frame_colour`, which the report had not shown.
