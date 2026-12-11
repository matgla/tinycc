# The linear scan shares a loop phi's register with its update although a call argument still reads the old value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of ra_coalesce_graph; the wrong code is NOT from that function: TCC_NO_COALESCE=1 changes nothing) · **Reported by:** claude-sonnet-5-5

## Summary
The linear scan's loop-carried-phi register sharing (ra_safe_loop_phi_coalesce, used from regalloc_scan.c for INT intervals)
does not see the deferred read of a FUNCPARAMVAL source at its CALL. A loop update `T8 = T3 + 2` that sits between
`PARAM0 T3` and the CALL of that parameter gets T3's register, so the argument is read after the overwrite.

## Reproducer
Program (judged "hit": clang ASan/UBSan, clang -O2, gcc -O2 and tcc -O0 agree): /home/mateusz/.cache/tinycc-review/batch2/ra_coalesce_graph/out/b3.c

```c
#include <stdio.h>
__attribute__((noinline)) int h(int a, int b) { return a * 31 + b; }
__attribute__((noinline)) int f(int n) {
  int i = 0, s = 0;
  for (; i < n; ) {
    int old = i;
    s += h(old, (i = i + 2, i * 3));
  }
  return s + i;
}
int main(void) { printf("%d %d %d\n", f(5), f(0), f(8)); return 0; }
```
Output: want `228 0 440`; tcc -O0 `228 0 440`; -O1, -O2, -Os all `414 0 688`.
TCC_IR_EXEC=200: `irexec: b3.c:f: after regalloc: input 2: event 0, call h: argument 0 is 0x2, was 0x0`.
IR before the scan (-O1, last ra pass):
```
0007: PARAM0[call_0] T3
0008: T8 <-- T3 ADD #2
0009: T0 <-- T8 MUL #3
0010: PARAM1[call_0] T0
0011: CALL h --> T1
0012: T9 <-- T4 ADD T1
0013: T4 <-- T9 [ASSIGN]
0014: T3 <-- T8 [ASSIGN]
0015: JMP to 4
```

## Root cause
source/ir/regalloc_scan.c: ra_safe_loop_phi_coalesce (lines ~79-196, the scan over `def_pos+1 .. partner_end`). It accepts
cur = T8 (def at 8 reads partner T3, back copy `T3 <- T8` at 14, no other textual read of T3 after 8). The read of T3 by
`PARAM0 T3` happens at the CALL (11), which is after the def, but it is not a textual operand of any instruction in the
range. Missing condition: no FUNCPARAMVAL whose source is the partner may be deferred to a CALL inside (def_pos, partner_end].
ra_build_intervals and ra_coalesce_graph both model this read (the graph code has RA_CO_FOR_CALL_PARAM_USES).

## Regression lock
None. The program above as an IR/run test.

## Likely fix
In ra_safe_loop_phi_coalesce, when the instruction at j is a FUNCCALLVOID/FUNCCALLVAL, walk its deferred FUNCPARAMVAL
sources (same cid matching as ra_coalesce_graph) and return 0 if one is partner_vreg (or cur_vreg before its def).

**Fix complexity:** S

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output.
