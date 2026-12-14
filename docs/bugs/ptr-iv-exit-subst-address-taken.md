# ssa:ptr_iv_exit_subst ignores writes through the address of the pointer IV

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `piv_try_candidate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The pass takes the direct defs of the stepped pointer for all its writes. With the pointer's address taken, a call
changes it in the loop, or after the loop, and the pass still substitutes `init + step * trip_count` for the reads
after the loop.

## Reproducer
Pointer written in the loop (out/e2.c):
```c
#include <stdio.h>
__attribute__((noinline)) void bump(int **pp) { (*pp)++; }
__attribute__((noinline)) int f(void) {
  int a[32]; int *p = a; int i = 0;
  do {
    bump(&p);
    p++;
    i++;
  } while (i < 10);
  return (int)(p - a);
}
int main(void) { printf("%d\n", f()); return 0; }
```

Pointer written after the loop (out/g1.c):
```c
#include <stdio.h>
__attribute__((noinline)) void bump(int **pp) { (*pp)++; }
__attribute__((noinline)) int f(void) {
  int a[32]; int *p = a; int i;
  int **volatile h; h = &p;
  for (i = 0; i < 10; i++) p++;
  bump(h);
  return (int)(p - a);
}
int main(void) { printf("%d\n", f()); return 0; }
```

| program | gcc/clang | tcc -O0 | -O1 | -O2 | -Os | -O1/-O2 with TCC_DISABLE_PASS=ssa:ptr_iv_exit_subst |
|---|---|---|---|---|---|---|
| e2.c | 20 | 20 | 10 | 10 | 10 | 20 |
| g1.c | 11 | 11 | 10 | 10 | 10 | 11 |

## Root cause
Pass: ssa:ptr_iv_exit_subst. `source/opt/ssa/loop/ptr_iv_exit_subst.c`, `ptr_iv_exit_subst_loop`:
`ptr_iv_unique_loop_def` (called at line 322) looks at explicit dests inside the loop only, and the post-loop walk
(lines 392-446) stops a pointer only at an explicit def of its vreg. Neither asks whether the vreg's address is taken,
so a call that writes it through `&p` is not seen.

Missing condition: the pointer IV's address is not taken.

## Regression lock
none

## Likely fix
Skip a pointer vreg whose live interval is `addrtaken` (`tcc_ir_vreg_flag_addrtaken_get`), as
`source/opt/ssa/loop/loop_unroll.c` does for its counter. The counter half of the same shape is
loop-unroll-ignores-address-of-counter.md (see ptr-iv-exit-subst-counter-address-taken.md in this pack).

**Fix complexity:** S
