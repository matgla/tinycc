# strlen of a frame buffer folds to a constant although a pointer returned by strchr(buf, ..) writes the buffer later in the loop

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (Sonnet review of `sb_call_preserves_range`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`sb_range_undisturbed` accepts a call that passes the buffer address only to arguments the table marks read-only (`strchr`, `strrchr`, `memchr`, `strstr`, `strpbrk`, `index`, ...). Those routines return a pointer INTO that argument. A later store through the returned vreg is not a STACKOFF operand, so nothing in `sb_range_undisturbed` sees it. The strlen at a use inside a loop is folded from the map built before the loop.

## Reproducer
```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) int t(int ch, int n) {
  char b[16];
  int total = 0;
  b[0]='a'; b[1]='b'; b[2]='c'; b[3]=0;
  for (int i = 0; i < n; i++) {
    total += (int)strlen(b);
    char *p = strchr(b, ch);
    if (p) *p = 0;
  }
  return total;
}
int main(void) { printf("%d\n", t('a', 2)); printf("%d\n", t('b', 3)); return 0; }
```
Program: out/p4.c (judge: hit).

| | output |
|---|---|
| clang (ASan+UBSan), clang -O2, gcc -O2 | `3` `5` |
| tcc -O0 | `3` `5` |
| tcc -O1, -O2, -Os | `6` `9` (strlen folded to 3 on every trip) |
| tcc -O1, TCC_DISABLE_PASS=ssa:const_string_fold | `6` `9` |
| tcc -O1, TCC_DISABLE_PASS=ssa_string_fold | `6` `9` |
| tcc -O1, TCC_DISABLE_PASS=ssa:const_string_fold,ssa_string_fold | `3` `5` |

Both strlen folders (the SSA one, ssa:const_string_fold, and the flat one, ssa_string_fold, each through
str_strlen.c:32 -> `ir_opt_eval_stack_strlen`) fold it; switching off both fixes the output.

## Root cause
Pass: ssa:const_string_fold and ssa_string_fold (the shared helper `ir_opt_eval_stack_strlen`).
source/opt/util/const_string_eval.c: `sb_call_preserves_range` (lines 527-565) and `sb_range_undisturbed` (576-665, call case 589-597). The call is judged only by its arguments; its return value, which aliases a read-only argument, is not tracked. The comment at 572-574 ("Once no pointer outside this scan can name the range ...") is false once such a result exists. Same for the table entries (lines 214-232) with a read-only argument and a pointer result. (Shown by the disabling runs: the fold is wrong; that the strchr result is the missed escape is read from the code, not from an IR dump: `sb_call_preserves_range` only looks at the call's arguments, lines 535-557, and `sb_range_undisturbed` only at bare frame addresses and direct STACKOFF lvalues, lines 645-662.)

## Regression lock
none

## Likely fix
In `sb_range_undisturbed`, for a call whose argument is the range address and whose callee returns a pointer derived from it (strchr, strrchr, memchr, strstr, strpbrk, index, rindex, and unknown callees), return 0 when the call is not in the prologue and has a non-void result used by anything. Simplest: add a `returns_arg_pointer` flag to StrArgModel and refuse for those.

Missing condition: a call that returns a pointer into the buffer it reads (strchr and relatives) must count as an escape of the range address, not as a read-only use.

**Fix complexity:** S
