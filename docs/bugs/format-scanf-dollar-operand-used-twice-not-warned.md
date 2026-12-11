# -Wformat does not warn when a scanf `N$` operand number is used more than once

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `fmt_directive`, noted in its card; reproducer by the verifier) · **Reported by:** Sonnet 5.5 (Claude Code) (finding), claude-opus-5-5 (program, verification)

## Summary
A scanf format that stores twice through the same argument (`"%1$d %1$d"`) gets no warning; gcc says "format argument 1
used more than once in gnu_scanf format". For printf the reuse is allowed (gcc only checks the types, and tcc does that too).

## Reproducer
out/d1.c (`// diag: -Wformat`, `mys` is `format(scanf,1,2)`):
```c
r += mys("%1$d %2$d", ip, jp);      // fine
r += mys("%1$d %1$d", ip);          // gcc: format argument 1 used more than once in gnu_scanf format
r += mys("%2$d %1$d %2$d", ip, jp); // gcc: format argument 2 used more than once
```
| compiler | lines 9, 10 |
|---|---|
| gcc -m32 -Wformat | warns on both |
| tcc -O0..-Os | no warning (front end, same at every level) |

Judge verdict `o0`. The same line is in out/c1.c line 20 (no expect mark there).

## Root cause
Pass: none (front end, -Wformat). source/frontend/gen/expr/attr_checks.c fmt_dollar (l.687-729): it marks `r->used[n - 1] = 1`
(l.725) without looking whether the slot is already set. The `used` table is only read for the "unused" warnings (l.963,
l.1325).

Missing condition: in a scanf format, an operand number whose `used` slot is already set (by a conversion that assigns, not a
`*` suppressed one) must warn "format argument N used more than once".

## Regression lock
none.

## Likely fix
In fmt_dollar, for `r->kind == ATTR_FMT_SCANF` and `r->used[n - 1]` already 1, warn (once per argument) before setting it.
Check that a suppressed `%*N$d` is refused before this (it is: "operand number specified with suppressed assignment").

**Fix complexity:** S
