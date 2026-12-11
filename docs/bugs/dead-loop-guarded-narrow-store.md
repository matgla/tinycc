# ssa:dead_loop stores one byte of a word: `unsigned char a = 3; while (i < n) a = 200, i++; arr[k] = a;`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (second reading of the card of `rewrite_loop_exit_phis_guarded`) · **Reported by:** claude-opus-5-5

## Summary

A loop that only sets a narrow variable to a constant becomes a SELECT. Every use of the variable after the loop is then
replaced by an operand of the **variable's** width. The width of a STORE_INDEXED value operand is the width of the store, so a
word store becomes `strb` or `strh` and the rest of the word keeps its old bytes. Wrong code at -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
unsigned arr[2];
__attribute__((noinline)) void f(int n, int k)
{
  unsigned char a = 3;
  int i = 0;
  while (i < n) { a = 200; i = i + 1; }
  arr[k] = a;
}
int main(void)
{
  arr[0] = arr[1] = 0xaaaaaaaau;
  f(0, 0);
  f(3, 1);
  printf("%x %x\n", arr[0], arr[1]);   /* 3 c8 */
  return 0;
}
```

`3 c8` at -O0, -O1, in gcc and clang; **`aaaaaa03 aaaaaac8`** at -O2 and -Os. The same with `signed char`, `short`,
`unsigned short` and `_Bool`, and for a member behind a pointer (`p->b = a`).

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O2"`. clang with `-fsanitize=undefined,address` is silent. Right with `TCC_DISABLE_PASS=ssa:dead_loop`;
`TCC_IR_EXEC=200` names that pass.

## Root cause

`source/opt/ssa/loop/dead_loop.c`, `rewrite_loop_exit_phis_guarded`, 862 and 869: `new_op` has the phi's btype and
`dl_subst_uses(..., adopt_width = 0)` installs it verbatim.

Missing condition: **the replaced operand keeps the width and the sign of the use**. `rewrite_loop_exit_phis` (546) has it, since
fuzz seed bitfield:310, `tests/ir_tests/385_fuzz_dead_loop_imm_store_width.c`; the guarded arm was left out.

## Regression lock

None. Test 385 covers the arm for a proven trip count only.

## Likely fix

Take btype and is_unsigned from the operand that is replaced, at both call sites. `ssa_cprop_imm_for_use` does exactly that and does
not look at the tag; the `adopt_width` parameter can then go.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: rewrite_loop_exit_phis_guarded in opt/ssa/loop/dead_loop.c only needs to take btype/is_unsigned from the replaced operand (as rewrite_loop_exit_phis does), e.g. via ssa_cprop_imm_for_use.)
