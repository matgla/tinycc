# ssa:bounds_iv folds a compare in a loop that an `asm goto` enters in the middle

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verification of the card of `tcc_ir_detect_loops`) · **Reported by:** claude-opus-5-5

## Summary

`ssa:bounds_iv` proves `i < n` from the loop's entry and back edge. It looks for other ways into the loop, but not for `asm goto`. Wrong code
at -O1, -O2 and -Os. The same missing case as in [the global load hoist](licm-global-load-ignores-asm-goto-entry.md).

## Reproducer

```c
#include <stdio.h>
#ifdef __arm__
#define J "b.w %l0"
#else
#define J "jmp %l0"
#endif
__attribute__((noinline)) int f(int n, int k)
{
  int s = 0, i = 20;
  if (k) asm goto(J : : : : mid);
  i = 0;
  if (i < n) do { s += 2; mid: if (i < n) s += 1; else s += 100; i++; } while (i < n);
  return s;
}
__attribute__((noinline)) int g(int n, int k)
{
  int s = 0, i = 20;
  if (k) asm goto(J : : : : mid);
  i = 0;
  do { s += 2; mid: if (i < 8) s += 1; else s += 100; i++; } while (i < 8);
  return s;
}
int main(void) { printf("%d %d %d %d\n", f(3, 0), f(3, 1), g(3, 0), g(3, 1)); return 0; }
```

`9 100 24 100` at -O0 and with gcc, **`9 1 24 1`** at -O1, -O2 and -Os. Right with `TCC_DISABLE_PASS=ssa:bounds_iv`.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`.

## Root cause

`source/opt/flat/loop/bounds_iv.c`, `biv_entered_from_outside` (243): JUMP, JUMPIF, IJUMP and SWITCH_TABLE, no INLINE_ASM. `f` before the pass:

```
0004: VReg? <-- #0                the asm goto, to 9
0005: V1 <-- #0 [ASSIGN]
0006: CMP V1,P0
0007: JMP to 18  if ">=S"
0008: V0 <-- V0 ADD #2
0009: CMP V1,P0                   NOP after the pass
0010: JMP to 13  if ">=S"         NOP after the pass
```

Missing condition: **no `asm goto` outside the loop names a label in `(start, end]`**. `loop_rotate.c:88` refuses the whole function, so the loop
must be written as `do ... while`. A non-local `goto` is no problem: it is lowered to a JUMPIF at the function's entry, which the test sees.

`biv_jumped_to` (225) has no asm case either: it can clear `is_jump_target` of a label. Not attacked.

## Regression lock

None.

## Likely fix

Return at once when `ir->func_has_asm_goto`, as `loop_rotate.c` does, or ask `tcc_ir_asm_goto_target` in both helpers.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: biv_entered_from_outside in bounds_iv.c only needs to bail out on asm goto (func_has_asm_goto or tcc_ir_asm_goto_target).)
