# ra:redundant_cmp deletes a CMP whose operand carries a barrel shift the earlier CMP does not

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of ssa_opt_loop_rotate) · **Reported by:** claude-sonnet-5-5

## Summary
`rcmp_can_drop` (source/opt/flat/dce/redundant_cmp.c:65-83) treats two CMPs as the same compare when
their src1 and src2 operands are equal. A CMP's barrel-shift fusion (`cmp i, n lsl #1`) is not in the
operands but in a side table keyed by `orig_index`, so `CMP V1,P0 (lsl #1)` followed by `CMP V1,P0`
looks like a repeated compare and the second is turned into a NOP. The branch then reads the flags of
the shifted compare.

## Reproducer
Program: ~/.cache/tinycc-review/batch2/ssa_opt_loop_rotate/out/e2.c (straight line), and out/e1.c (same
effect in a loop, where ssa:loop_header_dup makes the second CMP).

```c
__attribute__((noinline)) int p(int i, int n) {
  if (i > 2 * n) return 1;
  if (i != n) return 2;
  return 3;
}
// p(5,5): want 3
```

Output (main prints p(5,5) p(7,5) p(11,5), then the unsigned `i > (n << 2)` twin q):
- hosts and tcc -O0: `3 2 1` / `3 2 1`
- tcc -O1, -O2, -Os: `2 2 1` / `2 2 1`
- TCC_DISABLE_PASS=ra:redundant_cmp: no difference from -O0 (judge verdict "missed", not "hit")

e1.c: `while (i != n) { s += i; i += k; if (i > 2*n) break; }` with n=12, k=3 returns 8424, want 1812.

## Root cause
Pass ra:redundant_cmp, tcc_ir_opt_redundant_cmp, fall-through edge (redundant_cmp.c:249-260) calling
rcmp_can_drop (line 65): compares only the operands, never the barrel-shift / other orig_index-keyed
annotations of the two CMPs. Missing condition: the two CMPs must have the same orig_index-keyed
annotations (or neither has one).

## Regression lock
none

## Likely fix
In rcmp_can_drop return 0 when either CMP has a barrel-shift (or other side-table) annotation that the
other lacks / differs in; use the same lookup that codegen of CMP uses.

**Fix complexity:** S

## Full program

```c
#include <stdio.h>
__attribute__((noinline)) int p(int i, int n) {
  if (i > 2 * n) return 1;
  if (i != n) return 2;
  return 3;
}
__attribute__((noinline)) int q(unsigned i, unsigned n) {
  if (i > (n << 2)) return 1;
  if (i == n) return 3;
  return 2;
}
int main(void) {
  printf("%d %d %d\n", p(5, 5), p(7, 5), p(11, 5));
  printf("%d %d %d\n", q(5, 5), q(7, 5), q(21, 5));
  return 0;
}
```

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output.
