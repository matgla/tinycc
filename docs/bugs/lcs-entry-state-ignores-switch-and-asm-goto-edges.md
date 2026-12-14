# lcs_init_var_state: a `switch` or `asm goto` that enters the loop skips a pre-loop def the simulation takes as the entry value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `lcs_generic_loop_is_stack_local`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`ssa:loop_const_sim` seeds the simulation with the last constant def in front of the loop. Edges that bypass that def
are looked for among JUMP and JUMPIF only. A jump table target or an `asm goto` label at the loop's first instruction is
not seen. Wrong code at -O2 and -Os, plain C. The loop here has no induction variable (`x += x`), so
`find_induction_vars_ex` plays no part: this is not [iv-init-ignores-switch-and-asm-goto-entry], which is the same gap
in another function.

## Reproducer

```c
#include <stdio.h>
#define CASES case 0: return 1; case 2: return 5; case 3: return 6; case 4: return 8; case 5: return 11;
__attribute__((noinline)) static int g(int k){ int x=1;
 switch(k){ CASES case 6: x=7; case 1: while(x<100) x+=x; }
 return x; }
__attribute__((noinline)) static int h(int k){ int x=1;
 switch(k){ CASES case 6: x=7; case 1: do x+=x; while(x<100); }
 return x; }
int main(void){ int r=g(1); printf("%d\n",r); r=g(6); printf("%d\n",r); r=h(1); printf("%d\n",r); r=h(6); printf("%d\n",r); return 0; }
```

| hosts, -O0, -O1 | -O2, -Os |
|---|---|
| `128 112 128 112` | **`112 112 112 112`** |

Right with `TCC_DISABLE_PASS=ssa:loop_const_sim` at -O2 and -Os (QEMU, `tcc_run`, verified).

`asm goto` form (ARM; `out/asmgoto.c`):

```c
#include <stdio.h>
__attribute__((noinline)) static int g(int k){ int x=1;
#ifdef __arm__
 __asm__ goto("cmp %0, #0\n bne %l1" : : "r"(k) : "cc" : skip);
 x=7;
#else
 if(!k) x=7; else goto skip;
#endif
 skip:
 while(x<100){ x += x; } return x; }
int main(void){ int r=g(0); printf("%d\n",r); r=g(1); printf("%d\n",r); return 0; }
```

Want `112 128`, -O2/-Os give `112 112` (also the `g` lines of out/i.c). With `ssa:loop_const_sim` off it gives `112 106`
(`ssa:loop_unroll_midexit`, see mx-entry-ignores-asm-goto-to-header); right with both off.

IR of `g` of the first program after the pass:

```
0009: V0 <-- #7 [ASSIGN]       case 6
0010: V0 <-- #112 [ASSIGN]     case 1 lands here with x = 1
SWTAB 0: min=0 max=6 default=14 targets=[4,10,5,6,7,8,9]
```

## Root cause

Pass: ssa:loop_const_sim. `source/opt/flat/loop/const_sim.c`, `lcs_init_var_state`, lines 1116-1124: `real_pre_target` is built from JUMP and
JUMPIF only, so the demotion at lines 1131-1139 does not happen for SWITCH_TABLE targets or `asm goto` labels.

Missing condition: no edge of any kind (switch table entry or default, `asm goto` label) enters between a seeding def
and the loop's first instruction.

## Regression lock

None.

## Likely fix

Mark in `real_pre_target` the targets and default of every SWITCH_TABLE and the `tcc_ir_asm_goto_target` of every
INLINE_ASM that lies in front of the loop.

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `lcs_init_var_state`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

Defs before a join are demoted only when the join is the target of a JUMP or JUMPIF. A loop entered by a jump table entry or by an
`asm goto` label keeps the constant of a def that this edge skips. Related to `iv-init-ignores-switch-and-asm-goto-entry`
(the same gap for the counter's init in `find_induction_vars_ex`); fixing that one does not fix this: here the value is not the counter.

## Reproducer

`out/sw.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int f(unsigned c) {
  int x = 1, s = 0, i;
  switch (c) {
  case 0: x = 5;
  case 1:
    for (i = 0; i < 4; i++) s += x;
    return s;
  case 2: return 7;
  case 3: return 9;
  case 4: return 11;
  case 5: return 13;
  default: return -1;
  }
}
int main(void) { printf("%d\n", f(0)); printf("%d\n", f(1)); return 0; }
```

| | output |
|---|---|
| hosts, tcc -O0, -O1 | `20 4` |
| tcc -O2, -Os | **`20 20`** |
| tcc -O2, `TCC_DISABLE_PASS=ssa:loop_const_sim` | `20 4` |

IR after `ssa:loop_const_sim` (-O2): `0009: V1 <-- #20 [ASSIGN]`, `SWTAB 0: ... targets=[5,6,17,18,19,20]` (case 1 enters at 6, after `V0 <-- #5` at 5).

`out/ag.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int c) {
  int x = 1, s = 0, i;
#ifdef __arm__
  __asm__ goto("cmp %0, #0\n\tbeq %l[L]" : : "r"(c) : "cc" : L);
#else
  if (c == 0) goto L;
#endif
  x = 5;
L:
  for (i = 0; i < 5; i++) s = (s ^ (s << 1)) + x;
  return s;
}
int main(void) { printf("%d\n", f(0)); printf("%d\n", f(1)); return 0; }
```

| | output |
|---|---|
| hosts, tcc -O0, -O1 | `41 349` |
| tcc -O2, -Os | **`349 349`** |
| tcc -O2, `TCC_DISABLE_PASS=ssa:loop_const_sim` | `41 349` |

## Root cause

Pass: `ssa:loop_const_sim` (shown by the disabling runs above).

`source/opt/flat/loop/const_sim.c`, `lcs_init_var_state`, 1114-1124 (`real_pre_target` is built from JUMP and JUMPIF only) and the demotion test at 1132.

Missing condition: every edge that enters the pre-loop region or the loop's first instruction, including switch table entries, the
default and `asm goto` targets, demotes the defs it can skip.

## Regression lock

None.

## Likely fix

In the 1116 loop also mark the targets of each SWITCH_TABLE and the `tcc_ir_asm_goto_target` of each INLINE_ASM. IJUMP was not
shown to reach the function; refuse it too.

**Fix complexity:** S
