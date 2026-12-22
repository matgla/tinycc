# The value of `c ? a : b` on `_Complex float` is used as an address by `==` / `!=`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-22 (probing the sibling consumers of `source/frontend/gen/op/complex.c` while fixing complex-select-value-used-as-address.md) · **Reported by:** muse-glimmer

## Summary

`(c ? a : b) == b` on `_Complex float` faults at run time (exit 1 under QEMU,
BFAR 0x40400004 at -O0, no output). The `?:` result is a register value;
`gen_complex_float_cmp` reads its imaginary half with `incr_offset`, which
treats the value as an address.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int cmpf(float _Complex a, float _Complex b, int c){ return (c?a:b) == b; }
int main(void){ printf("%d %d\n", cmpf(1+2i,3+4i,0), cmpf(1+2i,3+4i,1)); return 0; }
```

Hosts: `1 0`. tcc -O0: HardFault, exit 1.

## Root cause

Pass: none (front end). `source/frontend/gen/op/complex.c:gen_complex_float_cmp`,
the imaginary-part branch: for a non-constant complex operand it strips
`VT_COMPLEX` and calls `incr_offset(elem_size)`, which calls `gaddrof()` on
the operand. A `?:` result is a plain register value (`r == 0`), so the
value bits are used as an address. The `*` and `+` consumers were fixed by
materializing register-value complex operands to a held frame slot in
`gen_complex_float_arith` / `gen_complex_float_mul`; `gen_complex_float_cmp`
has no equivalent materialization.

## Regression lock

none

## Likely fix

Materialize a non-lvalue, non-constant complex operand to a held frame slot
at the top of `gen_complex_float_cmp` (as `gen_complex_float_materialize`
does for `+`/`-`/`*`), before either component is extracted.

**Fix complexity:** S
