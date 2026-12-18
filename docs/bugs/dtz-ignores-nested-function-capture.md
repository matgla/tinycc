# `ssa:decrement_to_zero` rewrites a counter captured by a nested function, changing the values read through the static chain

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `dtz_try_candidate` / `dtz_try_region`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`dtz_try_region` (`source/opt/flat/loop/decrement_to_zero.c`, called from `dtz_try_candidate` in `source/opt/ssa/loop/decrement_to_zero.c`) checks that the loop counter `iv_vr` has no other uses by scanning direct operand references (`src1`, `src2`, `dest`) in the enclosing function (`[0..live_end)`). When `iv_vr` is captured by a nested function (GNU nested function / static chain), calls to the nested function inside or after the loop read or write `iv_vr` via the static chain without naming `iv_vr` in the caller's IR, and `dtz_try_region` never checks `tcc_ir_vreg_flag_addrtaken_get(ir, iv_vr)` or `ir->has_static_chain` / `ir->captured_count`. The counter is rewritten from `0..limit-1` to `limit..1`, so the nested function sees the wrong values (or, if it increments `i`, causes an infinite loop).

## Reproducer

`out/t33_dtz_nested_read_only.c`:

```c
// expect: 100
#include <stdio.h>

__attribute__((noinline)) int f_dtz_nested_read(int k) {
    int i = 0, s = 0;
    __attribute__((noinline)) int get_i(void) { return i; }
    if (k)
        s += 1;
    if (i < 100) {
    B:
        s += get_i();
        ++i;
        if (i < 100)
            goto B;
    }
    return s;
}

int main(void) {
    printf("%d\n", f_dtz_nested_read(0) - 4850);
    return 0;
}
```

| build | output |
| --- | --- |
| expected (`// expect: 100`), tcc -O0 | `100` |
| tcc -O1, -O2, -Os | `200` |
| tcc -O1 with `TCC_DISABLE_PASS=ssa:decrement_to_zero` | IR keeps `0..99` (`V0 <-- #0`, `V0 ADD #1`) |

Judge verdict: `hit`. (`4950 - 4850 = 100`; rewritten countdown `100 + 99 + ... + 1 = 5050`, `5050 - 4850 = 200`).

IR of `f_dtz_nested_read` before and after `ssa:decrement_to_zero` at `-O1`:

```
0000: V0 <-- #0 [ASSIGN]        0000: V0 <-- #100 [ASSIGN]
0005: CMP V0,#100               0005: NOP
0006: JMP to 15  if ">=S"       0006: NOP
0007: FUNCPARAMVOID #0          0007: FUNCPARAMVOID #0
0008: SET_CHAIN #0              0008: SET_CHAIN #0
0009: CALL GlobalSym(1638)      0009: CALL GlobalSym(1638) -> T0  <- get_i() reads V0=100..1
0010: V1 <-- V1 ADD T0          0010: V1 <-- V1 ADD T0
0011: V0 <-- V0 ADD #1          0011: V0 <-- V0 SUB #1
0012: CMP V0,#100               0012: CMP V0,#0
0013: JMP to 7  if "<S"         0013: JMP to 7  if "!="
```

(If the nested function writes `i`, e.g. `void bump(void) { i++; }`, `bump()` cancels `V0 <-- V0 SUB #1` and the loop hangs in QEMU, see `out/t31_dtz_nested_capture.c`.)

## Root cause

Pass: `ssa:decrement_to_zero`; function `dtz_try_region` in `source/opt/flat/loop/decrement_to_zero.c`, lines 40–48 and 152–243 (called from `dtz_try_candidate` in `source/opt/ssa/loop/decrement_to_zero.c:24`). Neither `dtz_try_region` nor `dtz_try_candidate` checks `tcc_ir_vreg_flag_addrtaken_get(ir, iv_vr)` (which marks both address-taken locals and locals captured by a nested function) or refuses calls when `iv_vr` is captured.

Missing condition: **the loop counter `iv_vr` must not be address-taken or captured by a nested function (`!tcc_ir_vreg_flag_addrtaken_get(ir, iv_vr)` and not captured via static chain)**.

## Regression lock

None.

## Likely fix

In `dtz_try_region` (`source/opt/flat/loop/decrement_to_zero.c`), reject when `tcc_ir_vreg_flag_addrtaken_get(ir, iv_vr)` is set (or when `ir->has_static_chain || ir->captured_count > 0` with calls in the loop/live range); also reject `copy_through_vr` if address-taken.

**Fix complexity:** S
