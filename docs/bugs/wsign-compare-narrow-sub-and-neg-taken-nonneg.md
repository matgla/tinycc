# -Wsign-compare is silent for `a - b`, `1 - a`, `-a` of unsigned char operands under -Wconversion

**Status:** open · **Severity:** wrong diagnostic (missing warning, front end) · **Found:** 2026-12-09 (Sonnet review of op.c `fe_check_sign_compare` group) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
With `-Wsign-compare -Wconversion`, `(a - b) < 5u` (a, b `unsigned char`) gets no warning, although `a - b` is an
`int` that is negative for a=0, b=1 and is converted to a huge unsigned value. Without `-Wconversion` the warning is
given (the record that suppresses it is only made under -Wconversion / -Wsign-conversion); gcc warns in both cases.
`1 - a`, `a - 255` and unary `-a` are silent the same way.

## Reproducer
```c
// diag: -Wsign-compare -Wconversion
__attribute__((noinline)) int f(unsigned char a, unsigned char b)
{
  return (a - b) < 5u; // expect-warning: different signedness
}
__attribute__((noinline)) int g(unsigned char a)
{
  return (1 - a) < 5u; // expect-warning: different signedness
}
// also: return (-a) < 5u;   return (a - 255) < 5u;
```
| | warnings |
|---|---|
| gcc -Wsign-compare (with or without -Wconversion) | lines 4, 8 (p4.c); 5, 9 (p5.c) |
| armv8m-tcc -O0/-O1/-O2/-Os -Wsign-compare | lines 4, 8; 5, 9 (run by hand on p4.c, p5.c; p1.c, p2.c judged `same`) |
| armv8m-tcc -O0/-O1/-O2/-Os -Wsign-compare -Wconversion | **none** (judge `o0`: p4.c, p5.c) |

## Root cause
Pass: none (front end). source/frontend/gen/op/op.c: `fe_narrow_begin` (646-672) puts `-` (654) in the set of operators whose result is
"narrow", with ubits from the unsigned operands, sbits 0 and kmin >= 0; unary minus (unary.c 1396-1402) records,
through `fe_narrow_pend_begin(NULL)`, the class of its operand alone (ubits 8) as the class of `0 - x`. `fe_narrow_nonneg` (741-749) then reads "narrow, no signed operand,
kmin >= 0, ubits < 31" as "never negative", and `fe_known_nonneg` (306-321) makes `fe_check_sign_compare` return at 334.
That holds for `+ * | ^ &` of unsigned operands, not for `-`. The records are made only under -Wconversion /
-Wsign-conversion (gen_op_checked_narrow, fe_narrow_pend_begin), which is why the warning is lost only then (shown by
the runs above); the exact path through fe_narrow_nonneg is read from the source.

## Regression lock
none.

## Likely fix
Missing condition: a result of `-` (and unary minus) is not known nonnegative from its operands' being unsigned.
Give FeNarrow a `maybe_neg` flag set by fe_narrow_begin for `-` (not for `-` of two constants), and make
`fe_narrow_nonneg` return 0 when it is set; the -Wconversion "fits" use of the record stays as it is.

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** wrong diagnostic (missing -Wsign-compare warning, front end) · **Found:** 2026-12-08 (Sonnet review of `fe_narrow_nonneg`, op.c) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`fe_narrow_nonneg` (741) answers 1 for any record with `narrow && !sbits && kmin >= 0 && ubits < 31`. `fe_narrow_begin`
gives `uc1 - uc2` exactly that record (ubits 8, no sbits), so `fe_check_sign_compare` thinks the signed int operand cannot
be negative. It is negative whenever uc1 < uc2 and then converts to a huge unsigned. Same for `uc - 1` (constant >= 0).

## Reproducer
`out/sub_nonneg.c` (judge: `// diag: -Wsign-compare -Wconversion`):
```c
int lt(unsigned char a, unsigned char b, unsigned u) { return (a - b) < u; }
int gt(unsigned char a, unsigned char b, unsigned u) { return u > (a - b); }
```
lt(1,2,5) is 0 (1-2 converts to 4294967295).

| compiler | warnings |
|---|---|
| gcc 15 -Wsign-compare (with or without -Wconversion) | lines 5, 9 |
| armv8m-tcc -O0/-O1/-O2/-Os -Wsign-compare | lines 5, 9 |
| armv8m-tcc -O0/-O1/-O2/-Os -Wsign-compare -Wconversion | none |

(judge: `o0`, host two warnings, tcc none.) The warning disappears only when -Wconversion is on, i.e. when the
fe_narrow records are made. `(a - 1) < u` is silent the same way.

## Root cause
Pass: none (front end).
source/frontend/gen/op/op.c: `fe_narrow_nonneg` 748 (the record has no operator, `-` is indistinguishable from `+`).

## Regression lock
none.

## Likely fix
Missing condition: the result of a `-` is not never-negative, whatever its operands. Record the operator (or a `maybe_neg`
flag set by `fe_narrow_begin` for `-`, propagated through `fe_narrow_operand_at`) and test it in `fe_narrow_nonneg`.

**Fix complexity:** S
