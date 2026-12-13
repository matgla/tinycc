# Constant `/` constant with a `_Complex int` result is lowered as a scalar divide whose value is used as an address

**Status:** open · **Severity:** correctness (miscompile, wild read) and rejects-valid · **Found:** 2026-12-13 (Sonnet review of `gen_op_impl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`gen_op_impl` skips `gen_complex_int_arith` when both operands of a complex integer `+ - * /` are constants, on the
grounds that `gen_opic` folds them. The complex block of `gen_opic` folds `+ - *`, `==` and `!=` only: `/` (and
`TOK_UDIV` for unsigned) takes `default: goto general_case`. That emits a 32-bit `DIV` of the two packed constants, and
its result, typed `_Complex int`, is then read as the address of the 8-byte object.

## Reproducer
`out/d.c` (also `out/a.c` `/ (2 + 0i)`, `out/f.c` unsigned, `out/e.c` static initializer):
```c
#include <stdio.h>
int main(void)
{
  _Complex int q = (10 + 4i) / (1 + 1i);
  printf("%d %d\n", __real__ q, __imag__ q);
  return 0;
}
```

| build | result |
|---|---|
| gcc -O2, clang -O2, clang ASan/UBSan (-m32) | `7 -3` |
| tcc -O0, -O1, -O2, -Os | HardFault (CFSR=0x01000000, unaligned access), no output |

IR before optimizations: `T0 <-- #10 DIV #1`, then `memmove(&q, T0, 8)`: the quotient 10 of the two low words is the
source address.

`out/e.c`, `static _Complex int q = (10 + 4i) / 2;`: hosts print `5 2`, tcc says
`error: initializer element is not constant`.

`out/a.c` (`/ (2 + 0i)`) and `out/f.c` (`(10u + 4i) / 2u`): hosts `5 2`, tcc HardFault at every
level.

## Root cause
`source/frontend/gen/op/op.c:gen_op_impl` (the `if (!(l_c && r_c))` test of the complex integer branch) together with
`source/frontend/gen/op/int.c:gen_opic` (the complex constant switch has no `case '/'` / `case TOK_UDIV`).

Missing condition: the "both constant" shortcut applies only to operators that `gen_opic` folds for complex constants.

**Fix complexity:** S

## Regression lock
none

## Likely fix
Add `/` and `TOK_UDIV` to the complex switch of `gen_opic`. Division needs each part sign-extended (signed) or
zero-extended (unsigned) from the element width first; the block now zero-extends both, which only `+ - *` tolerate.
A zero denominator should follow the scalar path's rule. `_Complex long long` has its own report
(complex-llong-const-op-const-lowered-as-scalar.md).
