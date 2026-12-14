# sl_forward resolves `*T` through the last LEA of a temp that two arms of a `?:` define

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of `tcc_ir_opt_sl_forward__timed`) · **Reported by:** claude-sonnet-5-5

## Summary
`lea_map` is built in a linear pre-scan, once per TEMP, from the LEA / ADD / ASSIGN that defines it. A VAR is entered only when it has one
definition (`var_def_count == 1`); a TEMP is not checked. `*(c ? &x[0] : &y[0]) = 9` lowers to `T1 <-- Addr[y]` and `T1 <-- T0 [ASSIGN]` (T0 = Addr[x]),
both defining T1. The pre-scan keeps the LEA of `y`; the store through T1 is tracked as a store to `y[0]` (and kills nothing of `x`), so
`y[0]` is read back as 9 and the old `x[0]` stays. Wrong code at -O1, -O2 and -Os.

## Reproducer
Program: `out/r_lea_multidef.c`
```c
#include <stdio.h>
__attribute__((noinline)) int m1(int c)
{
  int x[2], y[2];
  x[0] = 1; y[0] = 2; x[1] = 3; y[1] = 4;
  *(c ? &x[0] : &y[0]) = 9;
  return x[0] * 1000 + y[0] * 100 + x[1] * 10 + y[1];
}
int main(void) { printf("%d\n", m1(0)); printf("%d\n", m1(1)); return 0; }
```
-O0, clang, gcc: `1934`, `9234`. -O1, -O2, -Os: `1934`, **`9934`**. Pass `sl_forward`; `TCC_DISABLE_PASS=sl_forward` gives the right output.
IR before: `T1 <-- Addr[StackLoc[-24]]` (idx 8), `T1 <-- T0 [ASSIGN]` (idx 10), `T1***DEREF*** <-- #9 [STORE]` (idx 11); after:
`T3 <-- #9 MUL #100` (the read of `y[0]`).
Also the shape `p[1]` through `(c ? x : y)` read gave a wrong result in `out/q3.c` m4, but that one is wrong before sl_forward (see `out/r_m4.c`, not this pass).

## Root cause
`source/opt/flat/memory/sl_forward.c`, `tcc_ir_opt_sl_forward__timed`, pre-scan lines 1273-1279 (and the ADD cases 1327-1347, 1349-1413, the
ASSIGN case 1453-1489): the guard of a TEMP is `tmp_pos <= max_tmp` (line 1238), no count of definitions. The main scan then uses
`lea_map[dp].valid` at the STORE (line 3447) and the LOAD (line 2071) for every instruction, in any block. `fwd_tmp_defs` (line 1607) counts the
definitions of a TEMP already, later than the LEA map.
Missing condition: a TEMP enters `lea_map` only when it has exactly one definition (as a VAR does).

## Likely fix
Count the TEMP definitions before the pre-scan (move the `fwd_tmp_defs` loop up, or add `tmp_def_count`) and set `lea_map[...]` for a TEMP, in the LEA,
ADD and ASSIGN cases, only when its count is 1.

**Fix complexity:** S

## Found a second time, with another program

### sl_forward resolves a temp that holds either of two stack addresses to the last one only

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_opt_lea_rmw_fold`; not a bug of that function, its guard `k >= bb_end` rejects this shape) · **Reported by:** claude-sonnet-5-5

### Summary

`*(c ? &x[1] : &x[0]) = 77;` lowers to one TEMP defined twice: `T3 <-- Addr[StackLoc[-24]]` in one arm and `T3 <-- T2 [ASSIGN]`
(T2 = `Addr[StackLoc[-16]]`) in the other. sl_forward's LEA map (key: TEMP position) takes the single `Addr` def and treats every
`T3***DEREF***` store as a store into StackLoc[-24]. The following load of x[0] is forwarded as the constant 77. Wrong code at -O1, -O2, -Os.

### Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) long long g(long long a, long long b, int c){
  long long x[2]; x[0]=a; x[1]=b;
  *(c ? &x[1] : &x[0]) = 77;
  return x[0]*100+x[1];
}
int main(void){
  printf("%lld %lld\n", g(1,2,1), g(1,2,0));
  return 0;
}
```

Want `177 7702` (clang, gcc, tcc -O0). tcc -O1, -O2, -Os print `7777 7702`. Right with `TCC_DISABLE_PASS=sl_forward`.
Program: out/h2.c (out/h1.c has a compound-assignment and double variant, same fault).

IR after sl_forward: `T4 <-- #77 [ASSIGN]` replaces the load `T4 <-- StackLoc[-24]` of x[0].

### Root cause

source/opt/flat/memory/sl_forward.c, pre-scan of the LEA map (lines ~1452-1462, `TEMP <- Addr[StackLoc] [ASSIGN]`, also the LEA case ~1225):
`lea_map[dp]` is overwritten per definition; a TEMP with a second definition (`T3 <-- T2 [ASSIGN]` from a non-VAR TEMP source) is not
noticed, so the entry stays valid.

Missing condition: a TEMP is entered in the LEA map only if this is its single definition in the function.

### Likely fix

Count defs per TEMP position in the pre-scan; invalidate `lea_map[dp]` (and its addr-taken effect on deref resolution) when a TEMP has
more than one def, or when any def is not itself a mapped LEA.

**Fix complexity:** S
