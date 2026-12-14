# `&&L != &&M` is 0 at -O1: dce drops the unreachable block of an address-taken label and both labels land on one address

**Status:** open · **Severity:** correctness (GNU C extension; low: distinct label addresses are what gcc and clang give, the GCC manual does not promise them) · **Found:** 2026-12-06 (group review of `source/ir/regalloc_entry.c`, programs by GLM-5.4; judged and attributed by claude-opus-5-5) · **Reported by:** GLM-5.4, claude-opus-5-5

## Summary

Two labels whose addresses are stored, one block reached only by a branch that becomes a conditional move, the other
reached by nothing: at -O1 the two blocks are gone and `&&L`, `&&M` name the same address. -O1, -O2, -Os; -O0 is right.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(int c) {
    static void *labs[2];
    labs[0] = &&L; labs[1] = &&M;
    int r = 0;
    if (c & 1) goto L;
    r = 3;
    goto N;
L:  r = 5;
    goto N;
M:  r = 7;
N:
    return r + (labs[0] != labs[1]);
}
int main(void) { volatile int c = 0; printf("%d\n", f(c)); c = 1; printf("%d\n", f(c)); return 0; }
```

gcc -O2, clang -O2 and tcc -O0: `4`, `6`. tcc -O1, -O2, -Os: `3`, `5`. `TCC_DISABLE_PASS=dce` -O1 is right (found by
bisecting every gated pass). After `dce` the block of `M` (`V0 <-- #7`) is a NOP; the `if` becomes `ite eq; moveq r0,#3;
movne r0,#5`, and the symbols `L` and `M` both end up at 0x21 of `f`.

## Root cause

Not traced to a line. `dce` treats a block that no jump reaches as dead although its label's address is taken (the
label is a possible `goto *` target and its address is a value of the program); with the block gone, the label is placed
at the next live instruction, which the other label also got.

Missing condition: **an address-taken label keeps an address of its own** (its block is not deleted, or two labels are
never placed on one address).

The labels are never jumped to here, so the code that runs is right; only the comparison differs. Whether that matters
is a question of GNU C semantics (no computed goto in `f`, so `M` is unreachable); gcc keeps such "forced" labels apart.

## Regression lock

None.

## Likely fix

Not tried. In `dce`, keep a block that starts at an address-taken label (`is_jump_target` with a label-address use),
or give each such label a distinct position (a NOP-sized pad) when its block is removed.

**Fix complexity:** S
