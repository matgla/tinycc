# `__atomic_fetch_add` & co. accept a `_Float16` / `__bf16` target and add the bit patterns as integers

**Status:** open · **Severity:** correctness (invalid program accepted without a diagnostic; the add is an integer add of the bit images) · **Found:** 2026-12-09 (Sonnet review of `btype_size`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The fetch-op builtins (`__atomic_fetch_add` .. `__atomic_nand_fetch`) reject a target that is not an integer
(gcc: "operand type '_Float16 *' is incompatible with argument 1"). tcc implements the test as
`0 == btype_size(bt)`; that works for float/double (size 0) but `btype_size` returns 2 for VT_HALF and VT_BF16, so a
`_Float16 *` or `__bf16 *` target passes. The operation is then done as a 16-bit integer add on the bit images:
1.0 + 2.0 gives 0x3c00 + 0x4000 = 0x7c00 = inf. clang accepts the program and does a floating add (3.0); gcc rejects
it; tcc does neither.

## Reproducer
out/h2.c (judge mode `// diag: -Wall`):
```c
// diag: -Wall
#include <stdio.h>
__attribute__((noinline)) _Float16 f(_Float16 *p, _Float16 v)
{
  return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); // expect-error: integral
}
int main(void)
{
  _Float16 x = 1.0f;
  printf("%f\n", (double)f(&x, (_Float16)2.0f));
  return 0;
}
```
Run form (out/h1.c: same `f`, `main` prints `old` and `x`):

| build | result |
|---|---|
| gcc | `error: operand type '_Float16 *' is incompatible with argument 1 of '__atomic_fetch_add'` |
| clang | compiles; prints `1.000000 3.000000` |
| tcc -O0 (judge `o0` on h2.c; h1.c run with tcc_run) | no diagnostic; prints `1.000000 inf` |

The same program with `__bf16` in place of `_Float16`: gcc rejects it the same way, tcc -O0 compiles it silently.

## Root cause
Pass: none (front end).
source/frontend/gen/expr/atomic.c:461-464 (`parse_atomic`, operand kind `'a'`): for the fetch-op tokens the target is
rejected only if `0 == btype_size(atom->t & VT_BTYPE)` or it is a pointer;
source/frontend/gen/core/predicates.c:43-44: `btype_size` returns 2 for VT_HALF and VT_BF16.
Missing condition: the fetch-op target must be an integer type; VT_HALF / VT_BF16 are not.

## Regression lock
none

## Likely fix
Test `!is_integer_btype(bt)` (enums and bool as needed) at atomic.c:463 instead of `0 == btype_size(bt)`, or exclude
VT_HALF / VT_BF16 there. (Keep in mind the open docs/bugs/atomic-fetch-op-on-pointer-rejected.md, which changes the
pointer part of the same condition.)

**Fix complexity:** S
