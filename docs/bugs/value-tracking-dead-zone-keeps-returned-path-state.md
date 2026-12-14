# value_tracking carries constants from a returned block into the block after its dead jump

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_opt_value_tracking__timed`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
After RETURNVALUE, `vt_step_gen_boundary` enters a "dead zone" and does not clear the state at the next non-merge instruction.
When the dead `JMP` after the return survives (seen with `asm goto` or `goto *p` in the function), the next instruction is the
target of the `if` branch. It is live, has one predecessor, and gets the constants of the block that returned.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int h(int c, int v){ int x = v; int *p = &x; asm goto("" :::: Z); if (c) { *p = 2; return x; } return x + 100; Z: return 0; }
int main(void){ printf("%d\n", h(0,9)); printf("%d\n", h(1,9)); return 0; }
```
`out/ag1.c` (judge `hit`); `out/dz2.c` has it with `asm goto` and with `goto *t` (both functions wrong).

| | output |
|---|---|
| hosts, tcc -O0 | `109`, `2` |
| tcc -O1, -O2, -Os | `102`, `2` |
| tcc -O1, -O2, -Os, `TCC_DISABLE_PASS=value_tracking` | `109`, `2` |

Without the `asm goto` (same function otherwise), -O1 is right (`109`, `2`): DCE removes the dead jump. With
`TCC_DISABLE_PASS=dce` it prints `102`, `2`; with `TCC_DISABLE_PASS=dce,value_tracking` it is right again.

## Root cause
Pass: `value_tracking`.
`source/opt/flat/scalar/value_tracking.c: vt_step_gen_boundary`, lines 1194-1199. "Not a merge point" is taken to mean
"still dead", but a block with one jump predecessor is live and its predecessor is not the previous instruction.

Missing condition: **state flows from the previous instruction only if control can, so a jump target after a return starts with no facts.**

## Regression lock
None.

## Likely fix
Remove the `vt_in_dead_zone` exception, or clear whenever instruction `i` is a jump or switch target.

**Fix complexity:** S
