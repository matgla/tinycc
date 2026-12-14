# `x || -0.0f` is miscompiled to the constant 1 by `expr_landor`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary
`tcc -O0` already disagrees with gcc and clang on all three functions. The wrong value is present in the frontend IR before any optimizer pass: the `||` chain ending in `-0.0f` returns `#1` on the constant path. The reviewer's `VT_JMP`/`VT_JMPI` consumer, `VT_SYM`, and `nocode_wanted` explanations are not what this dump shows; the final operand is a plain floating constant, and `expr_landor` itself produces the wrong constant. The evidence also names `r3_2.c` with an `-O0` signature, but no source for it is available.

## Reproducer
```c
// target: expr_landor - condition 7 - -0.0f is false for condition_3way (neutral for ||) but vtop->c.i != 0, so line 120 computes const_val == 1 != i and takes the "unreachable" branch that pushes 1.
#include <stdio.h>

__attribute__((noinline)) int f1(int x) { return x || -0.0f; }
__attribute__((noinline)) int f2(int x, int y) { return x || y || -0.0f; }
__attribute__((noinline)) int f3(int x) { int r = x || -0.0f; return r * 3; }

int main(void) {
  printf("%d %d\n", f1(0), f1(1));         /* 0 1 */
  printf("%d %d\n", f2(0, 0), f2(0, 1));  /* 0 1 */
  printf("%d %d\n", f3(0), f3(1));         /* 0 3 */
  return 0;
}
```

Correct output, exit 0, from gcc and clang with ASan/UBSan:
```text
0 1
0 1
0 3
```

Wrong output, exit 0, from tcc `-O0`:
```text
1 1
1 1
3 3
```

`-O1`, `-O2`, and `-Os` were not compared: the judge stops at an `o0` verdict because tcc `-O0` is already wrong.

Pass evidence: `irexec` blames `None`. The IR the passes start from is already wrong; `-dump-ir-passes=all` reports no visible change for the suspect pass. Relevant frontend IR:

```text
=== irexec: f1 as the frontend wrote it ===
0000: TEST_ZERO P0
0001: JMP to 2  if "!="
0002: RETURNVALUE #1

=== irexec: f2 as the frontend wrote it ===
0000: TEST_ZERO P0
0001: JMP to 4  if "!="
0002: TEST_ZERO P1
0003: JMP to 4  if "!="
0004: RETURNVALUE #1

=== irexec: f3 as the frontend wrote it ===
0000: TEST_ZERO P0
0001: JMP to 2  if "!="
0002: V0 <-- #1 [ASSIGN]
0003: T0 <-- V0 MUL #3
0004: RETURNVALUE T0
```

`TCC_DISABLE_PASS=cond`, `TCC_DISABLE_PASS=ra:cond`, `TCC_DISABLE_PASS=ssa:cond`, `TCC_DISABLE_PASS=flat:cond`, and `TCC_DISABLE_PASS=<every gated pass>` at `-O0` all still produced the wrong output. No pass name makes the program correct; there is no pass-disabled `-O1` result because the judge stops at `o0`.

## Root cause
`source/frontend/gen/expr/cond.c`, `expr_landor`, line 120, reached through the supposedly unreachable branch at lines 126-130. `condition_3way()` has already classified `-0.0f` as false for the logical operator by casting it to `VT_BOOL`, but `expr_landor` recomputes `const_val` from the original constant's raw `vtop->c.i`; for `-0.0f` that representation is nonzero even though the logical value is zero, so line 129 pushes `1`. Missing condition: line 120 must use the same normalized logical value as `condition_3way()`—or otherwise restrict this fast path to integer constants—so a final constant is neutral for `||` only when its logical value is 0.

## Regression lock
None.

## Likely fix
- Use the three-way value already computed by `condition_3way()` for the final constant, or recast a duplicate to `VT_BOOL` before testing neutrality, and keep line 122 as an assertion that the constant is neutral. Cost: S; add focused tests for `-0.0f`, `0.0f`, `1.0f`, integer `0`/`1`, and run the existing self-host checks.
- Alternatively, normalize classified constants to `VT_BOOL` in the shared constant-condition path so later `expr_landor` code never sees a floating raw representation as an integer truth value. Cost: M; it touches shared value-stack/frontend callers and needs broader frontend regression coverage.

Not verified (no compiler change made).

**Fix complexity:** S

## Missing evidence
No missing evidence blocks this root cause. Not obtained: an `-O1` or pass-disabled `-O1` comparison; the judge (`scripts/review_pipeline.py eval`) would be the tool for that, but it reports `o0` and stops for this program. Also not obtained: a value-stack/SValue dump after `condition_3way()`; none of the listed tools prints the value stack, while `-dump-ir`, `-dump-ir-passes`, and `TCC_IR_EXEC_DUMP` print IR. The target note in the evidence supplies the deciding fact that `vtop->c.i != 0` for `-0.0f`.

## Full program
```c
// target: expr_landor - condition 7 - -0.0f is false for condition_3way (neutral for ||) but vtop->c.i != 0, so line 120 computes const_val == 1 != i and takes the "unreachable" branch that pushes 1.
#include <stdio.h>

__attribute__((noinline)) int f1(int x) { return x || -0.0f; }
__attribute__((noinline)) int f2(int x, int y) { return x || y || -0.0f; }
__attribute__((noinline)) int f3(int x) { int r = x || -0.0f; return r * 3; }

int main(void) {
  printf("%d %d\n", f1(0), f1(1));         /* 0 1 */
  printf("%d %d\n", f2(0, 0), f2(0, 1));  /* 0 1 */
  printf("%d %d\n", f3(0), f3(1));         /* 0 3 */
  return 0;
}
```
