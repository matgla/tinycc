# sret_nrvo builds an over-aligned local in the caller's buffer, which has only the return type's alignment

**Status:** closed (fixed 2026-12-23: `frame_record` sets `FRAME_OBJ_OVERALIGN` when `mask < -4`; `tcc_ir_opt_sret_nrvo` and `nrvo_merge` refuse over-aligned objects when `buf_align < 8`) · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_opt_sret_nrvo`) · **Reported by:** claude-sonnet-5-5

## Summary

A local declared `__attribute__((aligned(8)))` (or `_Alignas(8)`) whose type has alignment 4 and which is returned by value is turned into `*P0`.
The caller's result buffer is aligned only as the return type is (4), so `(uintptr_t)&r % 8` is no longer 0. C11 6.2.8 requires the
object to have the stated alignment. Wrong at -O1, -O2 and -Os.

## Reproducer

`out/nrvo_overaligned_local.c` (-O1 and up):

```c
struct S { int a, b; int pad[30]; };
struct W { int pre; struct S s; };
__attribute__((noinline)) struct S f(int k)
{
  struct S r __attribute__((aligned(8)));
  for (int i = 0; i < 30; i++) r.pad[i] = k + i;
  r.a = k;
  r.b = (int)((uintptr_t)&r % 8);
  return r;
}
/* run: struct W w; w.s = f(k); printf("%d\n", w.s.b); */
```

Output: `0` at -O0, in clang (ASan/UBSan clean), clang -O2 and gcc -O2; `4` at -O1, -O2, -Os. With `TCC_DISABLE_PASS=sret_nrvo` the result is `0`.
`TCC_NRVO_DBG=1`: `f: built in *P0, 1 objects`. (`_Alignas(16)` is not usable as a test: -O0 itself gives the frame slot only 8-byte alignment.)

## Root cause

`source/opt/flat/memory/sret_nrvo.c: tcc_ir_opt_sret_nrvo` (2184-2248): `buf_align` is taken from `func_vt` (2194) and compared with 4 only
for the memcpy4 and LDRD decisions (2385, 2479). Nothing compares the alignment the object was declared with to `buf_align`. The same holds for
objects added by `nrvo_merge` (2129).

Missing condition: the chosen object's required alignment must not exceed the alignment of the return type.

## Likely fix

Take the alignment of the frame object (or the declared alignment of the local) at the chosen `site_off` and every merged object; `NRVO_FAIL()` when it is
greater than `buf_align`. Needs the frame-object table to carry the alignment if it does not yet.

**Fix complexity:** M
