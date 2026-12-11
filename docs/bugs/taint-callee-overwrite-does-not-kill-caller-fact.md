# -Wtainted-format: a callee that overwrites a member or global with a safe value does not clear the caller's taint (false warning)

**Status:** open · **Severity:** false diagnostic (-Wtainted-format false positive) · **Found:** 2026-12-09 (Sonnet review of `apply_sum`, source/ir/taint.c) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Inside one function a store at a known offset replaces that path's fact (`gp = src(); gp = "safe"; printf(gp);`
gives no warning). Across a call it does not: a function summary only carries what a callee makes *more*
tainted. A callee that stores a clean value into a global or into a member of its pointer argument leaves no
summary entry, so the caller keeps the fact an earlier call left there and warns.

## Reproducer
```c
// diag: -Wtainted-format
#include <stdio.h>
#include <stdlib.h>
__attribute__((tainted_result,noinline)) static char *src(void){ static char b[4]="x"; return b; }
static char *gp;
__attribute__((noinline)) void set(void) { gp = src(); }
__attribute__((noinline)) void clr(void) { gp = "safe"; }
int main(void) {
  set();
  clr();
  printf(gp);   /* gp is "safe" here: no warning is right */
  return 0;
}
```

| | diagnostics |
|---|---|
| expected (hosts: no such check; gp holds a literal) | none |
| tcc -O0, -O1, -O2, -Os (`-ccompat -Wtainted-format`) | `11: warning: the format of 'printf' comes from untrusted input: write printf("%s", ...)` |

Judge verdict: o0 (out/a3.c). The same through a member of a pointer argument, out/a2.c (`g(&s,1)` sets
`s->q = src()`, `h(&s)` sets `s->q = "safe"`, then `printf(s.q)`): warning at line 16, every level. Control: the
two stores of a3 written inline in `main` give no warning.

## Root cause
Pass: none (static check, source/ir/taint.c, every level).
- source/ir/taint.c `at_exit` (1641-1644): a location whose mask is 0 at the return is skipped (`if (!m) continue;`),
  and `sum_ent` (1616-1617) returns on `!m`: a clean store never becomes a summary entry.
- source/ir/taint.c `apply_sum` (1552-1554): an entry whose mapped mask is 0 is skipped too; entries only add
  (through `mem_write`/`op_fill`), never replace.
Missing condition: a callee that stores (LK_STORE, exact offset) to a global or a parameter's member on every
path to its returns must replace the caller's fact for that location, also with a clean value.

## Regression lock
none

## Likely fix
Record "must store" entries in the summary: at `at_exit`, keep LK_STORE locations of globals / parameter members
written on every path (mask 0 included, marked as a kill), and in `apply_sum` apply a kill entry as an exact
`mem_write(..., fill=0)`, which already replaces (`c->cur[k] = m`, taint.c:1357). Entries joined over paths where
the store is not made must stay additive.

**Fix complexity:** M
