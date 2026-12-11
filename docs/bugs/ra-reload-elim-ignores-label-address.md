# ra:reload_elim drops a reload at a label that only `goto *p` reaches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `ra_redundant_reload_elim`) · **Reported by:** claude-sonnet-5-5

## Summary
The pass keeps "slot S holds registers R" along the straight line of the IR and forgets it only at an instruction with `is_jump_target`. A label
whose address is taken is not marked, so the facts of the fall-in path are used for a path that comes by `goto *p`. The reload is deleted and
the store before it is deleted too (ra_dead_frame_store_elim).

## Reproducer
Program: `~/.cache/tinycc-review/batch3/ra_redundant_reload_elim/out/d1.c`
```c
#include <stdio.h>
typedef union { double d; unsigned long long u; } U;
__attribute__((noinline)) unsigned long long f(double a, double b, int k, int j){
  static void *tab[2] = {&&L, &&Z};
  U x;
  if (k) { x.d = b; goto *tab[j & 1]; }
  x.d = a;
 L: return x.u;
 Z: return 99;
}
int main(void){ printf("%llx %llx\n", f(1.5, 2.5, 0, 0), f(1.5, 2.5, 1, 0)); return 0; }
```
Host (clang ASan+UBSan, clang -O2, gcc -O2) and tcc -O0: `3ff8000000000000 4004000000000000`.
tcc -O1, -O2, -Os: `3ff8000000000000 3ff8000000000000` (the second call returns `a` instead of `b`).
Same with `TCC_DISABLE_PASS=sl_forward` (so it is not [sl-forward-computed-goto-label](sl-forward-computed-goto-label.md)). With
`TCC_DISABLE_PASS=sl_forward,ra:reload_elim` the `strd r0, r1, [sp]` and the reload stay in the object.

## Root cause
`source/ir/regalloc_post.c`, `ra_redundant_reload_elim`, line 259: `if (q->is_jump_target) ntracked = 0;`. The instruction at `L` has no
`is_jump_target` (label addresses are not marked, see the comment at `source/opt/flat/scalar/stack_addr_fold.c:372`), so the entry recorded at
the `x.d = a` store (line 350) is still valid at the load of `x.u`, and line 301 turns the load into a NOP.

Missing condition: **an instruction that is the target of a label whose address is taken (IJUMP) resets the table like a jump target**.

## Regression lock
None.

## Likely fix
At the start of the pass return 0 when `ir->func_has_label_addr || ir->func_has_asm_goto` (as other passes do), or mark address-taken labels
as targets before register allocation.

**Fix complexity:** S
