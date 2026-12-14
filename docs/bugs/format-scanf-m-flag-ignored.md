# -Wformat ignores the scanf `m` (allocate) modifier: `%ms` with `char *` and `%s` with `char **` are both accepted

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `fmt_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
fmt_directive consumes the `m` (l.851) and forgets it. fmt_type_ok's scanf `case 's'` accepts a pointer to a byte *or*
a pointer to a pointer for every `%s`, `%c`, `%[`. So `%ms` with `char *` (a buffer overflow in real code: glibc stores
a malloc'd pointer into it) and `%s` with `char **` get no warning. `%md` is accepted too.

## Reproducer
out/a2.c (`// diag: -Wformat`, `mys` is `format(scanf,1,2)`):
```c
r += mys("%ms", b);   // b is char *      gcc: expects 'char **'
r += mys("%s", pp);   // pp is char **    gcc: expects 'char *'
r += mys("%mc", b);   r += mys("%m[a]", b);   r += mys("%md", ip); // gcc: 'm' flag used with '%d'
```
gcc -m32 -Wformat warns on all five lines; tcc -O0 and every level: nothing. Judge verdict `o0`.

## Root cause
Pass: none (front end, -Wformat). attr_checks.c fmt_directive l.851-852 (`if (*p == 'm') p++;` with no record), fmt_type_ok l.1117-1120
(`(pt->t & VT_BTYPE) == VT_BYTE || ... == VT_PTR`: both shapes for every string conversion).

Missing condition: whether `m` was given must select which one of `char *` / `char **` the %s, %c, %[ conversion needs, and `m` on any other conversion must warn.

## Regression lock
none.

## Likely fix
Store `r->cur_m` (and the `lm`) in fmt_directive; fmt_type_ok requires pointee byte when !m, pointer-to-byte when m;
fmt_expected prints `char **`.

**Fix complexity:** S
