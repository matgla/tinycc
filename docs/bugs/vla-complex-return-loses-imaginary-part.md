# `return vla[i];` of a `_Complex double` loses the imaginary part

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (Sonnet review of `gen_return_emit`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When a VLA is live, `gen_return_emit` loads a non-struct lvalue operand into a vreg temp before SP is restored. For a
`_Complex double` the LOAD moves only 8 bytes (the real part) into the temp; the RETURNVALUE then copies 16 bytes
from the temp slot, whose upper half was never written. The same return from a fixed-size array (out/c2.c) is right.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) _Complex double c(int n, int i) {
  _Complex double v[n]; for (int k = 0; k < n; k++) v[k] = k + 1.5 + (k + 2) * 1.0i; return v[i];
}
int main(void) { _Complex double z = c(4, 1); printf("%f %f\n", __real__ z, __imag__ z); return 0; }
```

| | output |
|---|---|
| gcc, clang | `2.500000 3.000000` |
| tcc -O0, -O1, -O2, -Os | `2.500000 0.000000` |

Judge verdict `o0` (out/c.c, with a struct VLA return in the same program); the levels were run on QEMU with
`tcc_run`. Disassembly at -O0: `ldr r0,[r1]; ldr r2,[r1,#4]; strd r0,r2,[r7,#16]` (8 bytes), `mov sp, r0`
(VLA restore), then `ldrd r0,r1,[r7,#16]; ldrd r2,r3,[r7,#24]` (16 bytes; `[r7,#24]` never stored).

## Root cause
Pass: none (front end).
- source/frontend/gen/stmt/block.c:437-455: the early load is gated on `(func_vt.t & VT_BTYPE) != VT_STRUCT` and
  `VT_LVAL`, so a `_Complex` operand takes the scalar `TCCIR_OP_LOAD` into one vreg temp, which holds 8 bytes.
  defer.c:229-232 (`defer_settle_return_value`) already notes this ("a temp holds a scalar: 8 bytes of a _Complex
  double") and copies `_Complex` to a frame slot instead.

Missing condition: the early VLA load must exclude `VT_COMPLEX` (copy it to a local slot, as
`defer_settle_return_value` does).

## Regression lock
none

## Likely fix
In `gen_return_emit`, for `vtop->type.t & VT_COMPLEX` allocate a frame slot (`tcc_ir_frame_alloc`) and `vstore` the
value there instead of the scalar LOAD, like the struct/complex branch of `defer_settle_return_value`.

**Fix complexity:** S
