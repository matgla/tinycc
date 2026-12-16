# Two `(_Complex long long)` constants in one expression are built in the same temporary slot

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `gen_opic`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, cause)

## Summary
A constant cast to `_Complex long long` does not fit the 64-bit CValue, so `gen_cast` materialises it in a 16-byte
temporary from `get_temp_local_var`, but pushes the result with `vr = -1`. `get_temp_local_var` marks a slot busy only
when a vstack entry carries its temp vreg, so the next such cast in the same expression gets the same slot and
overwrites the first operand. Both operands then read the second value.

## Reproducer
```c
#include <stdio.h>
int main(void){
  _Complex long long c = (_Complex long long)(3 + 4i) + (_Complex long long)(5 + 6i);
  printf("add %lld %lld\n", __real__ c, __imag__ c);
  printf("eq %d\n", (_Complex long long)(3 + 4i) == (_Complex long long)(3 + 5i));
  return 0;
}
```
(the first two lines of `out/d.c`; `out/k.c` is the `eq` line alone)

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `add 8 10` / `eq 0` |
| tcc -O0 | `add 10 12` / `eq 1` |
| tcc -O1, -O2, -Os | `add 5 6` / `eq 1` |

IR before optimizations of `out/k.c` (both constants stored to StackLoc[-16]):
```
0001: StackLoc[-16] <-- #3 [STORE]
0002: StackLoc[-8] <-- #4 [STORE]
0003: StackLoc[-16] <-- #3 [STORE]
0004: StackLoc[-8] <-- #5 [STORE]
0005: CMP StackLoc[-16],StackLoc[-16]
```
`out/a.c`: `(_Complex long long)(3+4i) * (_Complex long long)(5-6i)` prints `-11 132` at -O0 (hosts `39 2`; the real
part is that of (5-6i)^2).

## Root cause
Pass: none (front end).
source/frontend/gen/type/cast.c:735 and :776 take the slot with `get_temp_local_var(16, 8, &mat_vr)` and then push
the stores and the result with `vr = -1` (cast.c:745, 759, 789, 801). `get_temp_local_var`
(source/frontend/gen/value/load.c) marks a slot used only for vstack entries with `VR_IS_TEMP_LOCAL(p->vr)`.
Missing condition: the materialised constant must carry `mat_vr` (or be pinned) while it is on the vstack.
Not `gen_opic`'s own fold: the operands are no longer constants when the operator runs. The -O1 outputs differ from
-O0 because the optimizer sees the vreg-less slot differently (not traced). `out/d.c`'s `widen` line
(`(_Complex int)(_Complex short)(-1 - 2i)`) is right at -O0 but `3 -2` at -O1 and up; whether it is the same cause
was not checked.

## Regression lock
none

## Likely fix
Set `dst.vr`/`result.vr`/`res.vr` to `mat_vr` at cast.c:745, 759, 789, 801.

**Fix complexity:** S

## Second way

`~(_Complex long long)(-3 + 4i)`, one cast and a unary `~`, is not conjugated at -O1, -O2 and -Os.

**Found:** 2026-12-16 (Sonnet review of `gen_complex_negate_parts`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

```c
#include <stdio.h>
int main(void)
{
  long long _Complex r = ~(long long _Complex)(-3 + 4i);
  printf("%lld %lld\n", __real__ r, __imag__ r);
  return 0;
}
```

| | output |
|---|---|
| hosts, tcc -O0 | `-3 -4` |
| tcc -O1, -O2, -Os | `-3 4` |

`gen_cast` pushes the materialised constant with `vr = -1`, so `gen_complex_negate_parts`
(source/frontend/gen/op/complex.c:750) gets the same slot for its result and conjugates in place: the -O0 disassembly
loads the operand's imaginary part from `[sp, #32]` and stores the negated value to `[sp, #32]`. The slot then has two
names (an offset for the operand, a temp vreg for the result). At -O1 `TCC_DISABLE_PASS=sl_forward` gives `-3 -4`
(`esp_cleanup`, `ssa:sccp` and `sccp` disabled do not).
