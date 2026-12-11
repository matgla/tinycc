# known_bits keeps a slot's constant over a call when the slot's address escapes later in the loop body

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `kb_cmp_fold_lval_operands`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)
**Fix complexity:** M

## Summary
`stack_addr_escaped` is set when the linear scan reaches the escaping instruction. A call that comes earlier in the
text but later in execution (next loop iteration) does not invalidate the slots, so a compare after it is folded.

## Reproducer
```c
#include <stdio.h>
int *gp;
__attribute__((noinline)) void h(int i) { if (gp) *gp = 100 + i; }
__attribute__((noinline)) int f(int x, int n) {
  int a[2];
  int r = 0;
  a[0] = x;
  for (int i = 0; i < n; i++) {
    a[1] = 5;
    h(i);
    if (a[1] == x) r += 1; else r += 10;
    gp = &a[1];
  }
  gp = 0;
  return r + a[0];
}
int main(void) { printf("%d %d\n", f(5, 3), f(101, 3)); return 0; }
```
`out/n.c`:

| build | output |
|---|---|
| hosts (gcc, clang), tcc -O0 | `26 122` |
| tcc -O1, -O2, -Os | `8 131` |
| tcc -O1, `TCC_DISABLE_PASS=known_bits` | `26 122` |
| tcc -O1, `TCC_DISABLE_PASS=gen:kb_cmp` | `26 122` |
| tcc -O1, `TCC_DISABLE_PASS=sl_forward` | `8 131` |

## Root cause
Pass: `known_bits` (generator `kb_cmp`; disabling either alone fixes the program).
`source/opt/flat/scalar/known_bits.c`: `kb_call` (line 1612) tests `stack_addr_escaped` (line 1622), which only holds
escapes seen so far in instruction order (set at 1527, 1621, 1642). The fold is in `kb_cmp_fold_lval_operands`
(line 1719).

The order argument (escape recorded only when the scan reaches `gp = &a[1]`) is read from the code, not from a dump: an inference.

Missing condition: a call invalidates a slot whose address may have escaped on ANY path that reaches the call, back
edges included.

## Regression lock
none

## Likely fix
Compute `stack_addr_escaped` for the whole function in `kb_begin` (any stack address stored, passed to a call, or
SET_CHAIN) instead of during the scan.
