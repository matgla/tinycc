# noreturn_collapse replaces a function by `b .` although a switch-table entry leaves it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_noreturn_collapse`, judged "hit") · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`tcc_ir_opt_noreturn_collapse` (-O2, -Os) turns a body into an endless loop when it has no return, no call and no
way out through a `JUMP`/`JUMPIF`. It never looks at the entries of a `SWITCH_TABLE`. A `case` label placed after the
endless loop is an entry that points one past the last instruction, which is the function's return. The function
becomes `b .` and the call that should have returned hangs.

## Reproducer

`s4.c` (judge verdict: hit)

```c
#include <stdio.h>
unsigned g;
__attribute__((noinline)) void f(int k)
{
  switch (k) {
  case 0: g = 1; /* fall through */
  case 1: g += 2; /* fall through */
  case 2: g += 3; /* fall through */
  case 3: g += 4; /* fall through */
  case 4: g += 5; /* fall through */
  default:
    for (;;) { g++; }
  case 5:
    ;
  }
}
int main(void)
{
  f(5);
  printf("g=%u\n", g);
  return 0;
}
```

| level | output |
| --- | --- |
| clang, gcc, tcc -O0, tcc -O1 | `g=0` |
| tcc -O2, -Os | nothing: `f` is `mov r4, r0; b .` and `main` hangs |

IR at the pass (n = 16, `ra:redundant_cmp`):

```
0001: JMP to 12  if ">U"        default -> the loop
0002: VReg? <-- P0 SWITCH_TABLE #0
...
0015: JMP to 12                  last live op: backward JUMP
SWTAB 0: min=0 max=5 default=12 targets=[3,4,6,8,10,16]     case 5 -> 16 == n
```

No other known bug applies; `dead-pre-inf-ignores-fall-off-return.md` is the same kind of mistake in another pass
(`body_essential.c`), and does not touch this one.

## Root cause

`source/opt/flat/dce/noreturn_collapse.c: tcc_ir_opt_noreturn_collapse`, lines 86-91 and 163-173. `SWITCH_TABLE` and
`SWITCH_LOAD` only set `has_jump`. The check "any JUMP/JUMPIF whose target lands past the last live op"
(`nc_jump_exits`, lines 163-173) reads `tcc_ir_op_dest_imm` of JUMP/JUMPIF only. The targets in
`ir->switch_tables[id].targets[]` and `.default_target` are not read.

Missing condition: no entry or default of a SWITCH_TABLE (or SWITCH_LOAD) may point past the last live op.

## Regression lock

none

## Likely fix

In the second loop (line 163) add a branch for `TCCIR_OP_SWITCH_TABLE`: take `id = tcc_ir_op_src2_imm(ir, q)`, and for
every `targets[m]` and `default_target` of `ir->switch_tables[id]` return 0 when `nc_jump_exits(ir, n, last_idx, t)`
(the same loop as `dce.c` lines 92-106). A `SWITCH_LOAD` that `switch_to_data` produced needs the same test, or the pass
should bail out when it meets one.

**Fix complexity:** S
