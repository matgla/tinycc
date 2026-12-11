# yasc: `borrows(p)` naming the 28th or a later parameter silently drops that source

**Status:** open · **Severity:** correctness (missing diagnostic, use after free accepted) · **Found:** 2026-12-09 (Sonnet review of `yasc_result_sources`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`char *borrows(a28) f(char *a1, ..., char *a28)` is accepted, but the result borrows from nothing: the bit for parameter 28 does not
fit in YASC_BORROWS_MAX (27) bits and is skipped without an error. `-Wlifetime` then misses a use after free of the result.
The same function with `borrows(a27)` and 27 parameters is reported correctly. The elision path (no `borrows`) drops view
parameters from the 28th on the same way (inference from reading line 1013; not run).

## Reproducer
out/a1.c (28 parameters; `pick1` borrows a1 and is the control, `pick28` borrows a28):
```c
// diag: -Wlifetime
#pragma yasc
void free(drop void *?owned p);
void use(char *p);
char *borrows(a28) pick28(char *a1, ..., char *a28);
void f28(char *owned x, char *owned y)
{
  char *r = pick28(y, ... , y, x);   // x is the 28th argument
  free(move(x));
  use(r); // expect-error: used after
  free(move(y));
}
```
| | diagnostics |
|---|---|
| expected (as for pick1 line 12) | line 20: 'r' is used after 'x', which it borrows from, was freed |
| tcc -O0 / -O1 / -O2 / -Os -Wlifetime | **none** for line 20 (judge `o0`; the levels agree with -O0); line 12 (pick1) reported |

out/a2.c: the 27-parameter version with `borrows(a27)` is reported (judge `same`).

## Root cause
Pass: none (front end). source/frontend/gen/decl/declarator.c, yasc_result_sources lines 1002-1003 (`if (k < YASC_BORROWS_MAX) code |= 1 << k;`)
and 1013-1014 (elision, `i < YASC_BORROWS_MAX`): an index beyond the mask is dropped with no error.

## Regression lock
none

## Likely fix
Error out ("a view result can borrow from at most 27 parameters; borrows(%s) names parameter %d") when `k >= YASC_BORROWS_MAX`
in the named path; in the elision path, error if a view parameter lies beyond the mask.

Missing condition: a parameter named by borrows(...) (or a view parameter under elision) whose index does not fit the source mask must be an error, not dropped.

**Fix complexity:** S
