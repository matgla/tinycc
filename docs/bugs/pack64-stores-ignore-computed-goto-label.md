# pack64_from_stack_stores forwards two word stores over a label that only `goto *p` reaches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (second reading of `tcc_ir_opt_pack64_from_stack_stores`) · **Reported by:** claude-opus-5-5

## Summary
A 64-bit load of a frame slot behind such a label gets the halves stored on the path that falls into the label. -O1, -O2, -Os, computed goto.

## Reproducer
```c
#include <stdio.h>
#include <stdint.h>
typedef union { struct { uint32_t lo, hi; } s; uint64_t ll; } U;
__attribute__((noinline)) uint64_t f(uint32_t a, uint32_t b, int i) {
  static void *t[] = { &&A, &&B };
  U u = { .s = { 7, 8 } };
  goto *t[i];
A:
  u = (U){ .s = { a, b } };
B:
  return u.ll;
}
int main(void) {
  printf("%llx\n", (unsigned long long)f(5, 2, 0));
  printf("%llx\n", (unsigned long long)f(5, 2, 1));
  return 0;
}
```

Hosts and tcc -O0: `200000005 800000007`; tcc -O1, -O2, -Os: `200000005 200000005`. Right with
`TCC_DISABLE_PASS=pack64_from_stack_stores`; `TCC_DISABLE_PASS=sl_forward` changes nothing, so it is not
the flat `sl_forward`, since retired.

## Root cause
`source/opt/flat/fusion/pack64.c`, `tcc_ir_opt_pack64_from_stack_stores`, lines 143 and 156 take `is_jump_target` for "another path joins
here". A label whose address is taken is not marked (`source/frontend/gen/stmt/block.c:1546` marks only labels of `asm goto`).

Missing condition: **no label whose address is taken lies between the stores and the load, the load included**.

## Regression lock
None.

## Likely fix
Return 0 when `ir->func_has_label_addr` is set (or the function has an IJUMP), as sl_forward's later stages do.

**Fix complexity:** S
