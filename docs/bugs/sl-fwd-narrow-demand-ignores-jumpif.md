# sl_fwd_narrow_demand_only ignores JUMPIF and accepts JUMP without liveness, forwarding an unmasked wider constant

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `sl_fwd_narrow_demand_only`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`sl_fwd_narrow_demand_only` (`source/opt/flat/memory/sl_forward.c`) claims a narrow load of a wider immediate store needs only the low `load_bits` bits when all uses seen before `TCCIR_OP_JUMP` / `TCCIR_OP_RETURNVOID` are narrow, skipping `TCCIR_OP_JUMPIF` and ignoring liveness on taken branches and jump targets. `sl_forward` then forwards the untruncated constant (`0x12345` instead of `0x2345`) into a variable whose full 32-bit value is returned on the jumped-to path.

## Reproducer
`out/t13_sl_narrow_hit.c` (minimal function `test_or_jump_out`):
```c
#include <stdint.h>
#include <stdio.h>

struct S { uint8_t a; uint16_t b; };

__attribute__((noinline)) int test_or_jump_out(int gate, int cond, int c2, struct S *out) {
  struct S s;
  int v = 0;
  int res = 0;
  if (!gate) return -1;
  if (cond) {
    s.b = 0x12345;
    v = s.b;
    out->b = v | 2;
    if (c2) goto use_v;
    res = 1;
  } else {
    res = 2;
  }
  return res;
use_v:
  return v;
}
```
Output:
- Host (`clang -fsanitize=address,undefined`, `clang -O2`, `gcc -O2`) and `tcc -O0`: `9029 52 10 52 9031` (`test_or_jump_out` returns `9029` = `0x2345`)
- `tcc -O1`, `-O2`, `-Os`: `74565 52 10 52 9031` (`test_or_jump_out` returns `74565` = `0x12345`)
- `TCC_DISABLE_PASS=sl_forward`: `9029 52 10 52 9031`

## Root cause
`source/opt/flat/memory/sl_forward.c:45-175` (`sl_fwd_narrow_demand_only`), called from `sl_forward.c:2437`:
1. At `sl_forward.c:88-93`, only `TCCIR_OP_JUMP` and `TCCIR_OP_RETURNVOID` terminate the scan, and when `found_use != 0` they return `1` without checking whether `target_vr` (or any derived `dst_vr`) is live along the outgoing edge. `TCCIR_OP_JUMPIF` is not treated as a block boundary when it does not read `target_vr`, so the walk continues past `if (c2) goto use_v;` to `res = 1; JUMP`, returning `1` even though `use_v:` reads `v` in full.
2. Similarly, `TCCIR_OP_STORE_INDEXED` at `sl_forward.c:126` only checks `src1 == target_vr` and does not reject `src2 == target_vr` (the 32-bit index), and `TCCIR_OP_RETURNVALUE` / `TCCIR_OP_SWITCH_TABLE` / `TCCIR_OP_IJUMP` are not treated as terminators.

Missing condition: every reachable use of `target_vr` (and of any `OR`/`XOR`/`ASSIGN` destination it flows into) across all control-flow edges — including `JUMPIF` taken edges and `JUMP` targets — must need only the low `load_bits` bits (or the scan must return `0` at any `JUMPIF`, `JUMP`, `RETURNVALUE`, `SWITCH_TABLE`, or `IJUMP` unless `target_vr` is proven dead on all outgoing paths).

## Regression lock
None yet.

## Likely fix
In `sl_fwd_narrow_demand_only`:
- Treat `TCCIR_OP_JUMPIF` (and `SWITCH_TABLE`, `IJUMP`, `RETURNVALUE`) as block ends that return `0` (cannot prove all uses across outgoing edges are narrow without cross-block liveness).
- At `TCCIR_OP_JUMP`, only return `1` when `target_vr` is a single-BB `TEMP` proven dead after `i` (never read outside the scanned straight-line range `[start_idx, i]`), or check global reads as `sl_fwd_all_uses_self_narrowing` does; and in `STORE_INDEXED`, require `tcc_ir_op_src2_vreg(ir, q) != target_vr` and `tcc_ir_op_dest_vreg(ir, q) != target_vr`.

**Fix complexity:** S
