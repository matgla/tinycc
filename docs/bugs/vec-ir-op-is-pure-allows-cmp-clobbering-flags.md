# `vec_ir_op_is_pure` whitelists `TCCIR_OP_CMP`, letting vector fusion overwrite flags read by a `VT_CMP` operand

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `vec_ir_op_is_pure`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`vec_ir_op_is_pure` includes flag-setting compare instructions (`TCCIR_OP_CMP`, `TCCIR_OP_TEST_ZERO`, `TCCIR_OP_FCMP`) in its pure-op whitelist, while `gen_op_vector` can capture an unmaterialized `VT_CMP` scalar operand in a `VecRecipe`. When another comparison intervenes before the consumer vector op, `vec_recipe_still_valid` sees `TCCIR_OP_CMP` as pure, fuses the earlier vector op past the second comparison, and re-evaluates the first `VT_CMP` from the second comparison's overwritten flags.

## Reproducer
`out/vec_cmp_fuse.c` (judge verdict: `o0`):
```c
#include <stdio.h>

typedef int v4si __attribute__((vector_size(16)));

__attribute__((noinline)) static v4si f_vec(v4si a, v4si b, int p, int q, int x, int y)
{
    return (a + (p < q)) + (b + (x < y));
}

int main(void)
{
    v4si a = {10, 20, 30, 40};
    v4si b = {1, 2, 3, 4};
    v4si r1 = f_vec(a, b, 1, 2, 5, 3);
    v4si r2 = f_vec(a, b, 5, 3, 1, 2);
    printf("r1=%d %d %d %d\n", r1[0], r1[1], r1[2], r1[3]);
    printf("r2=%d %d %d %d\n", r2[0], r2[1], r2[2], r2[3]);
    return 0;
}
```
| compiler | output |
|---|---|
| hosts (`clang` ASan+UBSan, `clang -O2`, `gcc -O2`) | `r1=12 23 34 45` / `r2=12 23 34 45` |
| `tcc -O0` | `r1=11 22 33 44` / `r2=13 24 35 46` |

## Root cause
Pass: none (front end, every level). `source/frontend/gen/op/vector.c:vec_ir_op_is_pure` (lines 354-356, 373) returns `1` for `TCCIR_OP_CMP`, `TCCIR_OP_TEST_ZERO`, and `TCCIR_OP_FCMP` even though they overwrite CPU condition flags, and `gen_op_vector` (lines 582-584, 844-884) records a `VecRecipe` even when `left_sv` or `right_sv` is an unmaterialized `VT_CMP` / `VT_JMP` / `VT_JMPI` condition.

Missing condition: `vec_ir_op_is_pure` must reject flag-writing ops (`CMP`, `TEST_ZERO`, `FCMP`) unless recipes cannot hold unmaterialized `VT_CMP`/`VT_JMP`/`VT_JMPI` operands (and `gen_op_vector` must materialize `VT_CMP`/`VT_JMP`/`VT_JMPI` scalar operands before looping over elements).

## Regression lock
none

## Likely fix
Call `tcc_ir_codegen_cmp_jmp_set(tcc_state->ir)` on `vtop[-1]` / `vtop[0]` before saving `left_sv`/`right_sv` in `gen_op_vector` (so scalar comparison/logical operands are materialized once into a vreg), and remove `TCCIR_OP_CMP`, `TCCIR_OP_TEST_ZERO`, `TCCIR_OP_FCMP` (and `TCCIR_OP_LOAD_POSTINC`, which mutates `src1`) from `vec_ir_op_is_pure` or keep them out when flags/state may be observed.

**Fix complexity:** S
