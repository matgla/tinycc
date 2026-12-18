# `ssa:decrement_to_zero` misses post-loop counter reads at or past the first post-loop redefinition (`live_end`)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `dtz_try_candidate` / `dtz_try_region`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`dtz_try_region` (`source/opt/flat/loop/decrement_to_zero.c`, called from `dtz_try_candidate` in `source/opt/ssa/loop/decrement_to_zero.c`) rewrites a count-up loop `0 .. limit - 1` into a countdown `limit .. 1` leaving the counter `0` on exit, and tries to ensure the counter has no other reads or writes before its next post-loop redefinition (`live_end`). It computes `live_end` as the first instruction after `end` whose destination is `iv_vr` (and `!irop_op_is_lval`), exclusive, and then scans only `i < live_end`:

1. A read of `iv_vr` on the redefining instruction itself (`i = i + 1;`) is at `i == live_end` and is never checked, so `i = i + 1` computes `0 + 1` instead of `limit + 1`.
2. Because `live_end` is a linear textual scan rather than CFG-based, a conditional redefinition in one arm (`if (c) i = k + 5;`) ends `live_end` early and hides a post-join read (`return s + i;` when `c == 0`), which reads `0` instead of `limit`.

## Reproducer

1) Read on the redefining instruction (`out/t28_dtz_live_end_hit.c`, `f_self_add_after`):

```c
#include <stdio.h>

volatile int g;

__attribute__((noinline)) int f_cond_redef(int k, int c) {
    int i = 0, s = 0;
    if (k)
        s += 1;
    if (i < 100) {
    B:
        g++;
        ++i;
        if (i < 100)
            goto B;
    }
    if (c)
        i = 5;
    return s + i;
}

__attribute__((noinline)) int f_self_add_after(int k) {
    int i = 0, s = 0;
    if (k)
        s += 1;
    if (i < 100) {
    B:
        g++;
        ++i;
        if (i < 100)
            goto B;
    }
    i = i + 1;
    return s + i;
}

int main(void) {
    g = 0;
    int r1 = f_cond_redef(0, 0);
    g = 0;
    int r2 = f_cond_redef(1, 1);
    g = 0;
    int r3 = f_self_add_after(0);
    printf("%d %d %d\n", r1, r2, r3);
    return 0;
}
```

| build | output |
| --- | --- |
| clang ASan+UBSan, clang -O2, gcc -O2, tcc -O0 | `100 6 101` |
| tcc -O1, -O2, -Os | `100 6 1` |

Judge verdict: `hit` (`"irexec": "ssa:decrement_to_zero"`).

2) Conditional redefinition hiding a post-join read (`out/t30_dtz_cond_redef_add.c`, `f_cond_add_redef`):

```c
#include <stdio.h>

volatile int g;

__attribute__((noinline)) int f_cond_add_redef(int k, int c) {
    int i = 0, s = 0;
    if (k)
        s += 1;
    if (i < 100) {
    B:
        g++;
        ++i;
        if (i < 100)
            goto B;
    }
    if (c)
        i = k + 5;
    return s + i;
}

int main(void) {
    g = 0;
    int r1 = f_cond_add_redef(0, 0);
    g = 0;
    int r2 = f_cond_add_redef(1, 1);
    printf("%d %d\n", r1, r2);
    return 0;
}
```

| build | output |
| --- | --- |
| clang ASan+UBSan, clang -O2, gcc -O2, tcc -O0 | `100 7` |
| tcc -O1, -O2, -Os | `0 7` |

Judge verdict: `hit` (`"irexec": "ssa:decrement_to_zero"`).

IR of `f_cond_add_redef` before and after `ssa:decrement_to_zero` at `-O1`:

```
0000: V0 <-- #0 [ASSIGN]        0000: V0 <-- #100 [ASSIGN]
0005: CMP V0,#100               0005: NOP
0006: JMP to 14  if ">=S"       0006: NOP
...                             ...
0010: V0 <-- V0 ADD #1          0010: V0 <-- V0 SUB #1
0011: CMP V0,#100               0011: CMP V0,#0
0012: JMP to 7  if "<S"         0012: JMP to 7  if "!="
0014: TEST_ZERO P1              0014: TEST_ZERO P1
0015: JMP to 17  if "=="        0015: JMP to 17  if "=="
0016: V0 <-- P0 ADD #5          0016: V0 <-- P0 ADD #5   <- live_end stops here
0017: T3 <-- V1 ADD V0          0017: T3 <-- V1 ADD V0   <- reads V0=0 when P1==0
```

## Root cause

Pass: `ssa:decrement_to_zero`; function `dtz_try_region` in `source/opt/flat/loop/decrement_to_zero.c`, lines 195–239 (called from `dtz_try_candidate` in `source/opt/ssa/loop/decrement_to_zero.c:24`).

- Lines 195–210 find the first post-loop instruction `live_end` whose destination is `iv_vr` with `!irop_op_is_lval(d)`, and lines 212–239 stop at `i < live_end`, ignoring `src1`/`src2` of `live_end` itself and any read past `live_end` reachable on a CFG path that bypasses `live_end` (or across a branch target/join).

Missing condition: **no read of the loop counter `iv_vr` may be reachable from the loop exit before `iv_vr` is unconditionally redefined on every path (including reads in the redefining instruction itself)**.

## Regression lock

None.

## Likely fix

1. When scanning `[end + 1, n)`, check `src1`/`src2` (and `accum`) of an instruction BEFORE letting its destination terminate liveness.
2. Stop terminating `live_end` across control flow (`JUMP`, `JUMPIF`, `is_jump_target`, `SWITCH_TABLE`, `IJUMP`, `INLINE_ASM`) — or better, reuse a CFG post-loop reachability / kill audit like `dtc_audit_counter` (`source/opt/flat/loop/decrement_carry.c:134`) rather than a linear flat-IR scan.

**Fix complexity:** M
