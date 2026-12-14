# ssa:dead_loop takes a loop that runs zero times for one that runs: `unsigned i = 7; while (i > 7) ...`, `i = 0xfffffff0u; while (i < 7)`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (verifying the card of `rewrite_loop_exit_phis_guarded`) · **Reported by:** claude-opus-5-5

## Summary

`analyze_loop_entry` decides from the start value and the bound whether the loop runs at least once. Two mistakes: `init == bound`
counts as "runs" for a loop that is left on `<=`, and unsigned values are compared as signed ones. The loop is then deleted and the
variables get the values of a trip that never happens. Wrong code at -O2 and -Os, when the bound becomes a constant only after
`ssa:sccp` has run (a constant known earlier is folded there).

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(unsigned x)
{
  unsigned b = 7 + ((x ^ x) & 3);      /* 7, known only after ssa:sccp has run */
  unsigned i = 7;
  int a = 5;
  while (i > b) { a = 9; i = i - 1; }
  return a;
}
int main(void) { printf("%d\n", f(3)); return 0; }   /* 5: the loop never runs */
```

`5` at -O0, -O1 and in clang; **`9`** at -O2 and -Os. The second mistake:

```c
#include <stdio.h>
/* 7 > 4294967295 is false: the loop never runs */
__attribute__((noinline)) int f(unsigned x)
{ unsigned b = 0xffffffffu - ((x ^ x) & 3); unsigned i = 7; int a = 5; while (i > b) { a = 9; i = i - 1; } return a; }
/* 4294967280 < 7 is false */
__attribute__((noinline)) int g(unsigned x)
{ unsigned b = 7 + ((x ^ x) & 3); unsigned i = 0xfffffff0u; int a = 5; while (i < b) { a = 9; i = i + 1; } return a; }
int main(void) { printf("%d %d\n", f(3), g(3)); return 0; }
```

`5 5` at -O0, -O1 and in clang; **`5 9`** at -O2 and -Os. `f` is the mirror image and comes out right; why was not looked at.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O2"`. clang with `-fsanitize=undefined,address` is silent. Right with `TCC_DISABLE_PASS=ssa:dead_loop`;
`TCC_IR_EXEC=200` names that pass.

## Root cause

`source/opt/ssa/loop/dead_loop.c`, `analyze_loop_entry`, 411-422. The first program before and after the pass:

```
0005: CMP T3,#7                       0005: NOP
0006: JMP to 10  if "<=U"             0006: JMP to 10
0011: RETURNVALUE T4                  0011: RETURNVALUE #9
```

Line 420: for an exit on `<=` (0x9e, 0x96) going down `proven_runs = (init_val >= bound)`; the loop is entered when init > bound.
Line 419 has the opposite slip and is only too careful: an exit on `<` is entered when init >= bound.

Missing conditions: **the entry test, evaluated on the two constants, is true**, and **0x92, 0x93, 0x96 and 0x97 compare as
unsigned, at the width of the CMP**.

## Regression lock

None.

## Likely fix

Do not list tokens per direction: evaluate `entry_tok` on (init_val, bound_val), truncated to the width of the CMP, with the helper
that folds a CMP of two constants.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: Replace the token lists at dead_loop.c:411-422 in analyze_loop_entry by evaluating entry_tok on (init_val, bound_val) at the CMP width with the existing constant-CMP fold helper.)
