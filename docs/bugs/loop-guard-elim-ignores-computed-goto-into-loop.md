# `ssa:loop_guard_elim` drops a loop guard although a computed goto enters the loop before it with another counter value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `seq_walk`) · **Reported by:** GLM-5.4 (found), Claude Opus 5.5 (judged, written up)

## Summary

`seq_walk` (`source/opt/flat/loop/seq_guard_elim.c`) follows a counter through two loops in a row. It takes the
first loop's exit value of `i` (here 7) as the value that reaches the second loop's guard `i < 12`, and NOPs that
guard because it holds at 7. That is only right when the first loop is entered only the way the walker came.
`seq_region_closed` (257-281) and `seq_stretch_private` (291-) check that only for edges that `seq_branch_target`
can see, which are JUMP and JUMPIF. A computed goto (`IJUMP`) outside the region, whose target label is inside the
first loop's body, is not seen. The loop then leaves with another value of `i`, and the second loop runs although
its guard is false.

## Reproducer

`-O1`, `-O2`, `-Os` wrong; `-O0` and the hosts right. Judged `hit` against `seq_walk` (2026-12-04).

```c
#include <stdio.h>
static void *lab[1];
__attribute__((noinline)) int k7(int c) {
  int i, s = 0;
  lab[0] = &&M;
  i = 0;
  if (i < 7) do { s += 1; M: i++; } while (i < 7);
  if (i < 12) do { s += 100; i++; } while (i < 12);
  if (c == 1) { c = 0; i = 20; goto *lab[0]; }
  return s * 100 + i;
}
int main(void) { printf("%d\n", k7(0)); printf("%d\n", k7(1)); return 0; }
```

| compiler | output |
| --- | --- |
| clang -O0 (ASan+UBSan), clang -O2, gcc -O2, tcc -O0 | `50712` `50721` |
| tcc -O1, -O2, -Os | `50712` `60722` |

`k7(1)`: the `goto *lab[0]` lands at `M` with `i = 20`. The first loop leaves with `i = 21`, the guard `i < 12` of
the second loop is false, so the source returns `507 * 100 + 21`. With the guard gone, the second loop runs once
more: `s += 100`, `i = 22`.

With `TCC_DISABLE_PASS=ssa:loop_guard_elim` the guard (`CMP V0,#12` / `JMP if ">=S"`) comes back. The IR
interpreter (`TCC_IR_EXEC`) does not name the pass (`"irexec": null`), because it does not follow the `IJMP`.

IR of `k7` before and after `ssa:loop_guard_elim`:

```
0002: V0 <-- #0 [ASSIGN]          0002: V0 <-- #0 [ASSIGN]
0003: CMP V0,#7                   0003: NOP
0004: JMP to 10  if ">=S"         0004: NOP
0005: V1 <-- V1 ADD #1            0005: V1 <-- V1 ADD #1
0006: T0 <-- V0 [ASSIGN]          0006: T0 <-- V0 [ASSIGN]          <- label M (target of the IJMP)
0007: V0 <-- T0 ADD #1            0007: V0 <-- T0 ADD #1
0008: CMP V0,#7                   0008: CMP V0,#7
0009: JMP to 5  if "<S"           0009: JMP to 5  if "<S"
0010: CMP V0,#12                  0010: NOP                         <- guard dropped: V0 assumed 7
0011: JMP to 17  if ">=S"         0011: NOP
   ...                               ...
0019: V0 <-- #20 [ASSIGN]         0019: V0 <-- #20 [ASSIGN]
0020: IJMP GlobalSym***DEREF***   0020: IJMP GlobalSym***DEREF***
```

`asm goto` out of the first loop onto the stretch before the next loop is the same gap (judged `hit` too):

```c
#include <stdio.h>
#ifdef __arm__
#define JUMP_TO(l) asm goto("b %l0" : : : : l)
#else
#define JUMP_TO(l) asm goto("jmp %l0" : : : : l)
#endif
__attribute__((noinline)) int g6_asmgoto(const signed char *v, int c) {
  int i, s = 0;
  for (i = 0; i < 3; i++) { if (c) JUMP_TO(L2); s += v[i]; }
L2:
  for (; i < 5; i += 4) s += v[i];
  if (i < 8) do { s += 1000; i++; } while (i < 8);
  return s * 100 + i;
}
int main(void) { signed char v[16]; int k; for (k = 0; k < 16; k++) v[k] = (signed char)k; printf("%d %d\n", g6_asmgoto(v, 0), g6_asmgoto(v, 1)); return 0; }
```

Hosts and tcc -O0 print `100608 408`, tcc -O1/-O2/-Os `100608 100409`: with `c = 1` the second loop starts at
`i = 0` (not 3), leaves with 8, and the dropped guard `i < 8` lets the last loop run once. Other shapes in the
review (`asm goto` into a loop body, a switch table into it) also lose the guard, but there the output happened to
stay right.

## Root cause

`seq_region_closed` rejects `IJUMP`, `SWITCH_TABLE` and `SWITCH_LOAD` only inside the region (line 263). Its scan
for entries from outside (the second loop) and `seq_stretch_private` both use `seq_branch_target`, which answers
only for JUMP and JUMPIF. An indirect jump outside the region, whose possible targets include the region, is not
checked.

## Regression lock

None.

**Missing condition:** no edge that is not a plain JUMP or JUMPIF (computed goto, `asm goto`, switch table) may
land in the loop region or in the stretch the walker carries the value across.

## Likely fix

In `seq_region_closed` (and `seq_stretch_private`): return 0 when the function has an `IJUMP`, `SWITCH_TABLE` /
`SWITCH_LOAD` or an inline asm with goto labels outside the region whose target may lie inside it. The simplest
form refuses the whole function when it has any of them, as `tcc_ir_cfg_flat_has_backedge` (`source/ir/cfg.c`)
does for `IJUMP`. A finer form treats every address-taken label and every switch-table target as an entry.

**Fix complexity:** S

## Second way: a switch table into the loop gives wrong output

Found 2026-12-09 (Sonnet review of the `seq_guard_elim` group, verified by claude-opus-5-5). The switch-table shape this
report called harmless gives wrong output too: `TCC_DISABLE_PASS=ssa:loop_guard_elim` at -O1 restores it.

```c
#include <stdio.h>
__attribute__((noinline)) int k(int c) {
  int i = 0, s = 0;
top:
  switch (c) {
  case 0:
    i = 0;
    if (i < 7)
      do {
        s += 1;
      case 3:
        i++;
      } while (i < 7);
    if (i < 12)
      do {
        s += 100;
        i++;
      } while (i < 12);
    if (c == 0) {
      c = 3;
      i = 20;
      goto top;
    }
    break;
  case 1: s += 11; break;
  case 2: s += 22; break;
  case 4: s += 44; break;
  case 5: s += 55; break;
  case 6: s += 66; break;
  default:
    break;
  }
  return s * 100 + i;
}
int main(void) {
  printf("%d\n", k(0));
  printf("%d\n", k(5));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang, tcc -O0 | `50721` / `5500` |
| tcc -O1, -O2, -Os | `60722` / `5500` |
