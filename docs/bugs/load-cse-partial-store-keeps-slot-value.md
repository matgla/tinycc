# ssa:load_cse forwards a slot's old value over a byte store into the middle of it

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.c-torture/compile/pr48335-1.c` (f1, f2, f3).
Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  struct { float d; } u = {1.0f};
  *((char *)&u + 2) = x;         /* 0x3f800000 -> 0x3f000000: 0.5 */
  u.d *= 2.0f;
  return (int)(8 * u.d);
}
int main(void) { printf("%d\n", f(0)); return 0; }
```

8 at -O0 and in gcc, **16** at -O1 and -O2. Access through `char *` is allowed by C11 6.5p7.

## What happens

```
StackLoc[-8] <-- #1.0 [STORE]
T0 <-- Addr[StackLoc[-8]]
T0 <-- P0 STORE_INDEXED #2          byte store at slot+2
T3 <-- T2***DEREF*** FMUL #2.0      T2 = &slot: replaced by #1.0
```

`source/opt/ssa/memory/load_cse.c`, branch `store_dest_is_temp_indir` (near line 1863): the address resolves to slot+2.
When the stored value is neither a TEMP nor an immediate (here a PARAM), the branch calls
`sstore_remove_offset(st, eff_off)`, which drops only an entry at exactly `eff_off`. The 4-byte entry at slot+0 stays.
The `sstore_track_*` paths next to it call `sstore_invalidate_overlap()`, so a TEMP or a constant is handled.

## The condition that is missing

An entry `(slot, [elo, ehi))` survives a write `[lo, hi)` only when the two ranges are disjoint.

## Direction

Give `sstore_remove_offset()` the width of the write and drop every overlapping entry, the exact one included. Check its
other callers: the non-STORE slot write (`load-cse-slot-write-keeps-indexed-loads.md`) and the direct STACKOFF store.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: branch store_dest_is_temp_indir in opt/ssa/memory/load_cse.c only needs sstore_remove_offset to take a width and drop overlapping entries (or call sstore_invalidate_overlap there).)
