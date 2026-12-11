# -Wdangling-pointer: a frame address stored through a copy of a pointer parameter, or into `garr[i]`, is not reported

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `dp_block`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`int **q = pp; *q = &x;` (pp a parameter) gets no warning at any level, while `*pp = &x;` is reported "stored
through 'pp'"; gcc -O2 -Wdangling-pointer=2 reports the copy ("storing the address of local variable 'x' in '*q'").
Likewise `garr[c] = &x;` with a variable index (garr a global array) is not reported, while `garr[1] = &x;` is
("stored in global 'garr'"); gcc does not warn about the indexed store either, so that half is tcc's own
inconsistency, not a host difference.

## Reproducer
`out/a5.c`:
```c
// diag: -Wdangling-pointer -Wreturn-local-addr
#include <stdio.h>
int *g; int *garr[4]; int gi;
__attribute__((noinline)) void f(int **pp) {
  int x = 1;
  int **q = pp;
  *q = &x; // expect-warning: stored through
}
int main(void){ int *r=0; f(&r); r=0; printf("ok\n"); return 0; }
```
`out/a4.c`: `void f(int c) { int x = 1; garr[c] = &x; }` (`// expect-warning: stored in global`).

| | a5.c line 7 | a4.c line 6 |
|---|---|---|
| gcc -O2 -Wdangling-pointer=2 | warning (`storing the address of local variable 'x' in '*q'`) | no output |
| tcc, constant-index / direct form (`*pp = &x`, `garr[1] = &x`) | warning | warning |
| tcc -O0, -O1, -O2, -Os | no output | no output |

Judge verdict `o0` for both.

## Root cause
Pass: none (diagnostic, -Wdangling-pointer).
- source/ir/lifetime.c:8474-8503 (`dp_lasting_dest`): a store counts as lasting only through a SYMREF lvalue
  (a global at a constant address), a PARAM vreg, or a TEMP read in the same block straight from a param
  (DP_PARAM); a VAR that holds a copy of the parameter has no DP_PARAM state (`dp_value` 8462-8466 gives a VAR only
  DP_VIA or 0), and a computed address into a global array is a plain vreg lvalue.
- source/ir/lifetime.c:8506-8526 (`dp_loc`): only SYMREF lvalue destinations become followed globals, so
  `garr[c]` is not followed to the exit either.
Missing condition: a frame address stored through a pointer derived from a parameter (through any copy) or into any
element of a global object must be reported.

## Regression lock
none

## Likely fix
Let followed variables carry DP_PARAM (a VAR assigned from a param keeps the param index); treat a store whose
address is a global's address plus an unknown offset as a store into that global (report at the store, it cannot be
cleared by a later store to an unknown element).

**Fix complexity:** M
