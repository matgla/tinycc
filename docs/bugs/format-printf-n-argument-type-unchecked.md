# -Wformat never checks the argument of printf `%n`

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-09 (Sonnet review of `fmt_use`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`printf("%n", 5)`, `printf("%n", (double *)p)` and `printf("%ln", int_ptr)` get no warning under -Wformat. gcc says
"format '%n' expects argument of type 'int *', but argument 2 has type ..." .

## Reproducer
out/n1.c (`// diag: -Wformat`, `myp` declared `format(printf,1,2)`):
```c
r += myp("%n", 5);     // gcc: format '%n' expects argument of type 'int *'
r += myp("%n", dp);    // double *
r += myp("%ln", ip);   // int * for long *
```
| compiler | lines 7, 8, 9 |
|---|---|
| gcc 14 -Wformat | warns on all three (`format '%n' expects argument of type 'int *'`, ..., `'%ln' expects 'long int *'`) |
| clang -Wformat | warns on all three |
| tcc -O0/-O1/-O2/-Os | no warning (front end: the same at every level) |

Judge verdict `o0` (diag mode; the host messages were checked by the verifier with gcc and clang). The correct lines
`myp("%n", ip)` and `myp("%ln", lp)` get no warning on either side.

## Root cause
source/frontend/gen/expr/attr_checks.c: fmt_conv_class (l.588-589) maps printf `n` to class `'n'`. fmt_type_ok (l.1086-1105)
has no `case 'n'` in the printf switch; its `if (fc->cur_conv == 'n') goto int_pointer;` (l.1090) sits under
`case 'd': case 'u':`, which `%n` never reaches. The switch falls out to `return 1` (l.1130). fmt_expected has a `case 'n'`
(l.1038) that is therefore never used for printf.

Missing condition: fmt_type_ok's printf switch accepts any argument for class 'n' instead of requiring a pointer to the integer type the length modifier names.

## Regression lock
none

## Likely fix
Add `case 'n': goto int_pointer;` to the printf switch (and drop the dead `cur_conv == 'n'` test under 'd'/'u'); int_pointer
uses pt/lm as scanf does (`%hhn` -> char, others by fmt_lm_int).

**Fix complexity:** S
