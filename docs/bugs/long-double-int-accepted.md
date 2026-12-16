# `long double int`, `long int double` and `_BitInt(32) short` are accepted

**Status:** open · **Severity:** correctness (missing diagnostic, invalid program accepted) · **Found:** 2026-12-16 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary
C11 6.7.2p2 allows only the listed sets of type specifiers. tcc compiles several sets outside them without a message.

## Reproducer
`out/o.c` (judge: `o0`):
```c
// diag: -Wall
long double int x; // expect-error: basic types
int main(void)
{
  return 0;
}
```

One declaration per file, `armv8m-tcc -ccompat -c`:

| declaration | clang -m32 -std=c2x | tcc |
|---|---|---|
| `long double int x;` | error | accepted |
| `long int double x;`, `int long double x;` | error | accepted |
| `_BitInt(32) short x;`, `_BitInt(32) long x;` | error | accepted |
| `long double char x;`, `int _BitInt(32) x;` | error | error |

## Root cause
Pass: none (front end, source/frontend/gen/decl/btype.c, `parse_btype_body`).
- Lines 248-251 and 327-330: `long double` / `double long` is formed by rewriting `t` without looking at `bt`/`st`, and
  `long double` leaves `bt` as -1, so a following `int` passes the check at line 222; an `int` before `double` is not
  looked at either.
- Lines 214 and 222: a `_BitInt(N)` whose container is `int` has `bt == VT_INT` and is taken for the keyword `int`.

Missing condition: `long` + `double` must refuse any other basic type word, and `_BitInt` must refuse `short`/`long`.

## Regression lock
None.

## Likely fix
Set `bt = VT_LDOUBLE` when `long double` is formed and check `bt`/`st` there; remember that `bt` came from `_BitInt`.

**Fix complexity:** S
