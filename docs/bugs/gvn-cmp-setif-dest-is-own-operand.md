# ssa:gvn numbers `x = x < w` under the old x: the next `x < w` is taken for the new x

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `gvn_try_cmp_setif`) · **Reported by:** claude-sonnet-5-5

## Summary

An address-taken local `x` is assigned a comparison of itself, `x = x < w;`, and then compared again, `y = x < w;`. The CMP+SETIF pair
of the second compare is replaced by a copy of `x`: the pair is keyed on the *old* `x`, and the SETIF's result is `x` itself.
Wrong code at -O1, -O2 and -Os; -O0 and the hosts are right. Plain C.

## Reproducer

```c
#include <stdio.h>
int *volatile sinkp;
__attribute__((noinline)) int f(int v, int w) {
  int x = v;
  sinkp = &x;
  x = x < w;
  int y = x < w;
  int z = x < w;
  return x * 100 + y * 10 + z;
}
int main(void) {
  printf("%d\n", f(1, 5));
  printf("%d\n", f(9, 5));
  printf("%d\n", f(0, 1));
  return 0;
}
```

(`out/p5.c` in the review directory; the smaller `out/p3.c` calls `touch(&x)` instead of storing the address in a global.)

clang (-O0 with ASan and UBSan, -O2), gcc -O2 and tcc -O0: `111`, `11`, `100`. tcc -O1, -O2, -Os: `111`, `0`, `111`.
`TCC_IR_EXEC` names `ssa:gvn`.

## Root cause

`source/opt/ssa/scalar/gvn.c`, `gvn_try_cmp_setif`, block-local path (the operand `x` is a VAR: `gvn_src_class` 1). IR of `out/p3.c`
before and after the pass:

```
0004: CMP V0,#5                        0004: CMP V0,#5
0005: V0 <-- (cond=0x9c)               0005: V0 <-- (cond=0x9c)        entry: key (V0, #5, LT) -> result V0
0006: CMP V0,#5                        0006: NOP
0007: T3 <-- (cond=0x9c)               0007: T3 <-- V0 [ASSIGN]        matches the key, but this V0 is the result
```

`gvn_local_invalidate` runs at the top of the visit of the SETIF, before `gvn_try_cmp_setif` adds its entry, so the redefinition of
`V0` by this very SETIF kills nothing, and the entry that is added afterwards still names `V0` as a source. The `def_count > 1` guard
(931-933) does not fire: `ssa_opt_vinfo` is NULL for a VAR, so `dvi && dvi->def_count > 1` is false whatever the definitions are
(here a LOAD at 0000 and the SETIF at 0005). A non-address-taken `x` or `p` is renamed by SSA first and is right (`out/p1.c`,
`out/p2.c`).

Missing condition: the SETIF's dest must not be one of the vregs its CMP reads (the entry's key would describe a value that this instruction destroys), which the pass gets for free if the dest is required to be a single-definition TEMP.

## Regression lock

None.

## Likely fix

In `gvn_try_cmp_setif`, return 0 when `dest_vr` equals `irop_get_vreg(cmp_s1)` or `irop_get_vreg(cmp_s2)`; better the one test of
[gvn-cmp-setif-reuses-addrtaken-result.md](gvn-cmp-setif-reuses-addrtaken-result.md): require a TEMP dest.

**Fix complexity:** S
