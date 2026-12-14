# sl_forward keeps a float/double slot entry valid over a store into its middle bytes

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `ra_dead_frame_store_elim`; the fault is in `sl_forward`, not in that function) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When a store starts above the first byte of an earlier store-table entry, `sl_forward` sizes the entry from its
`store_btype`, but the switch knows only INT16, INT32 and INT64. A FLOAT32 or FLOAT64 entry gets `entry_bytes = 0`,
so the `entry_bytes <= delta` test skips it and the entry stays valid. The later whole-width load of the float/double
is forwarded the value stored before the partial write. Union type punning of a float or double is valid C.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) double d(double a){ union{double d;unsigned w[2];}u; u.d=a; u.w[1]+=0x00100000u; return u.d; }
int main(void){ printf("%f\n",d(2.5)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `5.000000` |
| tcc -O0 | `5.000000` |
| tcc -O1, -O2, -Os | `2.500000` |
| tcc -O1, `TCC_DISABLE_PASS=sl_forward` | `5.000000` |

Float form (`out/b6.c`): `union{float f;unsigned char b[4];}u; u.f=a; u.b[3]^=0x80; return u.f;` with `f(1.0f)`:
hosts and -O0 `-1.000000`, -O1/-O2/-Os `1.000000`, right with `sl_forward` off. `out/b1.c` (sign flip of a double,
`u.w[1] ^= 0x80000000u`) and `out/a1.c` (one line of its output) are the same bug: judge `hit` (irexec names
`sl_forward`), and `a1.c` is right with `sl_forward` off. Runs on QEMU (mps2-an505, the judge's `tcc_run`).

## Root cause
Pass: `sl_forward` (shown by `TCC_DISABLE_PASS=sl_forward`).
- source/opt/flat/memory/sl_forward.c:3576-3592 (`tcc_ir_opt_sl_forward__timed`, the "store overlapping an entry
  below it" loop): `int entry_bytes = 0; switch (ce->store_btype)` sets 2/4/8 for INT16/INT32/INT64 only;
  `IROP_BTYPE_FLOAT32` (2) and `IROP_BTYPE_FLOAT64` (3) fall to `default`, and `if (entry_bytes <= delta) continue;`
  then keeps the entry. That the float entry is the one surviving is read from the source (the disabling run shows
  only that `sl_forward` is the pass).

Missing condition: an entry survives a store only when its whole byte range, whatever its type, is disjoint from the
written range; an entry of unknown width must be invalidated.

## Regression lock
none

## Likely fix
Size the entry with `ir_opt_store_btype_size_bytes` (or add FLOAT32 = 4, FLOAT64 = 8 to the switch) and invalidate on
an unknown width. Keep the constant merge below it for integer entries only.

**Fix complexity:** S
