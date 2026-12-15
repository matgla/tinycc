# param_copy_alias renames an over-aligned local onto the stack parameter it copies, which has only the parameter's alignment

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-14 (Sonnet review of `pca_try`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`_Alignas(8) struct S l = p;` (a struct of ints, alignment 4, `p` passed wholly on the stack) is a copy of a parameter
into a local. `pca_try` checks only sizes (`tcc_ir_frame_object_size_at`) and renames every reference to `l` onto the
parameter slot `P5`. The object that was declared 8-byte aligned now lives at the parameter's address, which is only
4-byte aligned, so `(uintptr_t)&l & 7` becomes 4 instead of 0 (C11 6.2.8 requires the stated alignment). At -O0 the
frame slot is 8-aligned and the program is right; with `TCC_DISABLE_PASS=param_copy_alias` it is right at every level.

## Reproducer

`out/align.c` (the second line, from `g`; `f` gets `p` split between r1-r3 and the stack, the pass leaves that copy
alone and its line is 0 everywhere):

```c
#include <stdio.h>
#include <stdint.h>
struct S { int a[4]; };
__attribute__((noinline)) int low(void *p, int m) { return (int)((uintptr_t)p & m); }
__attribute__((noinline)) int g(int x, int y, int z, int w, int v, struct S p)
{
  _Alignas(8) struct S l = p;
  return low(&l, 7) + x + y + z + w + v;
}
int main(void)
{
  struct S s = {{1, 2, 3, 4}};
  printf("%d\n", g(0, 0, 0, 0, 0, s));
  return 0;
}
```

| build | output |
| --- | --- |
| clang ASan/UBSan, clang -O2, gcc -O2 (-m32 -malign-double) | `0` |
| tcc -O0 | `0` |
| tcc -O1, -O2, -Os | `4` |
| tcc -O1, -O2 with `TCC_DISABLE_PASS=param_copy_alias` | `0` |

IR of `g` after `param_copy_alias` (-O1): the eight load/store instructions of the copy are NOPs and the call gets
`T4 <-- &P5` in place of `Addr[StackLoc[-24]]`.

## Root cause

Pass: `param_copy_alias`. `source/opt/flat/memory/param_copy_alias.c: pca_try`, the destination/source checks at lines
403-417 (for a parameter source only 416: not a STRUCT template, offset in range) and the rename loop at 480-523.
Nothing compares the alignment the destination object was declared with to the alignment of the source slot.
The same gap for a local source (lines 407-415, a 4-aligned local copied into an `_Alignas(8)` local) is an inference
from the code: the one program tried for it (a call result copied on) was not renamed.

Missing condition: the destination's declared alignment must not exceed the alignment the source slot is known to have.

## Regression lock

None.

## Likely fix

Refuse the rename when the destination frame object's requested alignment is larger than the source's (for a
parameter source: larger than 4, the stack-argument alignment of a non-8-aligned type). The sibling bug
`nrvo-overaligned-local-loses-alignment.md` (sret_nrvo) has the same missing condition in another pass; and
`overaligned-local-slot-not-aligned.md` (the frame slot itself) is separate: after it is fixed this pass would still
break the declared alignment.

**Fix complexity:** S
