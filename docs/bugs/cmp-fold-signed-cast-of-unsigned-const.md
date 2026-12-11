# CMP/SETIF fold takes signedness from the constant's unsigned flag, not from the condition

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `cpt_try_cmp_setif_fold`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

A signed comparison `(int)a < 1`, where `a` is an `unsigned` variable holding a constant >= 2^31, is folded by
const_prop_tmp as an unsigned compare. The SETIF carries the signed condition (cond=0x9c, TOK_LT), but the CMP
operand that came from `a` keeps the unsigned flag of `a`'s type, and `unsigned_cond_for_cmp_operands` turns the
condition into TOK_ULT before evaluating. -O0 (no fold) uses the SETIF's signed condition and is right.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int q3(int k){ unsigned a = 0x80000000u; int q = (int)a < 1; return q+k; }
int main(void){ printf("%d\n", q3(1)); return 0; }
```

| compiler | output |
|----------|--------|
| clang (ASan+UBSan), clang -O2, gcc -O2 | 2 |
| tcc -O0 | 2 |
| tcc -O1 | 1 |
| tcc -O2 | 1 |
| tcc -Os | 1 |

The same bug: `unsigned a = 0x90000000u; (int)a > 0` gives 1 instead of 0 (pack `out/b1.c` m8), and
`(int)a < (int)b` with `a = 0x80000000u, b = 1` gives 0 instead of 1 (`out/c1.c`, `out/a2.c` g6).

IR at -O1: after const_var_prop `CMP #-2147483648,#1 ; V1 <-- (cond=0x9c)`; after const_prop_tmp `V1 <-- #0`.

Disabling runs at -O1: `TCC_DISABLE_PASS=const_var_prop` gives 2 (right); `const_prop_tmp` alone gives 1 and
`ssa:const_prop_tmp` alone gives 1; both `const_prop_tmp,ssa:const_prop_tmp` give 2 (right): either variant of the
pass folds it wrong.

## Root cause

Pass: const_prop_tmp (flat and ssa variants).
source/opt/flat/scalar/const_prop_tmp.c:411 (`cpt_try_cmp_setif_fold`) passes `cs1`/`cs2` to
`evaluate_compare_condition_cmp_annotated`, which calls `evaluate_compare_condition_cmp_operands`
(source/opt/util/cond_util.c:334); there `unsigned_cond_for_cmp_operands` (cond_util.c:279) turns TOK_LT/GE/LE/GT into
the unsigned form when either operand's type is unsigned. That the folded constant carries `a`'s unsigned flag is an
inference from the code (signed -2^31 < 1 is true; only the unsigned upgrade yields 0) and from the disabling runs; the
operand flag was not dumped. The flag describes the variable's declared type, not the compare: the cast `(int)a`
changes no IR operand.

Missing condition: a CMP fold must evaluate the compare with the signedness the SETIF condition states; an operand's
unsigned flag may not turn TOK_LT/GE/LE/GT into the unsigned form when the front end emitted a signed compare.

## Regression lock

none

## Likely fix

Evaluate with the SETIF's condition as is (the front end already emits TOK_ULT etc. for unsigned compares, and -O0
code, which does not fold, follows the SETIF condition), or refuse to fold when the operand flag and the condition
disagree. Check the other callers of `evaluate_compare_condition_cmp_operands` for the same upgrade.

**Fix complexity:** M
