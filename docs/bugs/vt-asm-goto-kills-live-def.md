# value_tracking deletes a definition that an asm goto edge still reads

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `vt_handle_arithmetic`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A definition before an `asm goto` is NOPed as dead when the fall-through redefines the variable, although the jump
edge reads the first value.

## Reproducer
`out/ag.c`: -O0 and hosts print `9`, `4`; -O1, -O2, -Os print `9`, `2`.

```c
#include <stdio.h>
__attribute__((noinline)) int h(int k){ int v; int *q = &v; int n = 0; *q = 3;
#ifdef __arm__
  __asm__ goto("cmp %0, #0; bne %l[L]" : : "r"(k) : "cc" : L);
#else
  __asm__ goto("testl %0, %0; jne %l[L]" : : "r"(k) : "cc" : L);
#endif
  *q = 8; L: n = v + 1; return n; }
int main(void){ printf("%d\n", h(0)); printf("%d\n", h(1)); return 0; }
```

| | ag.c |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2, tcc -O0 | `9 4` |
| tcc -O1, -O2, -Os | `9 2` |
| tcc -O1, `TCC_DISABLE_PASS=value_tracking` | `9 4` |

`out/j2.c` (function h) is the same program inside a larger one.

## Root cause
Pass: `value_tracking` (the disabling run). The asm goto target is a merge point (`vt_analyze` counts its predecessors,
value_tracking.c:155-166), but the kill happens before the label, on the fall-through, where nothing marks the branch out.
`source/opt/flat/scalar/value_tracking.c`, pass `value_tracking`. The main loop bumps `vt_def_gen` for JUMPIF only
(line 1403). An INLINE_ASM with goto targets keeps the earlier def killable, so
`vt_set_const_def_killing_prev` (line 1143, reached from the direct STORE path, line 1330) NOPs `V0 <- #3`.
`vt_commit_binop_fold` has the same kill (not shown by a program).

Missing condition: a def is dead only if no branch, including an asm goto, leaves between it and the redefinition.

## Regression lock
none

## Likely fix
Bump `vt_def_gen` for INLINE_ASM that has goto targets, as for JUMPIF.

**Fix complexity:** S
