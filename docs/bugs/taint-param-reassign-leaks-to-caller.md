# -Wtainted-format: a callee that reassigns its own pointer parameter taints the caller's buffer (false warning)

**Status:** open · **Severity:** false diagnostic (-Wtainted-format false positive) · **Found:** 2026-12-09 (Sonnet review of `at_exit`, source/ir/taint.c) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A pointer variable and what it points to share one mask (by design, taint.c header). `at_exit` exports the
final mask of each parameter variable (`cur[nvar+j]`) as "what parameter j points to" (`ns.pw[j]`). A function
that only overwrites its local copy of the parameter (`p = src();`) therefore gets a summary that says it filled
the caller's buffer, and `apply_sum` -> `op_fill` taints the caller's argument.

## Reproducer
```c
// diag: -Wtainted-format
#include <stdio.h>
#include <stdlib.h>
__attribute__((tainted_result,noinline)) static char *src(void){ static char b[4]="x"; return b; }
__attribute__((noinline)) void f(char *p) { p = src(); if (p) puts(p); }
int main(void) {
  char buf[8] = "hi";
  f(buf);
  printf(buf);   /* buf is untouched: no warning is right */
  return 0;
}
```

| | diagnostics |
|---|---|
| expected (hosts: no such check; buf is never written) | none |
| tcc -O0, -O1, -O2, -Os (`-ccompat -Wtainted-format`) | `9: warning: the format of 'printf' comes from untrusted input: write printf("%s", ...)` |

Judge verdict: o0 (out/a1.c). Control: the same callee with `char *q = src();` instead of reassigning `p` gives
no warning, so the reassignment of the parameter variable is what leaks.

## Root cause
Pass: none (static check, source/ir/taint.c, runs on the raw IR at every level).
source/ir/taint.c:1638 (`at_exit`): `c->ns.pw[j] |= c->cur[f->nvar + j] & ~TM_PARAM(j);` takes the parameter
variable's value at the return, which also holds a later assignment to the variable itself; `apply_sum`
(taint.c:1544-1545) then fills the caller's argument with it through `op_fill`.
Missing condition: only what was written through the parameter (its pointee), not a reassignment of the
parameter variable, may enter `pw[j]`.

## Regression lock
none

## Likely fix
Stop exporting `cur[nvar+j]` into `pw[j]` once the parameter slot has been redefined (`slot_def` on a parameter
slot marks it; the LK_* locations of the parameter, exported by the loop below line 1638, still carry the real
writes), or keep a parameter's pointee mask apart from the variable's own mask.

**Fix complexity:** M
