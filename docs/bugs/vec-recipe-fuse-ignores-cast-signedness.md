# Vector recipe fusion ignores a signedness-changing vector cast: `(UV)(a + b) >> 1` shifts arithmetically

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-09 (Sonnet review of `vec_recipe_lookup`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`gen_op_vector` records a recipe for `a + b` (int vector). A vector cast `(UV)` to an unsigned vector of the same
size and count keeps the same temp-slot SValue. When the cast result is an operand of the next vector op,
`vec_recipe_lookup` matches it (it compares only the slot, element count and size) and the elements are recomputed
inline by `vec_emit_node_elem`, which types each element as the producer's `res_elem_type` (signed int). The
consumer's scalar `gen_op` then sees a signed element: `>>` becomes an arithmetic shift, and `/`, `%` and `<`
become signed whenever the other operand does not make the usual arithmetic conversion unsigned (a plain int
scalar, or a second fused int recipe). With an unsigned-vector non-fused other operand (`(UV)(a+b) / d`, `< d` in
p1.c) the conversion hides it.

## Reproducer
`out/p2.c` (named temporary vs. direct cast):
```c
#include <stdio.h>
typedef int V __attribute__((vector_size(16)));
typedef unsigned UV __attribute__((vector_size(16)));
__attribute__((noinline)) UV f(V a, V b) { UV u = (UV)(a + b); return u >> 1; }
__attribute__((noinline)) UV f2(V a, V b) { return (UV)(a + b) >> 1; }
int main(void)
{
  V a = {-8, -100, 7, 1}, b = {-2, -3, 5, 1};
  UV r = f(a, b);
  UV s = f2(a, b);
  for (int i = 0; i < 4; i++) { printf("%u\n", r[i]); printf("%u\n", s[i]); }
  return 0;
}
```
| | f2 output (f is right everywhere) |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | 2147483643 2147483596 6 1 |
| tcc -O0, -O1, -O2, -Os | 4294967291 4294967244 6 1 |

`out/p3.c`: `(UV)(a + b) / 3`, `(UV)(a + b) % 5`, `(V)((UV)(a + b) < (UV)(c - b))`, element 0 (a+b = -10, c-b = 6):
hosts 1431655762, 1, 0; tcc at every level 4294967293, 0, -1 (signed division, remainder and compare).
`out/p1.c` also differs only in its `>>` lines (its `/ d` and `< d` take an unsigned vector `d`, correct).

## Root cause
Pass: none (front end, gen_op_vector element-major fusion). `source/frontend/gen/op/vector.c`: `vec_recipe_lookup`
(452-475) matches on r/vr/loc, elem_count and elem_size only; the caller (gen_op_vector, around line 726-731) checks
only the consumer's type with `vec_recipe_elem_type_ok`, never against the recipe's `res_elem_type`.
`vec_emit_node_elem` line 530 then sets `vtop->type = res_elem_type` before the consumer's `gen_op(op)`. That the
named-temporary form (no fusion: the value goes through a declared variable) is right everywhere supports this;
the cause is read from the code, not shown by a disabling switch (the fusion has none).

Missing condition: a recipe may be fused only when the consumer's element type has the same signedness (and
float-ness) as the recipe's res_elem_type.

## Regression lock
none

## Likely fix
In `vec_recipe_lookup` (pass the consumer's elem type in) skip the recipe when
`((elem_type.t ^ r->res_elem_type.t) & (VT_UNSIGNED | VT_BTYPE))` is nonzero; or retype the recomputed element to
the consumer's element type after `vec_emit_node_elem`.

**Fix complexity:** S
