# An inlined `main` loses its implicit `return 0`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `tcc_ir_opt_useless_function_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

A call of `main` from the same unit is inlined at -O1, -O2 and -Os. The inlined body has no `return 0` where control reaches the closing `}` (C11 5.1.2.2.3), so the caller reads the result of another path.

## Reproducer

`out/mn4.c` (judged "hit"):

```c
#include <stdio.h>
int main(int argc, char **argv);
__attribute__((noinline)) int call(int k) { return main(k, 0); }
__attribute__((constructor)) static void t(void) { printf("%d\n", call(99)); printf("%d\n", call(7)); }
int main(int argc, char **argv)
{
  if (argc == 99)
    return 3;
}
```

clang, gcc, tcc -O0: `3 0`. tcc -O1, -O2, -Os: `3 3` (`call` is `movs r0, #3; bx lr`). With `__attribute__((noinline))` on `main` (`out/mn5.c`) the verdict is "same".

The inlining is done by the front end: `-dump-ir` at -O1 shows `call`'s IR BEFORE OPTIMIZATIONS already holding
main's body (`V0 <-- P0; V1 <-- #0; CMP V0,#99; JMP to 8 if "!="; V2 <-- #3; JMP to 8; T0 <-- V2 [LOAD];
RETURNVALUE T0`), and turning off every `inline:*` pass name with TCC_DISABLE_PASS does not change the output.

IR of `call` after inlining: `V1 <- #0; CMP V0,#99; JMP to 8 if "!="; V2 <- #3; JMP to 8; T0 <- V2 [LOAD]; RETURNVALUE T0` - the not-equal path never writes V2.

## Root cause

Pass: none (front-end inline expansion; no pass name turns it off). By reading: `source/frontend/gen/stmt/block.c` lines 983-991: `check_func_return()` (which emits main's `return 0`, `ret.c` lines 784-789) runs only in the `!local_scope` branch, the closing brace of an out-of-line body. At the outermost `}` of an inline expansion `local_scope` is not 0 (the branch at 974-978), so nothing is emitted. The IR above (no store of 0 on the `!=` path) agrees.

Missing condition: the end of an inlined `main` body must store 0 as its result, as the end of the out-of-line body does.

Note on the program: C11 5.1.2.2.3 states that reaching main's closing `}` returns 0; the sentence sits in the
paragraph on the initial call, but gcc, clang and tcc's own out-of-line `main` return 0 on every call, and tcc -O0
agrees with them. Low practical impact (recursive or explicit calls of `main` only).

## Regression lock

none known.

## Likely fix

Never inline `main`, or call the main case of `check_func_return` at the outermost `}` of an inline expansion of `main`.

**Fix complexity:** S
