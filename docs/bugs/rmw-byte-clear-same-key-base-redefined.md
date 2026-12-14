# rmw_byte_clear joins clears of two different addresses when the base is reassigned between their ADDs

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `rmw_byte_clear_runs`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The run is keyed on (base vreg, offset) taken from each address temp's ADD. The base vreg may be assigned
between the two ADDs, so equal keys name different words. The clears are then merged into one byte store.

## Reproducer
```c
#include <stdio.h>
unsigned x[4] = {0x111111ffu, 0x222222ffu, 0x333333ffu, 0x444444ffu};
__attribute__((noinline)) void f(unsigned *p, int k)
{
  unsigned *a = p + 1;
  p += k;
  unsigned *b = p + 1;
  *a &= ~0x0fu;
  *b &= ~0xf0u;
}
int main(void)
{
  f(x, 2);
  printf("%08x %08x %08x %08x\n", x[0], x[1], x[2], x[3]);
  return 0;
}
```
| build | output |
|---|---|
| gcc, clang, tcc -O0 | `111111ff 222222f0 333333ff 4444440f` |
| tcc -O1, -O2, -Os | `111111ff 222222ff 333333ff 44444400` |
| tcc -O1 with `TCC_DISABLE_PASS=ssa:rmw_byte_clear` | `111111ff 222222f0 333333ff 4444440f` |

Judge verdict `hit` for both programs (`irexec` names `ssa:rmw_byte_clear`); twoadd.c at -O2 with the pass
disabled is right too.

Programs: `out/glob.c`, and `out/twoadd.c` (`p = q` between the ADDs).

IR after `ssa:rmw_byte_clear` for twoadd.c: both ADDs and the first store are gone, leaving
`P0 <-- P1; P0 <-- #0 STORE_INDEXED #4`.

## Root cause
Pass `ssa:rmw_byte_clear`, `source/opt/flat/memory/rmw_byte_clear.c`: `rmw_byte_clear_resolve_addr`
(lines 98-99) returns the ADD's base vreg without checking it is unchanged up to the store, and
`rmw_byte_clear_same_addr` (line 105, used at line 302 of `rmw_byte_clear_runs`) compares only that vreg and
the offset.

Missing condition: the base vreg must not be defined between either ADD and the last store of the run.

The STORE_INDEXED rewrite (lines 334-353) also re-reads the base at the store's position, so it needs the
same condition (from reading the code; no separate program).

## Regression lock
none

## Likely fix
In `rmw_byte_clear_resolve_addr` and `rmw_byte_clear_find_foldable_add`, give up on the ADD (keep the key as
the address temp, do not fold) if any instruction between `def_idx` and `before_idx` defines the base vreg.

**Fix complexity:** S
