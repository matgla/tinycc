# const_agg_fold takes a volatile frame slot as constant across the second return of setjmp

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `tcc_ir_opt_const_aggregate_fold`) · **Reported by:** claude-sonnet-5-5

## Summary

`const_agg_fold` keeps a per-slot constant lattice over the CFG. A call to `setjmp` returns a second time from `longjmp`, and
the CFG has no such edge. The branch taken on the second return starts from the state at the `setjmp` call, not from the
state at the `longjmp`. For a `volatile` local (its value after `longjmp` is defined, C11 7.13.2.1) the `u.a++` in that
branch is folded to the constant computed from the old store.

## Reproducer

```c
#include <stdio.h>
#include <setjmp.h>
struct U { double a, b; };
static jmp_buf jb;
__attribute__((noinline)) void jump(int c) { if (c) longjmp(jb, c); }
__attribute__((noinline)) double h(int c) {
  volatile struct U u;
  u.a = 1.5; u.b = 2.5;
  if (setjmp(jb) != 0) {
    u.a++;
    return u.a;
  }
  u.a++;
  jump(c);
  return 0.0;
}
int main(void) { printf("%g\n", h(1)); return 0; }
```

Program: `~/.cache/tinycc-review/batch3/tcc_ir_opt_const_aggregate_fold/out/s2.c` (a larger one: `s1.c`).
`3.5` at -O0, in clang (ASan, UBSan) and gcc -O2; `2.5` at -O1, -O2 and -Os. The IR after `const_agg_fold` shows the
`__aeabi_dadd` of the second-return branch replaced by `T6 <-- #imm [ASSIGN]` (1.5 + 1.0), the first `u.a++` is not seen.
Right with `TCC_DISABLE_PASS=const_agg_fold` (the call stays).

## Root cause

source/opt/flat/scalar/const_aggregate.c: `tcc_ir_opt_const_aggregate_fold`, lines 159-163. The early bail-out list has
`TCCIR_OP_SETJMP` (only `__builtin_setjmp`), but a call to the library `setjmp` is an ordinary FUNCCALL. Missing condition:
the function must not contain a call that returns twice (a callee `setjmp`, `_setjmp`, `sigsetjmp`, `__sigsetjmp`, `vfork`, ...),
or a slot whose accesses are volatile must never be taken as known.

## Likely fix

Bail out at line 159 when any call has a returns-twice callee (same name test the other passes use for `setjmp`), or do not
set `cur[c].known` for a volatile store. Other nearby passes (`ssa:licm`, `param_nocapture`) have the same family of reports.

**Fix complexity:** S
