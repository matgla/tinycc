# ssa:first_iter_exit evaluates an earlier CMP for a branch that reads a float compare's flags

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `fie_try_candidate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The scan for the exit test knows only `CMP` and `TEST_ZERO`. A later flag writer before the `JUMPIF` (the
flag-setting float compare call, seen in the dumps; by reading also `FCMP`) is skipped over, so the pass evaluates the older integer `CMP` with the float branch's
condition, deletes the loop, and NOPs that `CMP` although a `SETIF` in the kept header still reads it.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void f(float x) {
  int k, t = 0, c = 0;
  int *p = &k;
  *p = 0;
  while (t = (k == 0), x > 1.0f) { c++; x -= 1.0f; }
  printf("%d %d\n", t, c);
}
__attribute__((noinline)) void g(double x) {
  int k, t = 0, c = 0;
  int *p = &k;
  *p = 3;
  while (t = (k != 3), x > 1.0) { c++; x -= 1.0; }
  printf("%d %d\n", t, c);
}
int main(void) { f(4.5f); g(3.5); return 0; }
```
Expected (hosts, tcc -O0): `1 4` / `0 3`.
- Default float ABI, -O1/-O2/-Os: `0 0` / `0 0` (`out/e.c`).
- `-mfloat-abi=hard -mfpu=fpv5-sp-d16`, -O1/-O2/-Os: `0 0` / `1 0` (`out/f.c`).

With `TCC_DISABLE_PASS=ssa:first_iter_exit` the difference is gone.

IR of `g` before the pass (-O1, either float ABI): `0003: CMP V0,#3` / `0004: V1 <-- (cond=0x95)` / two PARAMs /
`0007: CALL GlobalSym(..) CALL #2` (the flag-setting compare of `x` with 1.0) / `0008: JMP to 16 if ">=S"`. After the
pass 0003 is a NOP, 0004 is kept and 0008 is an unconditional jump; `f` has the same shape with `CMP V0,#0`.

## Root cause
`source/opt/ssa/loop/first_iter_exit.c: fie_try_candidate`, lines 400-422: any op other than `NOP`/`CMP`/`TEST_ZERO`/
`JUMPIF` leaves `test_idx` unchanged. Line 444 then NOPs `test_idx` without looking for other readers of its flags.

Missing condition: `test_idx` is the last instruction that writes the flags the `JUMPIF` reads, and no other
instruction reads the flags of a deleted compare.

## Regression lock
None.

## Likely fix
Require `test_idx` to be the nearest non-NOP instruction before `jumpif_idx`.

**Fix complexity:** S
