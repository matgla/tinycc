# disp fusion folds an arithmetic `VAR` definition into a `STORE_INDEXED` through its base operand

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `ssa_opt_dce` / `var_addr_is_write_only` group) · **Reported by:** Antigravity, 2026-12-16

## Summary

At `-O1`, `-O2`, and `-Os`, `disp` fusion (`source/opt/flat/fusion/disp.c`) treats a direct store to a local `VAR` (`V0 <-- T1 [STORE]`, where `dest.is_lval == 1` and `irop_is_local(dest) == 1`) as a pointer dereference `*V0 = T1`. When `V0` was earlier defined by `V0 <-- P0 ADD #4`, `disp` rewrites the variable store into `P0 <-- T1 STORE_INDEXED #4`, overwriting memory at `P0 + 4` instead of writing the local variable `V0`.

## Reproducer

Program (`out/t31_disp_ptr_var_hit.c`):

```c
#include <stdio.h>

__attribute__((noinline)) int disp_ptr_var(int *a, int *b)
{
  int *x = a + 1;
  int **px = &x;
  *px = b;
  return a[1];
}

int main(void)
{
  int g[4] = {10, 20, 30, 40};
  int z = 99;
  printf("%d\n", disp_ptr_var(g, &z));
  return 0;
}
```

| Level / compiler | Output |
|---|---|
| Hosts (clang ASan/UBSan, clang -O2, gcc -O2), `tcc -O0` | `20` |
| `tcc -O1`, `-O2`, `-Os` | `-2130706468` (prints `(int)&z` read back from clobbered `g[1]`) |
| `TCC_DISABLE_PASS=gen:disp` (`tcc -O1`, `-O2`, `-Os`) | `20` |

A second program (`out/t23_dce_write_only_nop_use.c`, `chain_dead_var` with integer `a + 1`) also triggers `irexec` at `-O1` (`"writes address 0x19070e51, which the program never does"`).

IR of `disp_ptr_var` (`dump t31_disp_ptr_var_hit.c 1`):

```
=== AFTER compact_nops_pre_jthread ===
0000: V0 <-- P0 ADD #4
0001: T1 <-- P1 [LOAD]
0002: V0 <-- T1 [STORE]
0003: T2 <-- P0 ADD #4
0004: T3 <-- T2***DEREF*** [LOAD]
0005: RETURNVALUE T3

=== AFTER compact_nops_pre_slfwd ===
0000: T1 <-- P1 [LOAD]
0001: P0 <-- T1 STORE_INDEXED #4
0002: T3 <-- P0 LOAD_INDEXED #4
0003: RETURNVALUE T3
```

## Root cause

Pass: `gen:disp` (flat fusion phase, `tcc_ir_opt_gens_disp_ex`, between `compact_nops_pre_jthread` and `compact_nops_pre_slfwd`).

`source/opt/flat/fusion/disp.c`, `OPT_GEN_FLAT(disp, TCCIR_OP_LOAD)`, lines 61-62:

```c
  int32_t addr_vr = irop_get_vreg(addr_op);

  if (is_load && TCCIR_DECODE_VREG_TYPE(addr_vr) == TCCIR_VREG_TYPE_VAR)
    return 0;
```

For loads (`is_load`), line 61 rejects `TCCIR_VREG_TYPE_VAR`, whereas for stores (`is_store`), nothing checks that `addr_op` is a genuine pointer dereference (`!irop_is_local(addr_op) && !irop_is_llocal(addr_op)` and not a `VAR`/`PARAM` home slot). After `ptr_local_fwd` turns `*px = b` into `V0 <-- T1 [STORE]` (which carries `is_lval = 1` and `is_local = 1` to name the `VAR` slot), `disp` matches `V0`'s preceding `V0 <-- P0 ADD #4` definition and folds it into a store through `P0 + 4`.

Missing condition: **for `is_store` as well as `is_load`, `addr_op` must be a non-local pointer dereference (`!irop_is_local(addr_op) && !irop_is_llocal(addr_op)` and a `TEMP` vreg, not a `VAR` or `PARAM` slot)**.

## Regression lock

None.

## Likely fix

In `source/opt/flat/fusion/disp.c` around line 61, reject any `addr_op` where `irop_is_local(addr_op) || irop_is_llocal(addr_op)` or `TCCIR_DECODE_VREG_TYPE(addr_vr) != TCCIR_VREG_TYPE_TEMP` (for both `is_load` and `is_store`; note also that `gens_fusion.c:389` has the same `if (!is_store && ... == TCCIR_VREG_TYPE_VAR)` asymmetry).

**Fix complexity:** S
