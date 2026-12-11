# invariant_global_load_hoist forgets the 17th stored global and reuses its value over the store

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_opt_invariant_global_load_hoist`) · **Reported by:** claude-sonnet-5-5

## Summary

A function stores to more than 16 different globals. A global stored after the first 16 is treated as never stored, so a
load after the store gets the value read before it.

## Reproducer

```c
#include <stdio.h>
int g0 = 0;
int g1 = 1;
int g2 = 2;
int g3 = 3;
int g4 = 4;
int g5 = 5;
int g6 = 6;
int g7 = 7;
int g8 = 8;
int g9 = 9;
int g10 = 10;
int g11 = 11;
int g12 = 12;
int g13 = 13;
int g14 = 14;
int g15 = 15;
int g16 = 16;
__attribute__((noinline)) int f(int k) {
  g0 = k;
  g1 = k;
  g2 = k;
  g3 = k;
  g4 = k;
  g5 = k;
  g6 = k;
  g7 = k;
  g8 = k;
  g9 = k;
  g10 = k;
  g11 = k;
  g12 = k;
  g13 = k;
  g14 = k;
  g15 = k;
  int a = g16;
  g16 = k + 100;
  int b = g16;
  return a * 1000 + b;
}
int main(void) { printf("%d\n", f(4)); return 0; }
```

clang with sanitizers and tcc -O0 print `16104`; tcc -O1, -O2 and -Os print `16016`.
`TCC_IR_EXEC=200`: `f: after ZZ_iglh: input 0: returns 0x1776, was 0x800017d4`.

```
0032: V0 <-- GlobalSym(g16)***DEREF*** [LOAD]
0034: GlobalSym(g16)***DEREF*** <-- T16 [STORE]
0035: V1 <-- V0 [ASSIGN]                  was: V1 <-- GlobalSym(g16)***DEREF*** [LOAD]
```

## Root cause

`source/opt/flat/memory/invariant_global_load_hoist.c`, `tcc_ir_opt_invariant_global_load_hoist`: `written_globals` holds
`IGLH_MAX_WRITTEN` (16) symbols and drops the rest (`num_written < IGLH_MAX_WRITTEN`). A direct global STORE does not set
`clobber[i]`, so that list is the only record of it.

Missing condition: when the list is full, every global not in it counts as written (or the store itself kills the entries).

The pass has no `tcc_ir_opt_pass_disabled` test, so `TCC_DISABLE_PASS` cannot switch it off; the pass was identified by
the dump (`ZZ_gslfwd` is right, `ZZ_iglh` is wrong).

## Regression lock

None.

## Likely fix

In the main walk, at a direct global STORE, drop the tracked entries of that symbol. This needs no list and no limit
(it also keeps reuse before the store).

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: In tcc_ir_opt_invariant_global_load_hoist (opt/flat/memory/invariant_global_load_hoist.c) a direct global STORE should drop that symbol's tracked entries instead of relying on the 16-entry written_globals list.)
