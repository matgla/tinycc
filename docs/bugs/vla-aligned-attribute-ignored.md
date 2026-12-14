# A VLA declared with `__attribute__((aligned(N)))`, N > 8, is only 8-byte aligned

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (Sonnet review of `gen_vla_alloc`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`long long big[k+1] __attribute__((aligned(16)));` (a VLA) is allocated with the alignment of its element type
(raised to 8), not the declared 16 or 32. `big` is only 8-byte aligned, so code that relies on the alignment
(the address masked with 15/31, SIMD-style or DMA buffers) is wrong. Wrong at every level, -O0 included.

## Reproducer
File out/a2.c (judge verdict: o0):
```c
#include <stdio.h>
#include <stddef.h>
__attribute__((noinline)) unsigned f(int k)
{
  long long big[k + 1] __attribute__((aligned(16)));
  big[k] = k;
  return (unsigned)(size_t)big & 15;
}
__attribute__((noinline)) unsigned g(int k)
{
  char c[k + 1];
  long long big[k + 1] __attribute__((aligned(32)));
  c[0] = 1;
  return ((unsigned)(size_t)big & 31) + c[0];
}
int main(void){
  for (int k = 1; k < 9; k++) printf("%u %u\n", f(k), g(k));
  return 0;}
```

| | output (8 lines) |
|---|---|
| gcc, clang | `0 1` on every line |
| tcc -O0 | `8 17`, `0 9`, `8 1`, `0 25`, `8 17`, `0 9`, `8 1`, `0 17` |
| tcc -O1, -O2, -Os | `0 17`, `8 9`, `0 1`, `8 25`, `0 17`, `8 9`, `0 1`, `8 17` |

Run on QEMU (mps2-an505, `tcc_run`). The pack's out/a1.c (function `v`, second output line 774 vs 726) is the
same bug. At -O1 the VLA_ALLOC sequence masks with `bic.w rX, rX, #7` for both the aligned(16) and the
aligned(32) array (objdump), i.e. the alignment operand reaching the backend is 8.

## Root cause
Pass: none (front end).
- source/frontend/gen/init/alloc.c:1143 `vpush_type_size(type, &a);` takes the alignment of the type only;
  alloc.c:1158 passes it to `tcc_ir_gen_vla_alloc(tcc_state->ir, &size_sv, a)` (and alloc.c:1163 to the legacy
  `gen_vla_alloc(type, a)`). `ad->a.aligned` (honoured for fixed-size locals at alloc.c:770-772) is never folded in.
- The backend obeys what it is given: arm-thumb-call.c:4188 `tcc_gen_machine_vla_mop` (VLA_ALLOC, raises to 8,
  BIC with `align - 1`) and the legacy arm-thumb-emit.c:985 `gen_vla_alloc` (same clamp at line 1004).

Missing condition: the alignment passed to VLA_ALLOC must be max(type alignment, the variable's declared `aligned` attribute).

## Regression lock
none

## Likely fix
In alloc.c after `vpush_type_size(type, &a)`: `if (ad->a.aligned) a = max(a, 1 << (ad->a.aligned - 1));` before
both alloc calls (same field as alloc.c:770-772).

**Fix complexity:** S
