# tcc_ir_opt_copy_source_load_fwd forwards a local copy's read to the source global at a label that only an `asm goto` reaches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (reviewing the card of `tcc_ir_opt_copy_source_load_fwd`) · **Reported by:** MiniMax-M4

## Summary

The pass proves that the region between a copy and a read of it is a single forward path by recording, per instruction,
the lowest and highest index that jumps to it. It records `JUMP` and `JUMPIF` only. A label that an `asm goto` reaches
has no recorded predecessor, so the region is taken to be entered only by falling out of the copy — although the asm
statement can jump into it and skip the copy.

## Reproducer

`out/j1_asm_goto_real.c`:

```c
#include <stdio.h>
struct S { int i; int j; };
struct S G = {5, 6};
__attribute__((noinline)) int f(int c) {
  struct S x;
  int t;
  x.i = 0;
#if defined(__TINYC__)
  if (c) __asm__ goto("b %l[lab]" : : : : lab);
#else
  if (c) __asm__ goto("jmp %l[lab]" : : : : lab);
#endif
  x = G;
lab:
  t = G.i;
  if (x.i != t) return 1;
  return 0;
}
int main(void) { printf("%d %d\n", f(0), f(1)); return 0; }
```

clang (with ASan and UBSan), clang -O2, gcc -O2 and tcc -O0 print `0 1`.
tcc -O1, -O2 and -Os print `0 0`.

With `TCC_DISABLE_PASS=copy_source_load_fwd` the program prints `0 1` at every level.

```
0003: VReg? <-- #0                           the asm goto; no edge to 9 in the flat IR
0006: StackLoc[-12] <-- T1 [STORE]           the copy of G.i
0009: CMP StackLoc[-12],V0                  was: CMP GlobalSym(G)***DEREF***,V0
```

## Root cause

`source/opt/flat/memory/copy_source_load_fwd.c`, `tcc_ir_opt_copy_source_load_fwd`: the scan at lines 691-711 builds
`tgt_min`/`tgt_max` from `TCCIR_OP_JUMP` and `TCCIR_OP_JUMPIF` only, and the whole-function bail at 690-717 covers
`TCCIR_OP_IJUMP` and `TCCIR_OP_SWITCH_TABLE` but not an inline asm that carries goto labels. The flat IR keeps no
control-flow edge for the asm goto (the statement is one op), so the join test at line 926 sees `tgt_min[j] == INT_MAX`
for the label and lets the region through.

Missing condition: a label that an `asm goto` can reach must count as an entry into the region, or the pass must give up
for a function that contains one.

## Regression lock

None.

## Likely fix

In the scan at 691-711, also set `has_ijump` for an inline asm that can jump (conservatively: for any
`TCCIR_OP_INLINE_ASM`), so the pass bails for the whole function as it already does for `IJUMP` and `SWITCH_TABLE`.
Not verified whether the flat IR can tell an asm goto from a plain asm statement; if it cannot, the conservative form is
the only cheap correct one.

**Fix complexity:** S
