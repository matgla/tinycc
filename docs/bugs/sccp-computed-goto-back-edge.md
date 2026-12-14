# ssa:sccp: a slot written in a loop closed by `goto *p` keeps its first value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (second reading of the card of `tcc_ir_detect_loops`) · **Reported by:** claude-opus-5-5

## Summary

`tcc_ir_detect_loops` knows only JUMP and JUMPIF back edges. `ssa:sccp` takes "in no reported loop" as a proof that no later
trip writes the slot. A bytecode interpreter with threaded dispatch is enough. Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(const unsigned char *p,int k){
  static void *t[]={&&add,&&set,&&out};
  int a[4]; int s=0; a[0]=5;a[1]=1;a[2]=2;a[3]=3;
  goto *t[*p++];
add: if(a[0]==5) s+=1; else s+=100; goto *t[*p++];
set: a[0]=7; goto *t[*p++];
out: return s+a[k&3];
}
int main(void){static const unsigned char c[]={0,1,0,0,2};printf("%d\n",f(c,1));return 0;}
```

202 at -O0 and in clang, **4** at -O1, -O2 and -Os. Right with `TCC_DISABLE_PASS=ssa:sccp`.
The IR interpreter cannot help: it does not support IJUMP.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. clang with `-fsanitize=undefined,address` is silent.

## Root cause

`source/opt/ssa/scalar/sccp.c`, `sccp_loop_clobbers_slot` and `sccp_loop_writes_slot_between`, as in
[the loop cap case](sccp-loop-cap-hides-slot-write.md). `sccp_has_asm_goto_back_edge` is the same hole, closed for `asm goto`
only; IJUMP is not looked at.

A SWITCH_TABLE whose target lies before it would be the same. Not reproduced: in the programs tried, each `goto top` of a case
kept its JUMP.

## Regression lock

None.

## Likely fix

The CFG question of the loop cap report. Smaller: in `sccp_resolve_stack_load_raw` answer BOTTOM when the function has an IJUMP
(`IR_FN_IJUMP`), or a SWITCH_TABLE target at or before the table.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: sccp_resolve_stack_load_raw / sccp_loop_clobbers_slot in opt/ssa/scalar/sccp.c only need to answer BOTTOM when the function has IR_FN_IJUMP (or a SWITCH_TABLE target at or before it), as the asm-goto case already does.)

## Second way: a loop closed only by a switch table

Found 2026-12-08 (Sonnet review of `sccp_resolve_stack_load_raw`); Reported by: Sonnet 5.5 (Claude Code) (program),
claude-opus-5-5 (verification). This is the SWITCH_TABLE case the report above names as "not reproduced".

A `switch` state machine whose `goto L` (or `continue`) is threaded to the dispatch, which is laid out below the case
bodies: the only back edge left is the SWITCH_TABLE. `tcc_ir_detect_loops` (`source/opt/flat/loop/loop_detect.c:138`)
records JUMP/JUMPIF back edges only, so `sccp_loop_clobbers_slot` (`sccp.c:978`) finds no loop through the load, and the
linear scans of lines 1020/1022 do not reach the case body laid out after the load.

```c
#include <stdio.h>
__attribute__((noinline)) void g(int *p) { p[0] += 0; }
__attribute__((noinline)) int f(int k)
{
  int a[2];
  int r;
  a[0] = 0;
  g(a);
  a[1] = 1;
L:
  switch (k) {
  case 1: r = a[1]; return r * 10 + a[0];
  case 0: a[1] = 5; k = 1; goto L;
  case 2: return 2;
  case 3: return 30;
  case 4: return 400;
  case 5: return 7;
  case 6: return 9;
  }
  return -1;
}
int main(void)
{
  printf("%d\n", f(0));
  printf("%d\n", f(1));
  return 0;
}
```

| build | output |
|---|---|
| clang, gcc, tcc -O0 | `50 10` |
| tcc -O1, -O2, -Os | `10 10` |
| tcc -O1 `TCC_DISABLE_PASS=ssa:sccp` | `50 10` |

IR at -O1 (after `ssa_phi`): `0003: StackLoc[-8] <-- #1` (entry block), `0004: JMP to 17`, the load `0005: T2 <-- StackLoc[-8]`,
the write `0009: StackLoc[-8] <-- #5`, `0011: JMP to 17` (forward), `0019: SWITCH_TABLE`, `targets=[9,5,12,...]`.
After `ssa:sccp`: `0005: T2 <-- #1`. A `for (;;) switch (k)` with `continue` (pack `out/t.c`) gives `10 10 456` for
`50 10 496` the same way.

Likely fix as above: a SWITCH_TABLE target at or before the table counts as a back edge (in loop detection, or BOTTOM in
`sccp_resolve_stack_load_raw` like asm goto). That is the usual switch layout, so a cycle test through the table costs
fewer folds than a blanket BOTTOM.
