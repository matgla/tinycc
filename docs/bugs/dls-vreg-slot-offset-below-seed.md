# dead_local_slot_elim: a pointer derived by `&a[3] - k` is taken to reach only bytes from the seed up; the store of a[2] before `memcpy(dst, q, 8)` is deleted

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of tcc_ir_opt_dead_local_slot_elim) · **Reported by:** claude-sonnet-5-5

## Summary
`vreg_slot[V]` is the offset of the first `Addr[StackLoc]` that V was derived from; ADD/SUB with a non-constant keep that
offset (lines 363-366, 388-399). For the bounded memcpy/memmove source the read is recorded as `[slot, slot + 2^28)`
(line 929-930), so bytes below the seed are not read. With a negative delta (`p - k`, `p + k` with k = -1) the callee reads them.

## Reproducer
`out/a2.c` (judge: hit; O1/O2/Os print `-2147482092 4`, expected `3 4`); `out/b3.c` is the `p + k` form:
```c
__attribute__((noinline)) int f(int k, int *dst)
{
  int a[8];
  a[0] = 1; a[1] = 2; a[2] = 3; a[3] = 4; a[4] = 5; a[5] = 6; a[6] = 7; a[7] = 8;
  int *p = &a[3];
  int *q = p - k;          /* k == 1: &a[2] */
  memcpy(dst, q, 8);       /* reads a[2], a[3] */
  return 0;
}
```
IR: stores at StackLoc[-36], [-32], [-28] become NOP in dead_local_slot (only this pass changes them); [-28] is a[2].
The same offset is used by the vreg memset block (line 1246, `off + width > slot`): a memset through `&a[3] - k` is
deleted when only a[2] is read afterwards. I could not isolate that one: known_bits (see below) already forwards the stored
value over the memset (out/b2.c, out/a1.c).

## Root cause
dead_local_slot.c: tcc_ir_opt_dead_local_slot_elim, lines 388-399 and 929-930 (also 1246).
Missing condition: a derived pointer's lowest reachable byte is the start of the object, not the seed's offset.

## Regression lock
none.

## Likely fix
Record the read from the start of the frame object (tcc_ir_frame_object_at) or from the lowest ts offset that the vreg could
reach; same for the vreg write-call block.

**Fix complexity:** S
