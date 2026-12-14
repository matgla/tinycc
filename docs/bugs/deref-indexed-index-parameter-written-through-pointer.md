# ssa:deref_indexed reads an address-taken parameter again after a store through its pointer

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (second reading of the card of `di_try`) · **Reported by:** claude-opus-5-5

## Summary

`off = i << 2`, then a store through a pointer to the parameter `i`, then `base + off` and its use. The pass replaces
`base + off` by `base LOAD_INDEXED i, #2`, which reads at the new `i`. Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
#define N __attribute__((noinline))
int a[16] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
N int *keep(int *p) { static int *volatile s; s = p; return s; }
N int f(char *b, int i, int v) { int *p = keep(&i); int off = i << 2; *p = v; int *q = (int *)(b + off); return v ^ *q; }
int main(void) { printf("%d\n", f((char *)a, 1, 5)); return 0; }
```

`f` gives `7` with clang (-O0, UBSan and ASan silent) and tcc -O0; `3` at -O1, -O2 and -Os; `7` at -O2 with
`TCC_DISABLE_PASS=ssa:deref_indexed`. `TCC_IR_EXEC=200` at -O2: `f: after ssa:deref_indexed: input 0: returns 0x8a, was 0x8683b9a1`.
(Run as the first function of a program with a second one, whose result is right.) `x86_64-tcc -B.` prints `7` at all levels (IR not read).

## Root cause

```
before                              after ssa:deref_indexed
0003: T6 <-- P1 SHL #2              0003: T6 <-- P1 SHL #2
0006: T5***DEREF*** <-- P2 [STORE]  0006: T5***DEREF*** <-- P2 [STORE]      writes P1
0007: T7 <-- P0 ADD T6              0007: T8 <-- P0 LOAD_INDEXED P1
0009: T4 <-- P2 XOR T7***DEREF***   0009: T4 <-- P2 XOR T8
```

`source/opt/ssa/memory/deref_indexed.c`, `di_try` (163) asks `di_holds`, and `di_redefined` (111) counts only a destination that
is the vreg itself. The store through `T5` is not one.

Missing condition: **the index is not a variable that a store or call between the SHL and the ADD can write through a pointer**.

The same program with a local `int x = i` in place of the parameter is right: the index was not taken there (the form with `T6`
was). Which operand flag refuses it was not checked.

## Regression lock

None.

## Likely fix

Take the shift form only when the index is a single-definition temp, or refuse an index whose address is taken (the live
interval's `addrtaken`). The first also closes `deref-indexed-loop-index-changed-after-add.md`, at the price of the scaled form
for plain parameters that are assigned nowhere; a test for "no other definition" would keep those.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: di_try in opt/ssa/memory/deref_indexed.c only needs an added condition that the index is single-definition or not address-taken.)
