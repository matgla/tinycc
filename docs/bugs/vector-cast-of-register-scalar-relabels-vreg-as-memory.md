# (vector)scalar of a 64-bit value held in a vreg relabels the vreg as a vector lvalue and reads the wrong half

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `gen_cast_vector`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`gen_cast_vector` takes the "already an lvalue, relabel" shortcut (cast.c:196) for any `VT_LVAL` scalar of the
vector's size. A `long long` parameter or local that lives in a vreg has no memory image; relabelled as a vector
lvalue, its elements are read by address arithmetic on the vreg itself (`P0 ADD #4` then a load through it), so
the high half (or any element past the first word) is read from a garbage address. Every level.

## Reproducer

`out/vec_ret.c` (also `out/vec_g.c` function `kl`, `out/vec_h.c`, `out/vc1.c` `k2`/`k4`):

```c
#include <stdio.h>
typedef int v2si __attribute__((vector_size(8)));
__attribute__((noinline)) v2si k2(long long x){ return (v2si)x; }
int main(void){
  v2si r=k2(0x0000000700000003LL);
  printf("%d %d\n",r[0],r[1]);
  return 0;}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `3 7` |
| tcc -O0 | `3 210192` |
| tcc -O1, -O2, -Os | `3 204048` |

Judge verdict `o0`; every level run on QEMU through `tcc_run`. `out/vec_g.c`: hosts `37 37 27`, tcc every level
`37 37 22` (a global or pointer-loaded scalar is right; the vreg local `y = x + 1` is wrong).

## Root cause

Pass: none (front end, every level). `source/frontend/gen/type/cast.c: gen_cast_vector`, line 196:
`if ((vtop->r & VT_LVAL) && src_size == dst_size)` relabels the type without checking that the lvalue has an
address. IR at -O0 for `v2si r = (v2si)x; return r[1];` (x a parameter):

```
0000: T0 <-- P0 [LOAD]
0001: T1 <-- P0 ADD #4
0002: T2 <-- T1***DEREF*** [LOAD]
```

the parameter's value is used as the address of the vector's second word. (That the relabel at 196 is the path
taken is an inference from the IR: it is the only scalar-to-vector path that keeps the source lvalue.)

Missing condition: the source lvalue must have a memory image (not a register-allocated vreg / register
parameter) before it is relabelled as a vector lvalue.

## Regression lock

none

## Likely fix

Take the shortcut only for an lvalue with a real address (global, pointer deref, or a local with `vr == -1` /
address taken); otherwise fall through to the temp-slot store at 202-221.

**Fix complexity:** S
