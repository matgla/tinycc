# `p64taut_trace_back` traces through intermediate `VAR`s overwritten by a `STORE` or through their address

**Status:** open · **Severity:** correctness (miscompile, -O1/-O2/-Os) · **Found:** 2026-12-16 (review of `p64taut_trace_back`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`p64taut_trace_back` (`source/opt/flat/fusion/pack64_tautology.c:33-80`) traces `ASSIGN`/`LOAD` copy chains backwards to find the root `x` of a `PACK64` operand, returning the `y = x` copy as `lo_def_i` even when the intermediate variable `y` (not `x`) was subsequently modified before `lo = (uint32_t)y` is read:
1. When `y` is address-taken and written through `&y` (e.g. a call `write_u64(&y, z)`), `p64taut_trace_back` still traces back through `V0` to `x`, and `tcc_ir_opt_pack64_tautology` (lines 223-233) checks only for redefinitions of `x`, never `y` (`p64taut_interm_call.c`). Unlike `pack64-tautology-ignores-store-through-address.md`, `x` itself is never address-taken or written.
2. When `y` is rewritten by `TCCIR_OP_STORE` (`V0 <-- T1 [STORE]`, produced by `ptr_local_fwd`), `tcc_ir_opt_pack64_tautology` (`pack64_tautology.c:145`) excludes `TCCIR_OP_STORE` from `var_def_idx`, leaving `var_def_idx[V0]` pointing at the earlier `V0 <-- P0 [LOAD]` (`y = x`) instead of `-2` (multiply-defined), so `p64taut_trace_back` again resolves `lo` to `x` (`p64taut_store_opaque.c`).

In both cases `tcc_ir_opt_pack64_tautology` folds `PACK64` to `ASSIGN P0` (`x`), silently discarding the modification to `y`.

## Reproducer
Reproducer 1 (`out/p64taut_interm_call.c`, intermediate `VAR` written via `&y`):
```c
#include <stdint.h>
#include <stdio.h>

__attribute__((noinline)) void write_u64(uint64_t *p, uint64_t z)
{
  *p = z;
}

__attribute__((noinline)) uint64_t p64_interm_call(uint64_t x, uint64_t z)
{
  uint64_t y = x;
  write_u64(&y, z);
  uint32_t lo = (uint32_t)y;
  uint32_t hi = (uint32_t)(x >> 32);
  return ((uint64_t)hi << 32) | lo;
}

int main(void)
{
  printf("%llu\n", (unsigned long long)p64_interm_call(0x1122334455667788ULL, 0x9999999900000001ULL));
  return 0;
}
```

Reproducer 2 (`out/p64taut_store_opaque.c`, intermediate `VAR` rewritten by `V0 <-- T1 [STORE]`):
```c
#include <stdint.h>
#include <stdio.h>

__attribute__((noinline)) void nop_call(void) {}

__attribute__((noinline)) uint64_t p64_store_opaque_call(uint64_t x, uint64_t z, void (*fp)(void), int never, uint64_t **sink)
{
  uint64_t y = x;
  uint64_t *py = &y;
  *py = z;
  fp();
  uint32_t lo = (uint32_t)y;
  uint32_t hi = (uint32_t)(x >> 32);
  uint64_t res = ((uint64_t)hi << 32) | lo;
  if (never)
    *sink = &y;
  return res;
}

int main(void)
{
  uint64_t *sink = 0;
  printf("%llu\n", (unsigned long long)p64_store_opaque_call(0x1122334455667788ULL, 0x9999999900000001ULL, nop_call, 0, &sink));
  return 0;
}
```

Output (`p64taut_interm_call.c` and `p64taut_store_opaque.c` identical):
- hosts (`clang` ASan/UBSan, `clang -O2`, `gcc -O2`) and `tcc -O0`: `1234605615003729921` (`0x1122334400000001`)
- `tcc -O1`, `-O2`, `-Os`: `1234605616436508552` (`0x1122334455667788`)
- Judge: `hit` (`"irexec": "ZZ2_p64t"`).

IR around `ZZ2_p64t` for `p64_interm_call`:
```
0000: V0 <-- P0 [LOAD]
0001: T0 <-- &V0
0002: PARAM0[call_0] T0
0003: PARAM1[call_0] P1
0004: CALL GlobalSym(1635) CALL #2
0005: T1 <-- V0 [LOAD]
0006: T2 <-- T1 [ASSIGN]
0007: V1 <-- T2 [ASSIGN]
0008: T3 <-- P0 SHR #32
...
0014: T8 <-- V1 [LOAD]
0016: T10 <-- T8 PACK64 T5   --> rewritten after ZZ2_p64t to: 0016: T10 <-- P0 [ASSIGN]
```

## Root cause
Pass: `pack64_tautology` (`source/opt/function_pipeline.c:317`, `-O1` up).
- `source/opt/flat/fusion/pack64_tautology.c:145` excludes all `TCCIR_OP_STORE` instructions from `var_def_idx` instead of checking `!irop_dest_defines_vreg(dest)`, so `V0 <-- T1 [STORE]` is not counted as a second definition of `V0`.
- `source/opt/flat/fusion/pack64_tautology.c:33-80` (`p64taut_trace_back`) traces through `TCCIR_VREG_TYPE_VAR` copies (`V0`) without checking whether the intermediate variable has its address taken (`TCCIR_OP_LEA`) or whether any call/store/asm between the copy (`0000`) and the consumer (`0005`) can modify it.
- Missing condition: every intermediate `VAR` along the chain returned by `p64taut_trace_back` must have a single definition (counting `STORE` when `irop_dest_defines_vreg(dest)` holds) and must not be address-taken or modified between its defining copy and the `PACK64`.

## Regression lock
none

## Likely fix
1. In `tcc_ir_opt_pack64_tautology` (`pack64_tautology.c:145-147`), count `dest` as a real def whenever `irop_dest_defines_vreg(tcc_ir_op_get_dest(ir, q))` is true (so `V0 <-- T1 [STORE]` marks `V0` multiply-defined, while `*ptr <-- val [STORE]` is skipped), and mark address-taken `VAR`s (`TCCIR_OP_LEA` or `tcc_ir_get_live_interval(ir, vr)->addrtaken`).
2. In `p64taut_trace_back` (`pack64_tautology.c:49-54`), refuse to trace through a `VAR` that is address-taken or multiply-defined (`didx < 0` when `type == TCCIR_VREG_TYPE_VAR` should return `-1` rather than `prev_didx` when `didx == -2`), and ensure `didx < cur_idx` (definitions precede their reads).

**Fix complexity:** S
