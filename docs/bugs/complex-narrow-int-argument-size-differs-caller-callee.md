# A `_Complex short` / `_Complex char` argument takes two registers at the call and one in the callee

**Status:** open · **Severity:** correctness (ABI mismatch, wrong code at every level) · **Found:** 2026-12-07 (review of `tcc_abi_classify_argument`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (QEMU runs, cause)

## Summary
The call site and the callee build the argument layout from two different descriptions of a complex argument. The
call site (arm-thumb-callsite.c, `thumb_build_call_layout_from_ir`) gives every complex that is not 64-bit per part a
size of 8 and alignment 4: two core registers. The callee (source/ir/gen/params.c, `tcc_ir_param_abi_desc`) uses
`type_size`: 4 bytes for `_Complex short`, 2 for `_Complex char`, one register. Every argument after it is read one
register off.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void f(_Complex short a, int b, int c, int d, int e)
{
  printf("%d %d ", __real__ a, __imag__ a);
  printf("%d %d %d %d\n", b, c, d, e);
}
__attribute__((noinline)) void g(short x, short y, int b)
{
  _Complex short a;
  __real__ a = x;
  __imag__ a = y;
  f(a, b, b + 1, b + 2, b + 3);
}
int main(void) { g(3, 4, 10); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `3 4 10 11 12 13` |
| tcc -O0 | `3 4 1 10 11 12` |
| tcc -O1, -O2, -Os | `3 4 268436799 10 11 12` |

The judge's verdict is `o0` (tcc -O0 already differs from the hosts); the other levels were run on QEMU (mps2-an505,
the judge's `tcc_run`). The `_Complex char` form (same program with `char`) prints `3 4 30474240 10 11 12` at -O0 and
`3 4 -788529152 10 11 12` at -O1/-O2/-Os.

## Root cause
Pass: none (ABI lowering, no TCC_DISABLE_PASS gate).
- source/backend/arch/arm/thumb/arm-thumb-callsite.c:248-256: `elem_size = irop_is_64bit(...) ? 8 : 4`, size
  `elem_size * 2`, so a complex of two 16-bit or 8-bit parts is described as 8 bytes.
- source/ir/gen/params.c:218-224: the callee's descriptor takes `type_size(type, &align)`, the real 4 or 2 bytes.
`tcc_abi_classify_argument` (arm_aapcs.c) is right for each description; the two descriptions differ.

## Regression lock
none

## Likely fix
Build the call-site size and alignment from the complex type's element (as params.c does through `type_size`), or
have both sides use one descriptor builder.

**Fix complexity:** S
