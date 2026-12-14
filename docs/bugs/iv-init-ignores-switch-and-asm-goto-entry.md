# find_induction_vars_ex: a `switch` or `asm goto` that enters the loop at its top skips the counter's init

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verification of the card of `try_eliminate_loop`) · **Reported by:** claude-opus-5-5

## Summary

The init found in front of a loop is taken for the value on every way in. Branches past it are searched among JUMP and JUMPIF only.
A jump table or an `asm goto` whose target is the loop's first instruction is not seen. Wrong code at -O2 and -Os, plain C.

## Reproducers

```c
#include <stdio.h>
#define NI __attribute__((noinline))
#define CASES case 0: return 1; case 2: return 5; case 3: return 6; case 4: return 8; case 5: return 11;
NI int g(int k) { int i = 90;  switch (k) { CASES case 6: i = 0; case 1: do i += 7; while (i < 100); }  return i; }
NI int h(int k) { int i = 900; switch (k) { CASES case 6: i = 0; case 1: do i += 7; while (i < 1000); } return i; }
int main(void) { printf("%d %d %d %d\n", g(1), g(6), h(1), h(6)); return 0; }
```

```c
#include <stdio.h>
#ifdef __arm__
#define J "b.w %l0"
#else
#define J "jmp %l0"
#endif
__attribute__((noinline)) int h(int k)
{
  int i = 900;
  if (k) goto a;
  __asm__ goto(J :::: b);
a: i = 0;
b: do i += 7; while (i < 1000);
  return i;
}
int main(void) { printf("%d %d\n", h(0), h(1)); return 0; }
```

| program | clang, -O0, -O1 | -O2, -Os |
|---|---|---|
| 1 | `104 105 1005 1001` | **`105 105 1001 1001`** |
| 2 | `1005 1001` | **`1001 1001`** |

`h` goes wrong in `ssa:loop_unroll` (`try_eliminate_loop`), `g` in `ssa:loop_const_sim`, and with that pass disabled in
`ssa:loop_unroll`; program 1 is right with `TCC_DISABLE_PASS=ssa:loop_const_sim,ssa:loop_unroll`. `TCC_IR_EXEC=200` names both passes.

`h` of program 1 before `ssa:loop_unroll`:

```
0009: V0 <-- #0 [ASSIGN]              case 6, taken for the init
0010: V0 <-- V0 ADD #7                case 1 enters here with V0 = 900
0012: JMP to 10  if "<S"
SWTAB 0: min=0 max=6 default=13 targets=[4,10,5,6,7,8,9]
```

## Root cause

`source/opt/flat/loop/iv_analysis.c`, `find_induction_vars_ex`, 126-140: the scan for branches past the init knows JUMP and JUMPIF.
The `is_jump_target` stop (104-120) starts at the preheader, so it does not see a target that is the loop's first instruction, where
the flag is set by the back edge anyway. A loop rotated behind a guard is right: the target is then the guard, in front of the loop.
`goto *p` is right: `lcs_mark_headers` (`loop_cand.c`) drops a loop with a label block.

Missing condition: **no entry of a switch table and no `asm goto` target lies in (init, loop end]**.

## Regression lock

None.

## Likely fix

In the same scan, look at the targets and the default of each SWITCH_TABLE, and at `tcc_ir_asm_goto_target` of each INLINE_ASM,
outside the loop. Refuse IJUMP in the function, as the other callers have no `lcs_mark_headers`. The same gap as in
[bounds-iv-ignores-asm-goto-entry](bounds-iv-ignores-asm-goto-entry.md).

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: the init_bypassed scan in find_induction_vars_ex (opt/flat/loop/iv_analysis.c, 126-140) only needs to inspect SWITCH_TABLE targets/default and asm-goto targets as well.)
