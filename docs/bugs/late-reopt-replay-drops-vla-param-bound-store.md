# Late re-optimization replays a function without its VLA parameter bound: the row size slot is never written

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `prune_unused_statics`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A function with a parameter `int a[n][bound]`, where `bound` is a non-const `static` that is never written, is marked
`func_late_reopt` (global_init_prop.c:93) and compiled a second time at the end of the TU from its saved body tokens
(`gen_late_reopt_functions`). The first compile evaluates the bound at entry from `vla_array_str` and then frees it
(function.c:2109-2110). The replay therefore emits no entry code for the bound, but the body still reads the VLA size
slot: `sizeof(a[0])` and `a[1]` read an unwritten stack word.

## Reproducer
`out/vladata.c`:
```c
#include <stdio.h>
static int bound = 3;
__attribute__((noinline)) static int f(int n, int a[n][bound]) { int s = sizeof(a[0]) / sizeof(int); return a[1][0] + s; }
int main(void)
{
  int a[2][3] = {{1, 2, 3}, {4, 5, 6}};
  printf("%d\n", f(2, a));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan), tcc -O0 | `7` |
| tcc -O1, -O2, -Os | exit 1, no output |
| tcc -O1 -fno-drop-unused-statics | exit 1, no output |

-O1 code of `f` (the slot `[sp, #4]` is read, never stored):
```
sub  sp, #8
mov  r0, r1
ldr  r2, [sp, #4]
lsrs r1, r2, #2
ldr  r3, [sp, #4]
adds r2, r0, r3
ldr  r3, [r2, #0]
adds r0, r3, r1
```
`-dump-ir-passes=all` shows `f` compiled twice: the first IR starts `T0 <-- GlobalSym(bound)***DEREF*** SHL #2;
StackLoc[-4] <-- T0 [STORE]`, the late replay starts at `V0 <-- StackLoc[-4] SHR #2` with no store. The -O0 code
has the load of `bound` and the store. Also: non-static `f` (`out/vlaext.c`) and the bound `bound + 0`
(`out/vlaexpr.c`). The same program with `bound` written in `main` (`out/vlatent.c`, no late reopt) is right.

## Root cause
Pass: none of the -O passes (the end-of-TU replay, `gen_late_reopt_functions`, source/frontend/gen/inline/emit.c:258).
source/backend/generators/function.c:2083-2111 (`func_vla_arg_code`): the parameter's `vla_array_str` is consumed and
freed after the first compile; the replay of `fn->func_str` (body only) finds it NULL and skips the size store, while
`arg->type.ref->c` still names the slot.
Missing condition: a body that may be compiled again (late reopt) must keep its parameter VLA bound tokens, or be
excluded from replay.

## Regression lock
none

## Likely fix
Do not free `vla_array_str` (and the `vla_param_exprs` entries) of a function that is kept for late reopt; free them
after the replay. Or skip `func_late_reopt` for functions with VLA parameters (`func_has_vla_param_exprs`).

**Fix complexity:** S
