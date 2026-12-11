# `&a` of a VLA gives the address of the slot holding its base pointer, not the array

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A VLA lives behind a frame slot that holds its base pointer. Taking its address (`&a`, type `int (*)[n]`) yields
the address of that slot instead of the base pointer, so `(*p)[i]` reads the slot (the pointer value itself and the
words after it). `a[i]` used directly is right. Not specific to typedefs: `int (*p)[n] = &a` fails too.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(int n)
{
  int a[n];
  int (*p)[n] = &a;
  a[0] = 7;
  return (*p)[0];
}
int main(void) { printf("%d\n", f(3)); return 0; }
```

| | output |
|---|---|
| gcc, clang | `7` |
| tcc -O0 | `-2130706488` (a stack address) |
| tcc -O1, -O2, -Os | `1` |

Run on QEMU (mps2-an505, `tcc_run`). -O0 disassembly of `f`: the VLA base is stored at `[r7, #8]`; `p` is
`add.w r0, r7, #8` (the slot), `a[0] = 7` stores through `ldr r1, [r7, #8]`, and `(*p)[0]` is `ldr r0, [r1]` with r1 = that slot address,
the slot's content. The pack's `out/v6.c`, `out/v7.c`, `out/v2.c`, `out/v3.c` and the `f` lines of `out/a.c`
(judge verdict `o0`) all read a VLA through a pointer to it.

## Root cause
Pass: none (front end).
- source/frontend/gen/expr/unary.c:130-176 (`unary_take_address`): a VT_VLA operand is treated like a VT_ARRAY
  (`mk_pointer` + `gaddrof`); for a VLA the lvalue on the vstack is the slot of the base pointer, so `gaddrof` gives
  the slot's address. (Inference from the disassembly; the exact place that should load the base was not traced.)
Missing condition: for a VLA, the address of the object is the base pointer loaded from its slot.

## Regression lock
none

## Likely fix
In `unary_take_address`, for a VT_VLA local load the slot (the same load `a[i]` does) instead of `gaddrof`, and
give the result type `pointer to VLA`.

**Fix complexity:** M
