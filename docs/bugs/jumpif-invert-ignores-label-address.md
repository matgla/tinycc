# jumpif_invert NOPs a JUMP whose label `goto *p` reaches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (blind review of tcc_ir_opt_jumpif_invert) · **Reported by:** claude-sonnet-5-5

## Summary
`tcc_ir_opt_jumpif_invert` turns `JUMPIF a; JUMP b; a:` into `JUMPIF !cond b` and NOPs the JUMP. It first checks that no
JUMP, JUMPIF or switch-table entry lands on the instructions between the JUMPIF and the JUMP. A label whose address is
taken (`&&B`, reached by `goto *p`) is none of these. When it sits on the JUMP (the statement before it was removed as
dead), the indirect jump now lands on `a`, past the `goto`.

## Reproducer
Program: ~/.cache/tinycc-review/batch2/tcc_ir_opt_jumpif_invert/out/c8.c (-O1, -O2, -Os; -O0 and gcc/clang agree)

```c
volatile int sink;
__attribute__((noinline)) int h(int a, int b, int sel){
  void *p = &&B;
  int r = 0, dead = 0;
  if (sel) goto *p;
  r = 3;
  if (a < b) { B: dead = a * 3; goto D; }
  r += 10;
  sink = r;
  D: r += 1000;
  return r + (dead & 0);
}
```
h(a, b, 1) must be 1000. -O0/host: 1000. -O1, -O2, -Os: 1010 (`r += 10` runs; `goto D` is gone).

## Root cause
source/opt/flat/cfg/jumpif_invert.c: tcc_ir_opt_jumpif_invert, lines 57-78 (the `targeted` scan). It looks at JUMP, JUMPIF
and switch tables only. Label addresses used by IJUMP are not edges it knows. TCC_DISABLE_PASS=jt:invert (the post-RA call,
regalloc.c:632) turns the program to "same". Missing condition: no label whose address is taken (IJUMP target) lies on the
JUMP or a NOP between the JUMPIF and it.

## Regression lock
none

## Likely fix
Return 0 at the top when `ir_opt_fn_features(ir) & IR_FN_IJUMP` (other flat cfg passes, e.g. abort_tail_merge.c:95, do so).

**Fix complexity:** S

## Full program

```c
#include <stdio.h>
volatile int sink;
__attribute__((noinline)) int h(int a, int b, int sel){
  void *p = &&B;
  int r = 0, dead = 0;
  if (sel) goto *p;
  r = 3;
  if (a < b) { B: dead = a * 3; goto D; }
  r += 10;
  sink = r;
  D: r += 1000;
  return r + (dead & 0);
}
int main(void){
 for(int a=0;a<3;a++)for(int b=0;b<3;b++)for(int s=0;s<2;s++) printf("%d ",h(a,b,s));
 puts("");return 0;}
```

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output.

## Second way: `asm goto` target on the deleted `JUMP`
`tcc_ir_opt_jumpif_invert` (`targeted` scan at `source/opt/flat/cfg/jumpif_invert.c:57-78`) also omits `asm goto` targets held by `INLINE_ASM`. On `asm_goto_1.c` (see `select-ignores-label-address.md`, `## Second way`), normally `tcc_ir_opt_select` rewrites `0004: JMP to 6 if "=="; 0005: JMP to 7` first (`-O0`/`-O1`/`-O2`/`-Os` print `10` on QEMU `mps2-an505` vs host `99`); with `TCC_DISABLE_PASS=select`, `-O0` prints `99` while `-O2` still prints `10` because `ra_cfg_cleanup` (`source/ir/regalloc_entry.c:736`) runs `tcc_ir_opt_jumpif_invert(ir, 0)` and transforms the same pair to `0004: JMP to 6 if "!="` + `P2 <-- #10 [STORE]`, putting `L1` (`0x15`, Thumb `0x14`) on `movs r5, #10` (`250a`) instead of `L2`. Note that checking `IR_FN_IJUMP` alone does not catch `asm goto`, because `INLINE_ASM` does not set `IR_FN_IJUMP`.

**Related:** `tcc_ir_opt_post_ra_forward_diamond` (if_convert.c) has the same gap, hidden today by this bug: fix both together (its review card, Open).
