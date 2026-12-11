# -Wsign-compare (and -Wextra) warns for `u < (c & 0x7f)`: the `x & C` is never negative fact exists only under -Wconversion

**Status:** open · **Severity:** wrong diagnostic (false warning, front end) · **Found:** 2026-12-08 (Sonnet review of `fe_known_nonneg`) · **Reported by:** Sonnet 5.5 (Claude Code) (group review), claude-opus-5-5 (program, verification)

## Summary
`fe_check_sign_compare` stays quiet when the signed operand is known non-negative (`fe_known_nonneg`). For `x & C`
with `C >= 0` (and `uc + 1`) that knowledge comes from `fe_narrow_nonneg`, which reads the -Wconversion record of the
operand. Those records are only made when `-Wconversion` or `-Wsign-conversion` is on (`gen_op_checked`). With plain
`-Wsign-compare`, or `-Wextra` (which enables it), `u < (c & 0x7f)` and `u < (i & 0xff)` are warned about; gcc and
clang say nothing, and tcc too once `-Wconversion` is added.

## Reproducer
```c
// diag: -Wsign-compare
__attribute__((noinline)) int f(unsigned u, unsigned char c, int i)
{
  int r = 0;
  if (u < (c & 0x7f))
    r++;
  if (u < (i & 0xff))
    r++;
  return r;
}
```

| compiler | warnings |
|---|---|
| gcc -Wsign-compare, clang -Wsign-compare | none |
| tcc -Wsign-compare -Wconversion (every level) | none |
| tcc -Wsign-compare, -O0 / -O1 / -O2 / -Os | `5: warning: comparison of integer expressions of different signedness: 'unsigned int' and 'int'` and the same on line 7 |
| tcc -Wextra | the same two warnings |

Judge: `o0` (the -O0 warnings against a program with no expect comment).

## Root cause
Pass: none (front end). `source/frontend/gen/op/op.c`: `fe_known_nonneg` (306-321) handles constants, comparison
results and narrow unsigned types itself and leaves `x & C` to `fe_narrow_nonneg` (line 320, body 741-749), which
returns 0 when `fe_narrow_find` finds no record. The records are written only in `gen_op_checked_narrow`, which
`gen_op_checked` (line 813) calls only under `warn_conversion || warn_sign_conversion`.
Missing condition: the non-negative facts `fe_check_sign_compare` relies on must be computed whenever -Wsign-compare
(or another consumer of `fe_known_nonneg`) is on, not only under -Wconversion.

## Regression lock
none

## Likely fix
Make the record in `gen_op_checked` also when `warn_sign_compare` is on (`(warn_conversion || warn_sign_conversion ||
warn_sign_compare) && fe_eval_checks_wanted()`), or let `fe_known_nonneg` recognise a bitwise AND with a non-negative
constant operand itself. Check against the open report on the inverse case under -Wconversion
(`a - b` of unsigned char taken as non-negative, op__fe_check_sign_compare_15/narrow-nonneg-sub-and-neg-of-unsigned.md):
turning the records on for -Wsign-compare alone would carry that wrong "non-negative" into plain -Wsign-compare.

**Fix complexity:** S
