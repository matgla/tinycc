# A store shared onto a neighbour's base writes into a static that was dropped as unreferenced

**Status:** open · **Severity:** correctness (miscompile, plain C, memory corruption) · **Found:** 2026-12-07 (review of `thumb_emit_data_processing_mop64`; the fault is elsewhere) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`global_base_share` rewrites `Y = v` into `STORE_INDEXED &X + off`. No relocation names `Y` any more, so
`gc_unreferenced_statics` (`-fdrop-unused-statics`, on at -O1) erases `Y`'s bytes and tombstones its symbol. The next
static slides into `Y`'s place, or `X + off` points past the section. The store then overwrites an unrelated object.

## Reproducer

```c
#include <stdio.h>
static long long X, Y, W;
__attribute__((noinline)) void f(long long a) { X = a; Y = a + 1; }
__attribute__((noinline)) long long g(void) { return X; }
__attribute__((noinline)) void set_w(long long v) { W = v; }
__attribute__((noinline)) long long get_w(void) { return W; }
int main(void)
{
  set_w(100);
  f(7);
  printf("%lld\n", g());
  printf("%lld\n", get_w());
  return 0;
}
```

| level | output |
|---|---|
| host, -O0 | `7 100` |
| -O1, -O2, -Os | `7 8` |

At -O1 `Y` is `*ABS*`, size 0, and `W` sits at `X + 8`. With `-fno-drop-unused-statics`, `Y` is at 8 and `W` at 16.
With `TCC_DISABLE_PASS=global_base_share`, the dead store to `Y` is removed and nothing is written through `X + 8`.

A second program (`out/s3.c`: both globals are read in the same function and forwarded) prints the right text but exits
with status 1 at -O1/-O2/-Os: `X + 8` lies past the 8-byte `.bss`.
`out/c.c` and `out/c2.c` (they contain the same `s3`) exit with status 1 the same way. All four programs are right at
-O1 with either `-fno-drop-unused-statics` or `TCC_DISABLE_PASS=global_base_share` (verified on QEMU).

## Root cause

Pass: global_base_share (the fault shows only together with `-fdrop-unused-statics`, `gc_unreferenced_statics`).

`source/opt/flat/memory/global_base_share.c: tcc_ir_opt_global_base_share` removes the only reference to the
neighbour's symbol. `source/frontend/gen/inline/emit.c: gc_unreferenced_statics` (line 1238) takes relocations as the
only edges, so it cannot see the `&X + off` access.

Missing condition: a static addressed as another symbol plus an offset must stay allocated, at that offset from it.

## Regression lock

none

## Likely fix

In `gbs_get_store_symref`, when `opt_drop_unused_statics` is on, refuse a local-binding symbol that differs from the
anchor (and a local anchor with a different neighbour, since erasing between them changes the distance). The other
option is to record the neighbours as GC edges and keep their spacing.

**Fix complexity:** S
