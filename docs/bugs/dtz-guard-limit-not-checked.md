# `ssa:decrement_to_zero` rewrites a loop whose pre-test guard is not `V < limit`: a loop that must not run runs `limit` times

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `dtz_try_region`) · **Reported by:** GLM-5.4

## Summary

`dtz_try_region` turns `V = 0; if (guard) { body; V = V + 1; if (V < L) goto body; }` into `V = L; body; V = V - 1;
while (V != 0)` and NOPs the guard ("always passes since limit > 0", line 266). The pre-test guard is found by
shape only (`CMP V, x` followed by a `JUMPIF` that is not the back-edge jump, lines 114-144): its second operand
and its condition are never compared with the back-edge test. When the guard is `V < n` with another bound, the
guard is false at `V = 0` while `0 < L` holds, and the rewritten loop runs `L` times where the source runs zero.

## Reproducer

`m4.c` (`-O1`, `-O2`, `-Os` wrong; `-O0` and the hosts right):

```c
#include <stdio.h>
volatile int g;
__attribute__((noinline)) int h(int x) { return x + 1; }
__attribute__((noinline)) int f(int n) {
  int i = 0, s = 0;
  if (i < n) {
  B:
    s += h(0); g++;
    ++i;
    if (i < 10) goto B;
  }
  return s;
}
int main(void) { printf("%d\n", f(0)); return 0; }
```

| level | output |
| --- | --- |
| clang -O0 (ASan+UBSan), clang -O2, gcc -O2 | `0` |
| tcc -O0 | `0` |
| tcc -O1 | `10` |
| tcc -O2 | `10` |
| tcc -Os | `10` |

Judged `hit` against `dtz_try_region` on 2026-12-04 (the IR interpreter names `ssa:decrement_to_zero`);
`TCC_DISABLE_PASS=ssa:decrement_to_zero` removes the `SUB #1` countdown.

Pass: `ssa:decrement_to_zero`; function `dtz_try_region`, `source/opt/ssa/loop/decrement_to_zero.c` (near-identical
copy in `source/opt/flat/loop/decrement_to_zero.c`), lines 114-144 (guard search) and 266-268 (guard NOP).

IR after `ssa:loop_header_dup` and after `ssa:decrement_to_zero` (`m4.c`, `f`):

```
 0000: V0 <-- #0 [ASSIGN]        0000: V0 <-- #10 [ASSIGN]
 0001: V1 <-- #0 [ASSIGN]        0001: V1 <-- #0 [ASSIGN]
 0002: CMP V0,P0                 0002: NOP                  <- guard `i < n` removed
 0003: JMP to 14  if ">=S"       0003: NOP
 0004: PARAM0[call_0] #0         0004: PARAM0[call_0] #0
    ...                             ...
 0010: V0 <-- V0 ADD #1          0010: V0 <-- V0 SUB #1
 0011: CMP V0,#10                0011: CMP V0,#0
 0012: JMP to 4  if "<S"         0012: JMP to 4  if "!="
```

## Root cause

`dtz_try_region` lines 114-144: `hdr_cmp_idx` is the first `CMP` whose first source is `iv_vr` and that is
followed by a `JUMPIF` other than the back-edge jump. Nothing checks that the guard tests `iv_vr < limit_val`
(same bound, same sense) or that it is true for the init value.

## Regression lock

None.

**Missing condition:** the pre-test guard must be `iv_vr < limit_val` (an immediate equal to the back-edge limit,
taken when true), so that it is true at `V = limit`.

## Likely fix

In the guard search, require `tcc_ir_op_src2_is_imm(ir, q) && tcc_ir_op_src2_imm(ir, q) == limit_val`, and that
the header `JUMPIF` jumps away on the false side (`>=S` on `V`, or `<S` to the body); otherwise return 0.

**Fix complexity:** S
