# The linear scan shares a loop phi's register with its update although an exit block placed above the update still reads the old value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `ra_safe_loop_phi_coalesce`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
ra_safe_loop_phi_coalesce looks for reads of the partner only textually, in (def_pos, partner_end]. A branch after the
update can jump to a block above def_pos that reads the partner. The update has already overwritten the shared register.

## Reproducer
Program (judged "hit": hosts and tcc -O0 agree): /home/mateusz/.cache/tinycc-review/fsec/sonnet55/regalloc_scan__ra_safe_loop_phi_coalesce/out/d1.c;
out/e3.c of the same directory is a second one (old value read by a call argument in the exit block; hosts/-O0 `3240`, `32338`, -O1/-O2/-Os `3457`, `32431`).

```c
#include <stdio.h>
__attribute__((noinline)) int f(int x, int lim) {
  int s = 1, old, nw;
  goto top;
out:
  return old * 1000 + nw;
top:
  old = s;
  s = s * 3 + x;
  nw = s;
  if (s > lim) goto out;
  goto top;
}
int main(void) { printf("%d\n", f(1, 100)); printf("%d\n", f(3, 1000)); return 0; }
```

| compiler | output |
|---|---|
| hosts (clang/gcc) | `40121`, `607821` |
| tcc -O0 | `40121`, `607821` |
| tcc -O1 | `121121`, `1822821` |
| tcc -O2 | `121121`, `1822821` |
| tcc -Os | `121121`, `1822821` |

irexec blames `regalloc`. IR before the scan (-O1):
```
0000: T3 <-- #1 [ASSIGN]
0002: JMP to 8
0004: T1 <-- T3 MLA #1000 + T6     ; exit block, reads the old value T3
0005: RETURNVALUE T1
0008: T6 <-- T3 MLA #3 + P0
0010: CMP T6,P1
0011: JMP to 4  if ">S"
0012: T3 <-- T6 [ASSIGN]
0013: JMP to 8
```
Code: T3 and T6 are both r2 (`add.w r2, r2, r2, lsl #1; adds r2, r2, r0`, and the exit block does `mla r0, r2, r3, r2`).

## Root cause
Pass: none (register allocation, linear scan; no TCC_DISABLE_PASS or knob gates this coalescing).
source/ir/regalloc_scan.c: ra_safe_loop_phi_coalesce, the scan at line 139 (`def_pos + 1 .. partner_end`). It accepts
cur = T6, partner = T3. The JUMPIF at 11 leads to a read of T3 at 4, which the range does not contain.
That this function (and not ra_safe_exit_phi_coalesce, the other alternative of the `||` at lines 1799 / 2536-2537)
accepts the pair is an inference from reading the code: the exit variant rejects at once because cur's def (an MLA) is
not a copy `cur <- partner`. The IR after allocation shows the result (`R2(T6) <-- R2(T3) MLA #3 + R0(P0)` with the
exit block reading `R2(T3)` at 4); for e3.c the same with T2/T7 in R11.
Missing condition: no read of the partner may be reachable in the control flow from def_pos without first passing the
back-edge copy `partner <- cur`.

The same textual assumption is in the allow_escape check (lines 132-136); no float program showed it.
Different from deferred-param-loop-phi-coalesce.md (that one is a deferred FUNCPARAMVAL read at a CALL inside the
scanned range; here the read sits in a block textually above def_pos, reached through a branch).

## Regression lock
none

## Likely fix
Walk the successors from def_pos + 1, as ra_safe_exit_phi_coalesce does, stopping a path at the back-edge copy (or at a
redefinition of the partner). Return 0 if any visited instruction reads the partner, or on IJUMP / SWITCH_*.

**Fix complexity:** S
