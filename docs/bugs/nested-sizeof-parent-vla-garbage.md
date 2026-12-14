# A nested function reads a parent VLA's hidden size slot from its own frame (sizeof garbage, 2-D indexing faults)

**Status:** open · **Severity:** correctness (miscompile, wrong value at -O0) · **Found:** 2026-12-10 (Sonnet review of `prescan_captured_vars`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A GNU nested function that uses the runtime size of a parent's variable length array (`sizeof(a)` of a parent VLA,
`sizeof` of a parent VLA typedef, or the row size when indexing a parent 2-D VLA) reads the hidden size slot at the
parent's FP-relative offset but from its own frame. `sizeof` gives garbage; `a[i][j]` on a parent `int a[n][m]`
hard-faults. Element access of a 1-D parent VLA (`a[n-1]`, the array pointer slot is captured) is correct.

## Reproducer
`out/b1.c` (judge verdict `o0`):
```c
#include <stdio.h>
__attribute__((noinline)) int h2(int n) {
  int a[n];
  for (int i = 0; i < n; i++) a[i] = i * 3;
  int sz(void) { return (int)sizeof(a); }
  return sz();
}
int main(void) { printf("%d\n", h2(5)); return 0; }
```

| program | hosts (gcc, clang) | tcc -O0 | tcc -O1 | tcc -O2 | tcc -Os |
|---|---|---|---|---|---|
| out/b1.c (`sizeof(a)`) | 12 / 20 | 12 / -2130706464 | 12 / 20 | 12 / 20 | 12 / 20 |
| out/a1.c (`h`: loop + `sizeof(a)`) | ... 134 | ... 33554462 | ... 33554462 | ... 134 | ... 134 |
| out/b2.c `h` (`a[i][j]` of parent `int a[n][m]`) | 34 | HardFault (BFAR=0x82FFFF3C) | 34 | 34 | 34 |
| out/b2.c `h3` (`sizeof` of parent VLA typedef `T`) | 30 | 1631584216 (alone) | 30 | 30 | 30 |

(Judge verdict `o0` for a1.c, b1.c and b2.c.) At -O0 every shape is wrong; at -O1 a1.c is still wrong; -O2/-Os happen
to fold or keep the value in a register here.

-O0 disassembly of `sz` (from `int h2(int n){int a[n]; int sz(void){return sizeof(a);} return sz();}`):
```
sz.0:  push {r7, sl}; sub sp,#8; add r7,sp,#0
       str.w sl, [r7, #4]      @ static chain saved at FP-4
       ldr   r0, [r7, #4]      @ "sizeof(a)": reads FP-4 of its OWN frame = the chain pointer
h2:    ... lsls r1,r0,#2; str r1,[r7,#12]   @ size n*4 at parent FP-4 (FP = r7+16, passed in sl)
```
The nested function returns the static chain address (0x81000020-like values) instead of 20.

## Root cause
Pass: none (front end, nested-function capture).
`source/frontend/gen/nested/nested.c`, `prescan_captured_vars`, lines 975-980: one capture entry per variable
(`captured_offsets = s->c`, `captured_types = s->type`). The VLA's size lives in a separate hidden local slot (the
type's ref carries its frame offset); nothing records it as captured, so the nested body's VLA size load is emitted as
a plain local at that offset of its own frame (shown by the disassembly above). That the fix belongs in the capture
table rather than in the VLA size load path (the VLA size load resolving a parent slot through the chain) is an
inference.

Missing condition: a captured variable (or a VLA typedef) whose type has runtime size slots also has those slots read
through the static chain.

## Regression lock
none

## Likely fix
When the nested function's code reads a VLA size slot that belongs to the parent frame (a VLA type whose size slot
offset is the parent's), load it through the static chain like a captured variable: either capture the size slot(s)
in `prescan_captured_vars` (for `s->type.t & VT_VLA`, every dimension's slot, and VLA typedefs named in the body), or
have the VLA size lookup detect a parent slot when `has_static_chain` and go through the chain. Test 1-D sizeof, 2-D
indexing, a VLA typedef, and a two-level nest.

**Fix complexity:** M
