# Struct and `_Complex` atomic operands are passed to the helpers by their C type, not as an integer

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `gen_internal_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The helpers take `uintN_t`.  parse_atomic leaves a value-pointer argument (`l`) with the atomic's type, and
gen_internal_call passes it as is.  An 8-byte struct of alignment-4 members goes in r1:r2 instead of r2:r3
(AAPCS), and a `_Complex short` is passed as its real half only.

## Reproducer
`out/s8.c`: `struct __attribute__((aligned(8))) S { int a, b; }`, `__atomic_store(&g, &v, 5)` with v = {3,4}.
The target runtime has no `__atomic_*_8` in the judge's link, so the file defines them under `__TINYC__` with the
standard prototypes.
hosts: `3 4 / 3 4 / 3 4 9 / 1 20 21`; tcc -O0: `4 5 / 268436201 268436597 / 268436201 268436597 4 / 0 4 5`.
The first line is {b, memorder}: the value was read one register late.  The later lines also involve
atomic-aggregate-result-left-in-register.md.

`out/cplx.c` (`_Complex short`, aligned 4, store of {5,6}): hosts imag `6`, tcc -O0 `0`
(`ldrsh r0,[sp,#20]; stl r0,[r3]`).

Judge verdict "o0" for both; tcc -O1 prints the same wrong output (verified with the judge's runner, 2026-12-07), so every level.

## Root cause
Pass: none (front end). The register placement is shown by the s8.c output (b and memorder read for a, b) and the
cplx.c -O0 code; the code lines below are from reading.
source/frontend/gen/expr/atomic.c: parse_atomic lines 478-480 (`case 'l'`, `indir(); gen_assign_cast(atom)`) and
gen_internal_call line 315 (FUNCPARAMVAL with the operand's own type).  Missing condition: every value operand of a sized helper must have the unsigned integer type of that size.

## Regression lock
none

## Likely fix
For a non-integer atom of size 1/2/4/8, retype the `l` lvalue to the unsigned integer of that size before the call.
Check float/double under -mfloat-abi=hard too (not run).

**Fix complexity:** M

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `parse_atomic`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__atomic_store_8(ptr, uint64, order)` takes the value in r2:r3 and the order on the stack. For a struct of two
ints (alignment 4) tcc passes the struct in r1:r2 and the order in r3.

## Reproducer
`out/abi8.c`. The tree's `lib/atomic.S` has no `__atomic_store_8`, so the program defines it with libatomic's
signature.

```c
#include <stdio.h>
struct pair { int a, b; };
#ifdef __TINYC__
void __atomic_store_8(void *p, unsigned long long v, int m) { (void)m; *(unsigned long long *)p = v; }
#else
#define __atomic_store(p, v, m) ((void)(*(p) = *(v)))
#endif
static union { struct pair s; unsigned long long align; } g;
__attribute__((noinline)) void st(struct pair *p, struct pair *v) { __atomic_store(p, v, __ATOMIC_SEQ_CST); }
int main(void) {
  struct pair v = {11, 22};
  st(&g.s, &v);
  printf("%d %d\n", g.s.a, g.s.b);
  return 0;
}
```

Judge verdict `o0`: hosts `11 22`, tcc -O0 `22 5`; tcc -O1 `22 5` too (verified 2026-12-07), so every level.
The output shows the placement: `v` is read from r2:r3, which hold the struct's second word and the order (5).

## Root cause
Pass: none (front end); the placement is inferred from the output above, the code lines from reading.
`source/frontend/gen/expr/atomic.c:parse_atomic`, line 480 (`gen_assign_cast(atom)` keeps the
struct type) and line 537 (`gen_internal_call` passes it as a struct).

Missing condition: the arguments and result of a sized `__atomic_*_N` helper must have the N-byte integer type.

By reading only, not run: `__atomic_load_8` and `__atomic_exchange_8` are called with a struct return type (line
537), so tcc would expect a hidden result pointer where the helper returns r0:r1.

## Regression lock
None.

## Likely fix
Same as `atomic-load-exchange-of-small-struct-wrong-result.md`: retype non-scalar atomics to the unsigned integer
of their size before the call.

**Fix complexity:** M
