# `dead_vla_struct` deletes volatile loads folded into ADD/AND next to a dead VLA

**Status:** open · **Severity:** correctness (miscompile: volatile access removed) · **Found:** 2026-12-08 (Sonnet review of `sweep_orphan_tmp_defs`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a function with a dead VLA, `sweep_orphan_tmp_defs` removes every whitelisted op (ASSIGN, ADD, AND, ...) whose
TEMP result is unused, by opcode alone. An op whose source is a volatile lvalue (`*p + 1`, `reg & 4` with `p`/`reg`
volatile) is a load from volatile memory; C requires it to be performed, but the pass NOPs it. Without the VLA the
pass does not run and the loads stay.

## Reproducer
`out/v.c`:
```c
#include <stdio.h>
volatile int reg = 3;
__attribute__((noinline)) void f(int n, int v, volatile int *p)
{
  int vla[n];
  vla[0] = v;
  *p + 1;
  reg & 4;
}
int main(void) { f(4, 2, &reg); printf("%d\n", reg); return 0; }
```
Not observable in a hosted run (judge `same`: the output does not depend on the read); shown by disassembly of `f`
(`armv8m-tcc -ccompat -w -O<n> -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -c`):

| build | `f` |
|---|---|
| tcc -O0 | both loads: `ldr r2, [r0]` (`*p`), `ldr.w r3, [r9]; ldr r1, [r3]` (`reg`) |
| tcc -O1, -O2, -Os | `bx lr` only, both loads gone |
| tcc -O1, `TCC_DISABLE_PASS=dead_vla_struct` | both loads present |
| tcc -O1, `out/v_novla.c` (`int vla[4]`) | both loads present |

IR (`-dump-ir-passes`, out/v.dump): before `dead_vla_struct`, `T4 <-- T3***DEREF*** ADD #1` and
`T5 <-- GlobalSym(reg)***DEREF*** AND #4`; after it both are NOP.

## Root cause
Pass: dead_vla_struct (`source/opt/flat/dce/dead_vla.c`, `sweep_orphan_tmp_defs`, line 264).
Line 347 filters only by opcode through `op_is_side_effect_free_tmp_def` (line 240, whose comment says a LOAD is left
out for volatile reads), and the dest checks (349-358) look only at the result; a src1/src2 that is a volatile lvalue
is not checked. That this sweep, and not the VLA removal of the same pass, drops the two ops is read from the code
(only the sweep removes ADD/AND by use count).
Missing condition: an op removed as side-effect free must have no volatile lvalue operand (and arguably no lvalue
operand that can fault).

## Regression lock
none

## Likely fix
In the sweep, skip `q` when src1 or src2 is an lvalue and `tcc_ir_access_is_volatile` (or any deref) holds.

**Fix complexity:** S
