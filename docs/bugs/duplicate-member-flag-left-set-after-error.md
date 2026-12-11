# check_fields leaves SYM_FIELD set on a member token after a "duplicate member" error: later valid structs get a false "duplicate member"

**Status:** open · **Severity:** diagnostics (false errors after a first error) · **Found:** 2026-12-11 (Sonnet review of `check_fields`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`check_fields(type, 1)` marks each member token by toggling `SYM_FIELD` in its `TokenSym.tok`; `check_fields(type, 0)`
(struct.c:1488) toggles them back. On a duplicate, pass 1 raises `tcc_error` (struct.c:78) and skips the toggle at
line 79 for that member; error recovery goes on, and pass 0 then toggles every member, so the duplicated name's token
is toggled once more than pass 1 did and stays marked. The next struct that declares that name is rejected as a
duplicate, the struct stays incomplete and its uses cascade into more false errors. A duplicate inside an anonymous
member does the same (`struct A { int a; struct { int b; int a; }; };`).

## Reproducer
out/dup1.c (judge `// diag: -Wall`):
```c
// diag: -Wall
#include <stdio.h>
struct A { int a; int b; int a; }; // expect-error: duplicate member
struct B { int a; int b; };
__attribute__((noinline)) int f(struct B *p) { return p->a + p->b; }
int main(void) { struct B x = {1, 2}; printf("%d\n", f(&x)); return 0; }
```

| | diagnostics |
|---|---|
| hosts (gcc, clang) | `3: duplicate member` only |
| tcc -O0 | `3: duplicate member 'a'`, **`4: duplicate member 'a'`**, `6: initialization of incomplete type`, `6: 'x' undeclared` |
| tcc -O1, -O2, -Os | as -O0, plus `5: dereferencing incomplete type 'B'` |

Judge verdict: `o0`.

## Root cause
Pass: none (front end). source/frontend/gen/decl/struct.c: check_fields, lines 77-79: on a duplicate the error is
raised before the toggle, so pass 1 does not toggle the second occurrence; the unconditional toggle of pass 0 (called at
line 1488) is then not the inverse of pass 1.

Missing condition: pass 0 must clear exactly the marks pass 1 set (or pass 1 must keep its toggles paired on a
duplicate).

## Regression lock
none

## Likely fix
Make the passes set/clear instead of toggle: pass 1 `ts->tok |= SYM_FIELD` (error if already set), pass 0
`ts->tok &= ~SYM_FIELD`; then a duplicate leaves no mark behind.

**Fix complexity:** S
