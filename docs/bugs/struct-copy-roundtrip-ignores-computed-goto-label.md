# struct_copy_roundtrip_elim removes `B = A; L: A = B` although `goto *p` enters at L

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_struct_copy_roundtrip_elim`) · **Reported by:** claude-sonnet-5-5

## Summary
The pass removes `memcpy(B, A, n); memcpy(A, B, n)` only if C2 is reached from C1 in straight line.  It checks that by looking for
`is_jump_target` on C2 (line 345) and on every op between (line 333).  A label whose address is taken (`&&L`) and that only
`goto *p` reaches is never marked `is_jump_target`: `tcc_ir_opt_compact_nops` re-derives the flag from JUMP, JUMPIF, switch tables
and asm-goto labels only.  A computed goto that enters at L skips C1, runs C2 with the snapshot B took earlier, and restores A to
its old value.  The pair is gone, so A keeps what was written since.  Wrong code at -O1, -O2 and -Os.  Not in README.md: the
computed-goto reports there name other passes (`entry_store`, `byte_store_merge`, `alloca_load_fwd`, `known_bits`, `licm`, ...).

## Reproducer
Program: `~/.cache/tinycc-review/son55/struct_copy_roundtrip_elim__tcc_ir_opt_struct_copy_roundtrip_elim/out/p10.c`
(`out/p11.c`: the same with `acc += n;` between the label and C2.)
```c
#include <stdio.h>
#include <string.h>
struct S { int x[24]; };
__attribute__((noinline)) int f(int v, int n)
{
  struct S b, a;
  int acc = 0, k = 0;
  void *tab[2];
  tab[0] = &&L;
  tab[1] = &&E;
  for (int i = 0; i < 24; i++) a.x[i] = v + i;
  memcpy(&b, &a, sizeof a);
L:
  memcpy(&a, &b, sizeof a);
  acc += a.x[2] * 10;
  a.x[2] += 100;
  if (k < n) { k++; goto *tab[0]; }
E:
  return acc;
}
int main(void)
{
  printf("%d\n", f(5, 2));
  return 0;
}
```
Each pass through L restores `a` from `b`, so `a.x[2]` is 7 every time and the result is 3 * 70.

| level | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2, tcc -O0 | `210` |
| tcc -O1, -O2, -Os | `3210` (70 + 1070 + 2070) |

`./judge out/p10.c` and `out/p11.c` both say `hit`.  With `-fno-redundant-store-elim` the two calls stay.  The pair is removed by
the first call of the pass (`source/opt/function_pipeline.c:148`).

## Root cause
`source/opt/flat/memory/struct_copy_roundtrip_elim.c`, `tcc_ir_opt_struct_copy_roundtrip_elim`: lines 331-337 and 345 test
`is_jump_target` only.  In the IR the label is the `T7 <-- Addr[StackLoc[-200]]` that begins C2's marshalling; it carries no flag,
and an `IJMP StackLoc[-212]` at the end is the only way in.  Missing condition: C2 (and every op in between) is entered only from C1;
a function with `ir->func_has_label_addr` has entries the flag does not show.  The scan stops at an IJUMP between the copies, but
not at one elsewhere in the function.

## Likely fix
Return early from the pass when `ir->func_has_label_addr` is set (as `switch_head.c:126` and `sum_idiom.c:425` do), or have
`tcc_ir_opt_compact_nops` keep `is_jump_target` on the instructions `&&label` resolves to (the fix that covers every pass that
trusts the flag).

**Fix complexity:** S
