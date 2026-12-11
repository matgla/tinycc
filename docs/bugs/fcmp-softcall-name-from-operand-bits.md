# The soft-float compare helper is chosen from the second operand's bits, not from the relation

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_gen_f`) · **Reported by:** MiniMax-M4

## Summary

A floating-point comparison that the FPU cannot do inline is rewritten into a library call by
`ir_put_soft_call_fpu_if_needed()`, and the name of that library function is picked by
`tcc_get_abi_softcall_name()`, which reads the *relation* out of `src2->c.i`
(`source/backend/arch/arm/thumb/arm-thumb-call.c:5842-5843`: "Get comparison operation from src2.c.i
(stored during IR generation)").

IR generation never stores it. `tcc_ir_gen_f()` computes `cmp_op` (and mirrors the operands for
`>`/`>=`), records it in `vtop->cmp_op` and passes `&vtop[-1], &vtop[0]` unchanged to
`tcc_ir_put()` (`source/ir/gen/float.c:170`). So `src2->c.i` is whatever the *second operand*
carries: the bits of a floating constant, or the offset of a member/element inside a symbol. When
that value happens to be one of the eight comparison tokens, a *value-returning* helper
(`__aeabi_[fd]cmp{lt,le,gt,ge,eq}`, which return 0/1 in r0 and leave NZCV meaningless) is called
instead of the flag-setting `__aeabi_c[df]cmple`. The result of an FCMP is consumed as `VT_CMP`,
i.e. by reading the flags, so the relation is answered from garbage.

At -O1 and above this gets worse: because the wrongly chosen helper is a pure function whose result
nobody reads, the `dse` pass removes the whole compare call (params included) as dead, and the
conditional reads whatever flags the *caller* left.

## Reproducer

`out/b2_hit_offset.c` (the member `gs.f` sits at offset 156 = 0x9c = `TOK_LT`; all inputs are
greater than `gs.f`, for which the flags `__aeabi_fcmplt` leaves happen to answer the relation
correctly, so -O0 agrees with the hosts):

```c
struct S { char pad[156]; float f; };
struct S gs;
__attribute__((noinline)) int c_lt(float a) { return a < gs.f; }
__attribute__((noinline)) int c_le(float a) { return a <= gs.f; }
__attribute__((noinline)) int c_gt(float a) { return a > gs.f; }
__attribute__((noinline)) int c_ge(float a) { return a >= gs.f; }
__attribute__((noinline)) int c_eq(float a) { return a == gs.f; }
__attribute__((noinline)) int c_ne(float a) { return a != gs.f; }
int main(void) {
  float v[4]; int i; gs.f = 2.0f;
  v[0] = 3.0f; v[1] = 2.5f; v[2] = 4.0f; v[3] = 100.0f;
  for (i = 0; i < 4; i++) {
    if (i > 100) return 1;
    int a = c_lt(v[i]), b = c_le(v[i]), c = c_gt(v[i]);
    int d = c_ge(v[i]), e = c_eq(v[i]), f = c_ne(v[i]);
    printf("%d %d%d%d%d%d%d\n", i, a, b, c, d, e, f);
  }
  return 0;
}
```

Output (six digits = `<`, `<=`, `>`, `>=`, `==`, `!=`):

| level | output |
| --- | --- |
| clang -O0 -fsanitize=undefined,address, clang -O2, gcc -O2 | `0 001101\n1 001101\n2 001101\n3 001101\n` |
| tcc -O0 | same as the hosts (calls `__aeabi_fcmplt` for all six relations) |
| tcc -O1 | `0 011101\n1 111101\n2 111101\n3 111101\n` |
| tcc -O2 | `0 011101\n1 111101\n2 111101\n3 111101\n` |
| tcc -Os | `0 011101\n1 111101\n2 111101\n3 111101\n` |

Two more programs hit the same defect through the other two ways an operand's `c.i` can collide
with a token:

* `out/b2_hit_hexfloat.c` — a `double` constant whose low word is 0x92 (`TOK_ULT`):
  `#define K 0x1.0000000000092p+1`, then `a < K` etc. -O1/-O2/-Os print
  `0 011101\n1 111101\n2 111101\n3 111101\n` where the hosts and tcc -O0 print
  `0 001101\n1 001101\n2 001101\n3 001101\n`. tcc -O0 calls `__aeabi_dcmplt`.
* `out/b2_hit_denorm.c` — a `float` constant whose bits are 0x93 (`TOK_UGE`):
  `#define K 2.06e-43f`, then `a < K` etc. Same wrong output at -O1/-O2/-Os. tcc -O0 calls
  `__aeabi_fcmpge`.

Three more programs hit the same defect through the other ways an operand's `c.i` reaches the
lookup, all with the same wrong output at -O1/-O2/-Os (`0 011101\n1 111101\n2 111101\n3 111101\n`
against `0 001101\n1 001101\n2 001101\n3 001101\n`):

* `out/b3_hit_array.c` — `a < g[39]` etc. on a global `float g[64]`: the element offset 39*4 = 156.
  tcc -O0 calls `__aeabi_fcmplt`.
* `out/b4_hit_stale.c` — `a < g[39] + 1.0f`: the add's result keeps its first operand's `c.i`
  (156), so the compare that reads it picks `__aeabi_fcmplt` too. An operand does not have to be
  the one written in the comparison.
* `out/b5_hit_left.c` — `g[39] > a` and `g[39] >= a`: the `>`/`>=` mirror swaps the operands, which
  moves the left operand into `src2`, so a token-carrying *left* operand is enough.

A local array or struct member does not trigger it (the element is reached through a frame vreg, so
`c.i` is 0), and a `double` array cannot (146..159 are not 8-byte aligned offsets).

The wrong helper is visible in the object file: `nm` of any of these at -O0 shows
`U __aeabi_fcmplt` / `U __aeabi_dcmplt` / `U __aeabi_fcmpge` where `__aeabi_cfcmple` /
`__aeabi_cdcmple` is required.

## Root cause

`source/ir/gen/float.c:170` (`tcc_ir_gen_f`, the compare path) and
`source/backend/arch/arm/thumb/arm-thumb-call.c:5843` (`tcc_get_abi_softcall_name`).

**Missing condition:** the helper chosen for a soft-float `TCCIR_OP_FCMP` must set the NZCV flags
that the `VT_CMP` result is read with; the relation is never handed to the name lookup, which
instead reads the second operand's `c.i` (a constant's bit pattern, or an offset inside a symbol).

## Regression lock

none.

## Likely fix

An FCMP's result is always consumed as flags (`vtop->r = VT_CMP`), so the value-returning
`__aeabi_[fd]cmp{lt,le,gt,ge,eq}` helpers can never serve it: make
`tcc_get_abi_softcall_name()` return `__aeabi_cfcmple` / `__aeabi_cdcmple` for
`TCCIR_OP_FCMP` and delete the `src2->c.i` switch. If the per-relation helpers are wanted for
some other consumer, `tcc_ir_gen_f()` has to store `cmp_op` in a field that survives
`svalue_to_iroperand()` and that the lookup reads - `c.i` of a live operand cannot be that field.

**Fix complexity:** S
